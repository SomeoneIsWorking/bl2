#include "physics/guest_values.hpp"

#include <array>
#include <bit>
#include <cstring>
#include <format>
#include <span>
#include <stdexcept>

namespace bl2::physics {
namespace {

[[noreturn]] void unmapped(std::uint32_t address) {
  throw std::runtime_error(std::format("the physics API was handed the unmapped address {:#x}", address));
}

template <class T> T load(const win32guest::memory::AddressSpace &space, std::uint32_t address) {
  std::array<std::uint8_t, sizeof(T)> raw{};
  if (!space.read(address, raw)) {
    unmapped(address);
  }
  return std::bit_cast<T>(raw);
}

template <class T> void store(const win32guest::memory::AddressSpace &space, std::uint32_t address, const T &value) {
  if (!space.write(address, std::bit_cast<std::array<std::uint8_t, sizeof(T)>>(value))) {
    unmapped(address);
  }
}

using Reals3 = std::array<float, 3>;
using Reals4 = std::array<float, 4>;
using Reals9 = std::array<float, 9>;

} // namespace

std::uint32_t GuestValues::word(std::uint32_t address) const {
  return load<std::uint32_t>(space_, address);
}
std::uint16_t GuestValues::half(std::uint32_t address) const {
  return load<std::uint16_t>(space_, address);
}
std::uint8_t GuestValues::byte(std::uint32_t address) const {
  return load<std::uint8_t>(space_, address);
}
float GuestValues::real(std::uint32_t address) const {
  return load<float>(space_, address);
}
JPH::Vec3 GuestValues::vec3(std::uint32_t address) const {
  const auto v = load<Reals3>(space_, address);
  return {v[0], v[1], v[2]};
}
JPH::Quat GuestValues::quat(std::uint32_t address) const {
  const auto v = load<Reals4>(space_, address);
  const JPH::Quat q(v[0], v[1], v[2], v[3]);
  return q.LengthSq() > 1.0e-6f ? q.Normalized() : JPH::Quat::sIdentity();
}
JPH::Quat GuestValues::rotation(std::uint32_t address) const {
  const auto m = load<Reals9>(space_, address);
  const JPH::Mat44 matrix({m[0], m[3], m[6], 0}, {m[1], m[4], m[7], 0}, {m[2], m[5], m[8], 0}, {0, 0, 0, 1});
  const JPH::Quat q = matrix.GetQuaternion();
  return q.LengthSq() > 1.0e-6f ? q.Normalized() : JPH::Quat::sIdentity();
}
Pose GuestValues::pose(std::uint32_t address) const {
  return {rotation(address), vec3(address + 0x24)};
}
void GuestValues::bytes(std::uint32_t address, std::span<std::uint8_t> out) const {
  if (!space_.read(address, out)) {
    unmapped(address);
  }
}

void GuestValues::put_bytes(std::uint32_t address, std::span<const std::uint8_t> bytes) const {
  if (!space_.write(address, bytes)) {
    unmapped(address);
  }
}
void GuestValues::put_word(std::uint32_t address, std::uint32_t value) const {
  store(space_, address, value);
}
void GuestValues::put_half(std::uint32_t address, std::uint16_t value) const {
  store(space_, address, value);
}
void GuestValues::put_byte(std::uint32_t address, std::uint8_t value) const {
  store(space_, address, value);
}
void GuestValues::put_real(std::uint32_t address, float value) const {
  store(space_, address, value);
}
void GuestValues::put_vec3(std::uint32_t address, JPH::Vec3Arg value) const {
  store(space_, address, Reals3{value.GetX(), value.GetY(), value.GetZ()});
}
void GuestValues::put_quat(std::uint32_t address, JPH::QuatArg value) const {
  store(space_, address, Reals4{value.GetX(), value.GetY(), value.GetZ(), value.GetW()});
}
void GuestValues::put_rotation(std::uint32_t address, JPH::QuatArg value) const {
  const JPH::Mat44 m = JPH::Mat44::sRotation(value);
  store(space_, address, Reals9{m(0, 0), m(0, 1), m(0, 2), m(1, 0), m(1, 1), m(1, 2), m(2, 0), m(2, 1), m(2, 2)});
}
void GuestValues::put_pose(std::uint32_t address, const Pose &value) const {
  put_rotation(address, value.rotation);
  put_vec3(address + 0x24, value.position);
}

} // namespace bl2::physics
