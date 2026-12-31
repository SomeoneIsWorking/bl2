#pragma once

#include "physics/nx_module.hpp"
#include "physics/nx_objects.hpp"

#include "win32guest/state/stream.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Core/UnorderedMap.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/StateRecorder.h>

#include <concepts>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

// The physics as part of a state (plan 0061). What a thing is made of is listed once, in `parts(archive, thing)`: the
// archive writes each part (PhysicsWriter) or reads it back in its place (PhysicsReader).
namespace bl2::physics {

template <class T>
concept PlainValue = win32guest::state::Plain<T> && !std::is_base_of_v<NxObject, T>;

class PhysicsWriter final : public JPH::StateRecorder {
public:
  static constexpr bool kReads = false;

  explicit PhysicsWriter(win32guest::state::Writer &out) : out_(out) {}

  template <class... Parts> void operator()(const Parts &...parts) {
    (put(parts), ...);
  }
  // The same object of the module's, by its guest address.
  void object(const NxObject *object) {
    out_.value(object == nullptr ? 0U : object->address);
  }
  template <class T> void objects(const std::vector<T *> &all) {
    out_.value(static_cast<std::uint32_t>(all.size()));
    for (const T *one : all) {
      object(one);
    }
  }
  // Each shape once, however many hold it.
  void shape(const JPH::Shape *shape) {
    out_.value(shape != nullptr);
    if (shape != nullptr) {
      shape->SaveWithChildren(*this, shapes_, materials_);
    }
  }
  JPH::StateRecorder &jolt() {
    return *this;
  }

private:
  void WriteBytes(const void *data, std::size_t size) override {
    out_.bytes({static_cast<const std::byte *>(data), size});
  }
  void ReadBytes(void * /*data*/, std::size_t /*size*/) override {}
  bool IsEOF() const override {
    return false;
  }
  bool IsFailed() const override {
    return false;
  }

  template <PlainValue T> void put(const T &value) {
    out_.value(value);
  }
  template <PlainValue T> void put(const std::vector<T> &values) {
    out_.values(std::span<const T>(values));
  }
  void put(const JPH::RefConst<JPH::Shape> &held) {
    shape(held);
  }

  win32guest::state::Writer &out_;
  JPH::Shape::ShapeToIDMap shapes_;
  JPH::Shape::MaterialToIDMap materials_;
};

class PhysicsReader final : public JPH::StateRecorder {
public:
  static constexpr bool kReads = true;

  // The module's objects are there, if empty.
  PhysicsReader(win32guest::state::Reader &in, const NxModule &module) : in_(in), module_(module) {}

  template <class... Parts> void operator()(Parts &...parts) {
    (get(parts), ...);
  }
  template <class T> void object(T *&object) {
    const auto address = in_.value<std::uint32_t>();
    object = nullptr;
    if (address != 0) {
      object = const_cast<T *>(module_.try_object<std::remove_const_t<T>>(address));
      if (object == nullptr) {
        throw win32guest::state::Refused("the state names a PhysX object it does not have");
      }
    }
  }
  template <class T> void objects(std::vector<T *> &all) {
    all.resize(in_.value<std::uint32_t>());
    for (T *&one : all) {
      object(one);
    }
  }
  JPH::RefConst<JPH::Shape> shape() {
    if (!in_.value<bool>()) {
      return nullptr;
    }
    const JPH::Shape::ShapeResult result = JPH::Shape::sRestoreWithChildren(*this, shapes_, materials_);
    if (result.HasError()) {
      throw win32guest::state::Refused("a shape of the state does not read back: " + std::string(result.GetError()));
    }
    return result.Get();
  }
  JPH::StateRecorder &jolt() {
    return *this;
  }

private:
  void ReadBytes(void *data, std::size_t size) override {
    in_.bytes({static_cast<std::byte *>(data), size}); // throws at the end
  }
  void WriteBytes(const void * /*data*/, std::size_t /*size*/) override {}
  bool IsEOF() const override {
    return false;
  }
  bool IsFailed() const override {
    return false;
  }

  template <PlainValue T> void get(T &value) {
    value = in_.value<T>();
  }
  template <PlainValue T> void get(std::vector<T> &values) {
    values = in_.values<T>();
  }
  void get(JPH::RefConst<JPH::Shape> &held) {
    held = shape();
  }

  win32guest::state::Reader &in_;
  const NxModule &module_;
  JPH::Shape::IDToShapeMap shapes_;
  JPH::Shape::IDToMaterialMap materials_;
};

// `one` for each element of a list that is not plain, which the reader gives its length first.
template <class Archive, class List, class One> void each_part(Archive &archive, List &list, One one) {
  auto count = static_cast<std::uint32_t>(list.size());
  archive(count);
  if constexpr (Archive::kReads) {
    list.resize(count);
  }
  for (auto &element : list) {
    one(element);
  }
}

// What is known of pairs, by the two numbers.
template <class Archive, class Value>
void parts(Archive &archive, std::map<std::pair<std::uint32_t, std::uint32_t>, Value> &map) {
  auto count = static_cast<std::uint32_t>(map.size());
  archive(count);
  if constexpr (Archive::kReads) {
    map.clear();
    for (; count != 0; --count) {
      std::pair<std::uint32_t, std::uint32_t> key;
      Value value{};
      archive(key.first, key.second, value);
      map.emplace(key, value);
    }
  } else {
    for (const auto &[key, value] : map) {
      archive(key.first, key.second, value);
    }
  }
}

} // namespace bl2::physics
