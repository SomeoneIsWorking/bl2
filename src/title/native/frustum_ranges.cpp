#include "title/native/frustum_ranges.hpp"

#include "borderlands2_symbols.hpp"
#include "title/native/guest_function.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace bl2::title::native {
namespace {

namespace exe = symbols::borderlands2;

using Vector = std::array<float, 3>;

constexpr std::size_t kLanes = 4;
constexpr std::size_t kChildren = 4;

struct PlaneGroup {
  std::array<float, kLanes> x;
  std::array<float, kLanes> y;
  std::array<float, kLanes> z;
  std::array<float, kLanes> distance;
};

struct Box {
  Vector center;
  Vector extent;
};

struct Containment {
  bool inside;  // some of the box is
  bool outside; // some of the box is
};

class Frustum {
public:
  Frustum(const Memory &memory, std::uint32_t address)
      : memory_(memory), planes_(memory.word(address + exe::Frustum_planes)) {
    if (planes_ == 0) {
      planes_ = address + exe::Frustum_inlinePlanes;
    }
    const auto count = memory.load<std::int32_t>(address + exe::Frustum_planeCount);
    groups_ = count <= 0 ? 0 : (static_cast<std::uint32_t>(count) - 1) / kLanes + 1;
  }

  // The sums are in the game's order, so that every rounding is.
  [[nodiscard]] Containment test(const Box &box) const {
    const auto &[center, extent] = box;
    std::uint32_t outside = 0;
    std::uint32_t crossing = 0;
    for (std::uint32_t group = 0; group < groups_; ++group) {
      const auto planes = memory_.load<PlaneGroup>(planes_ + group * static_cast<std::uint32_t>(sizeof(PlaneGroup)));
      for (std::size_t i = 0; i < kLanes; ++i) {
        const float distance =
            planes.y[i] * center[1] + planes.x[i] * center[0] + planes.z[i] * center[2] - planes.distance[i];
        const float reach = std::fabs(planes.y[i]) * std::fabs(extent[1]) +
                            std::fabs(planes.x[i]) * std::fabs(extent[0]) +
                            std::fabs(planes.z[i]) * std::fabs(extent[2]);
        outside |= static_cast<std::uint32_t>(reach < distance);
        crossing |= static_cast<std::uint32_t>(0.0F - reach < distance);
      }
    }
    return {.inside = outside == 0, .outside = (outside | crossing) != 0};
  }

private:
  const Memory &memory_;
  std::uint32_t planes_;
  std::uint32_t groups_;
};

struct IndexRange {
  std::uint32_t first;
  std::uint32_t count;
};
static_assert(sizeof(IndexRange) == exe::IndexRange_size);

// Adds a tree's visible ranges to the guest's array, all of them or none.
class Collection {
public:
  Collection(const Memory &memory, std::uint32_t results, bool strips, std::uint32_t nodes)
      : memory_(memory), results_(results), strips_(strips), nodes_(memory.word(nodes + exe::Array_data)),
        node_count_(memory.load<std::int32_t>(nodes + exe::Array_count)), data_(memory.word(results + exe::Array_data)),
        count_(memory.word(results + exe::Array_count)), capacity_(memory.word(results + exe::Array_capacity)) {
    if (count_ != 0) {
      last_ = memory.load<IndexRange>(data_ + (count_ - 1) * exe::IndexRange_size);
    }
  }

  // Null for no culling. False when the game's own code must do it: a broken index, which it logs, or a full array,
  // which it moves to a larger block; ranges past the old count are then left unused.
  bool collect(std::uint32_t node, const Frustum *frustum) {
    if (frustum != nullptr) {
      const Containment box = frustum->test({.center = memory_.load<Vector>(node + exe::IndexRangeNode_center),
                                             .extent = memory_.load<Vector>(node + exe::IndexRangeNode_extent)});
      if (!box.inside) {
        return true;
      }
      if (!box.outside) {
        frustum = nullptr;
      }
    }
    const auto children = memory_.load<std::array<std::int16_t, kChildren>>(node + exe::IndexRangeNode_children);
    if (children[0] == -1) {
      return add({.first = memory_.word(node + exe::IndexRangeNode_firstIndex),
                  .count = memory_.word(node + exe::IndexRangeNode_count)});
    }
    for (const std::int16_t child : children) {
      if (child < 0) {
        continue;
      }
      if (child >= node_count_) {
        return false;
      }
      if (!collect(nodes_ + static_cast<std::uint32_t>(child) * exe::IndexRangeNode_size, frustum)) {
        return false;
      }
    }
    return true;
  }

  void finish() {
    if (first_changed_) {
      memory_.store(data_ + (old_count_ - 1) * exe::IndexRange_size, first_);
    }
    if (count_ > old_count_) {
      memory_.store(data_ + (count_ - 1) * exe::IndexRange_size, last_);
    }
    memory_.store(results_ + exe::Array_count, count_);
  }

private:
  // A range that continues the last one makes it longer; two strips are joined by four indices.
  bool add(const IndexRange &range) {
    constexpr std::uint32_t kStripJoin = 4;
    constexpr std::uint32_t kTriangle = 3;
    if (count_ != 0) {
      const std::uint32_t end = last_.first + (strips_ ? last_.count + kStripJoin : last_.count * kTriangle);
      if (end == range.first) {
        last_.count += range.count + (strips_ ? kStripJoin : 0);
        if (count_ == old_count_) {
          first_ = last_;
          first_changed_ = true;
        }
        return true;
      }
    }
    if (count_ >= capacity_) {
      return false;
    }
    if (count_ > old_count_) {
      memory_.store(data_ + (count_ - 1) * exe::IndexRange_size, last_);
    }
    last_ = range;
    ++count_;
    return true;
  }

  const Memory &memory_;
  std::uint32_t results_;
  bool strips_;
  std::uint32_t nodes_;
  std::int32_t node_count_;
  std::uint32_t data_;
  std::uint32_t count_;
  std::uint32_t capacity_;
  std::uint32_t old_count_ = count_;
  IndexRange last_{};
  // The range that was last before, if it grew: written only at the end.
  IndexRange first_{};
  bool first_changed_ = false;
};

} // namespace

// __thiscall (result flags, center, extent)
int frustum_test_box(X86pCpu *cpu) {
  Call call(*cpu);
  const Memory &memory = call.memory;
  const Containment box =
      Frustum(memory, call.object())
          .test({.center = memory.load<Vector>(call.arg(1)), .extent = memory.load<Vector>(call.arg(2))});
  constexpr std::uint32_t kInside = 1;
  constexpr std::uint32_t kOutside = 2;
  const std::uint32_t others = memory.word(call.arg(0)) & ~(kInside | kOutside);
  memory.store(call.arg(0), others | (box.inside ? kInside : 0) | (box.outside ? kOutside : 0));
  return call.result(call.arg(0)).returns(3);
}

// __thiscall (center, extent)
int frustum_touches_box(X86pCpu *cpu) {
  Call call(*cpu);
  const Memory &memory = call.memory;
  const Containment box =
      Frustum(memory, call.object())
          .test({.center = memory.load<Vector>(call.arg(0)), .extent = memory.load<Vector>(call.arg(1))});
  return call.result(box.inside ? 1 : 0).returns(2);
}

// __thiscall (center, extent, whether it is all inside); returns whether some of it is
int frustum_classify_box(X86pCpu *cpu) {
  Call call(*cpu);
  const Memory &memory = call.memory;
  const Containment box =
      Frustum(memory, call.object())
          .test({.center = memory.load<Vector>(call.arg(0)), .extent = memory.load<Vector>(call.arg(1))});
  memory.store<std::uint32_t>(call.arg(2), box.outside ? 0 : 1);
  return call.result(box.inside ? 1 : 0).returns(3);
}

// __thiscall (results, strips, nodes)
int index_range_tree_collect_all(X86pCpu *cpu) {
  Call call(*cpu);
  Collection collection(call.memory, call.arg(0), call.arg(1) != 0, call.arg(2));
  if (!collection.collect(call.object(), nullptr)) {
    return kDeclined;
  }
  collection.finish();
  return call.returns(3);
}

// __thiscall (results, strips, nodes, frustum)
int index_range_tree_collect_in_frustum(X86pCpu *cpu) {
  Call call(*cpu);
  const Frustum frustum(call.memory, call.arg(3));
  Collection collection(call.memory, call.arg(0), call.arg(1) != 0, call.arg(2));
  if (!collection.collect(call.object(), &frustum)) {
    return kDeclined;
  }
  collection.finish();
  return call.returns(4);
}

} // namespace bl2::title::native
