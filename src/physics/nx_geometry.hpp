#pragma once

#include "physics/guest_values.hpp"
#include "physics/nx_objects.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <cstdint>
#include <unordered_map>

namespace bl2::physics {

struct NxCall;
class PhysicsReader;
class PhysicsWriter;

// Jolt shapes for the Nx ones. A convex hull, triangle mesh or height field is read out of the retail
// SDK's object through its own accessors, once for as long as any shape uses it.
class NxGeometry {
public:
  // `shape`'s geometry from its type, sizes and mesh; null, with a warning, when Jolt cannot make it.
  [[nodiscard]] JPH::RefConst<JPH::Shape> make(const NxCall &call, const NxShape &shape);

  // One more or one fewer of our shapes holds the retail mesh, which the game asks before releasing it.
  void hold(const GuestValues &guest, std::uint32_t mesh);
  void let_go(const GuestValues &guest, std::uint32_t mesh);

  // Names in the log a frame the game spent on building shapes, as it does when a part of the level comes in.
  void next_frame();

  void save(PhysicsWriter &archive) const;
  void load(PhysicsReader &archive);

  [[nodiscard]] double seconds() const {
    return seconds_;
  }
  [[nodiscard]] std::uint32_t made() const {
    return made_;
  }

private:
  struct Mesh {
    std::uint32_t holders = 0;
    JPH::RefConst<JPH::Shape> shape;
  };

  std::unordered_map<std::uint32_t, Mesh> meshes_; // by guest address
  double seconds_ = 0;
  double seconds_before_ = 0; // seconds_ and made_ at the last next_frame()
  std::uint32_t made_before_ = 0;
  std::uint32_t made_ = 0;
};

} // namespace bl2::physics
