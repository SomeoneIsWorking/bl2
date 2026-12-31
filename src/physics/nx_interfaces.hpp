#pragma once

#include "physics/nx_slots.hpp"

#include <array>

namespace bl2::physics {

// Every Nx interface the module answers. The slot counts are PhysXCore's (bl2-decomp tools/re/nx_slots.py).
struct NxModule::Interfaces {
  NxInterface sdk;
  NxInterface scene;
  NxInterface actor;
  NxInterface plane;
  NxInterface sphere;
  NxInterface box;
  NxInterface capsule;
  NxInterface wheel;
  NxInterface convex;
  NxInterface mesh;
  NxInterface height_field;
  NxInterface joint;
  NxInterface d6;
  NxInterface material;
  NxInterface compartment;
  NxInterface fluid;
  NxInterface cloth;
  NxInterface force_field;
  NxInterface force_field_shapes;
  NxInterface linear_kernel;

  [[nodiscard]] NxInterface &shape(nx::ShapeType type);
  [[nodiscard]] std::array<NxInterface *, 20> all();
};

} // namespace bl2::physics
