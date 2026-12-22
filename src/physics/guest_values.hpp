#pragma once

#include "win32guest/memory/address_space.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Math/Mat44.h>
#include <Jolt/Math/Quat.h>
#include <Jolt/Math/Vec3.h>

#include <cstdint>
#include <span>

namespace bl2::physics {

// A rigid pose. The Nx API passes it as NxMat34: a row-major 3x3 rotation, then the translation.
struct Pose {
  JPH::Quat rotation = JPH::Quat::sIdentity();
  JPH::Vec3 position = JPH::Vec3::sZero();

  [[nodiscard]] JPH::Vec3 apply(JPH::Vec3Arg point) const {
    return rotation * point + position;
  }
  [[nodiscard]] Pose operator*(const Pose &inner) const {
    return {(rotation * inner.rotation).Normalized(), apply(inner.position)};
  }
  [[nodiscard]] Pose inverse() const {
    const JPH::Quat back = rotation.Conjugated();
    return {back, back * -position};
  }
};

// Typed access to the guest structures of the Nx API. Every member throws std::runtime_error when the
// address is unmapped.
class GuestValues {
public:
  explicit GuestValues(const win32guest::memory::AddressSpace &space) : space_(space) {}

  [[nodiscard]] std::uint32_t word(std::uint32_t address) const;
  [[nodiscard]] std::uint16_t half(std::uint32_t address) const;
  [[nodiscard]] std::uint8_t byte(std::uint32_t address) const;
  [[nodiscard]] float real(std::uint32_t address) const;
  [[nodiscard]] JPH::Vec3 vec3(std::uint32_t address) const;
  // NxQuat: x, y, z, w.
  [[nodiscard]] JPH::Quat quat(std::uint32_t address) const;
  // NxMat33, row-major.
  [[nodiscard]] JPH::Quat rotation(std::uint32_t address) const;
  [[nodiscard]] Pose pose(std::uint32_t address) const;
  void bytes(std::uint32_t address, std::span<std::uint8_t> out) const;

  void put_word(std::uint32_t address, std::uint32_t value) const;
  void put_half(std::uint32_t address, std::uint16_t value) const;
  void put_byte(std::uint32_t address, std::uint8_t value) const;
  void put_real(std::uint32_t address, float value) const;
  void put_vec3(std::uint32_t address, JPH::Vec3Arg value) const;
  void put_quat(std::uint32_t address, JPH::QuatArg value) const;
  void put_rotation(std::uint32_t address, JPH::QuatArg value) const;
  void put_bytes(std::uint32_t address, std::span<const std::uint8_t> bytes) const;
  void put_pose(std::uint32_t address, const Pose &value) const;

private:
  const win32guest::memory::AddressSpace &space_;
};

} // namespace bl2::physics
