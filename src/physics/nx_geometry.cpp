#include "physics/nx_geometry.hpp"

#include "physics/nx_slots.hpp"

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/EmptyShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/PlaneShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>

#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace bl2::physics {
namespace {

// The rounding Jolt gives a hull's or box's edges, in metres; small pieces get less.
constexpr float kEdgeRadius = 0.02f;
constexpr float kSmallestSize = 1.0e-3f;
constexpr float kPlaneExtent = 2000.0f;
// The retail mesh's own reference count (NxConvexMesh and NxTriangleMesh::getReferenceCount).
constexpr std::uint32_t kReferences = 0x04;

// NxConvexMesh's and NxTriangleMesh's accessors share their slots.
constexpr std::uint32_t kGetCount = 0x08;
constexpr std::uint32_t kGetBase = 0x10;
constexpr std::uint32_t kGetStride = 0x14;
enum class Array : std::uint8_t { kTriangles, kVertices };

namespace height_field {
constexpr std::uint32_t kGetRows = 0x0c;
constexpr std::uint32_t kGetColumns = 0x10;
constexpr std::uint32_t kGetStride = 0x18;
constexpr std::uint32_t kGetCells = 0x30;
} // namespace height_field

struct MeshArray {
  std::uint32_t count = 0;
  std::uint32_t stride = 0;
  std::vector<std::uint8_t> bytes;
};

MeshArray array_of(const NxCall &call, std::uint32_t mesh, Array which) {
  const std::array<std::uint32_t, 2> arguments{0, static_cast<std::uint32_t>(which)};
  MeshArray array;
  array.count = call.call_slot(mesh, kGetCount, arguments);
  array.stride = call.call_slot(mesh, kGetStride, arguments);
  array.bytes.resize(static_cast<std::size_t>(array.count) * array.stride);
  if (!array.bytes.empty()) {
    call.guest.bytes(call.call_slot(mesh, kGetBase, arguments), array.bytes);
  }
  return array;
}

template <class T> T at(const std::vector<std::uint8_t> &bytes, std::size_t offset) {
  T value;
  if (offset + sizeof value > bytes.size()) {
    throw std::runtime_error("a PhysX mesh is shorter than its counts say");
  }
  std::memcpy(&value, bytes.data() + offset, sizeof value);
  return value;
}

std::vector<JPH::Vec3> vertices_of(const NxCall &call, std::uint32_t mesh) {
  const MeshArray array = array_of(call, mesh, Array::kVertices);
  std::vector<JPH::Vec3> vertices;
  vertices.reserve(array.count);
  for (std::size_t i = 0; i < array.count; ++i) {
    const std::size_t offset = i * array.stride;
    vertices.emplace_back(
        at<float>(array.bytes, offset), at<float>(array.bytes, offset + 4), at<float>(array.bytes, offset + 8));
  }
  return vertices;
}

JPH::ShapeSettings::ShapeResult convex_hull(const NxCall &call, std::uint32_t mesh) {
  const std::vector<JPH::Vec3> vertices = vertices_of(call, mesh);
  JPH::ConvexHullShapeSettings settings(vertices.data(), static_cast<int>(vertices.size()), kEdgeRadius);
  settings.mDensity = 1;
  return settings.Create();
}

JPH::ShapeSettings::ShapeResult
built(JPH::VertexList vertices, JPH::IndexedTriangleList triangles, bool keep_user_data = false) {
  JPH::MeshShapeSettings settings(std::move(vertices), std::move(triangles));
  settings.mPerTriangleUserData = keep_user_data;
  return settings.Create();
}

JPH::ShapeSettings::ShapeResult triangle_mesh(const NxCall &call, std::uint32_t mesh) {
  JPH::VertexList vertices;
  for (const JPH::Vec3 vertex : vertices_of(call, mesh)) {
    vertices.emplace_back(vertex.GetX(), vertex.GetY(), vertex.GetZ());
  }
  const MeshArray array = array_of(call, mesh, Array::kTriangles);
  JPH::IndexedTriangleList triangles;
  triangles.reserve(array.count);
  // Three indices a triangle, as wide as the stride leaves them.
  const std::size_t width = array.stride / 3;
  const auto index = [&](std::size_t offset) -> std::uint32_t {
    return width == 4 ? at<std::uint32_t>(array.bytes, offset)
                      : (width == 2 ? at<std::uint16_t>(array.bytes, offset) : at<std::uint8_t>(array.bytes, offset));
  };
  for (std::size_t i = 0; i < array.count; ++i) {
    const std::size_t offset = i * array.stride;
    triangles.emplace_back(index(offset), index(offset + width), index(offset + 2 * width));
  }
  return built(std::move(vertices), std::move(triangles));
}

// NxHeightField: a row for each step along x, a column for each along z. A sample is a signed 16-bit height, then a
// material for each of its cell's two triangles; the first one's top bit says which diagonal the cell is cut along.
// Each triangle keeps its material as its user data.
JPH::ShapeSettings::ShapeResult height_mesh(const NxCall &call, const NxShape &shape, std::uint32_t hole_material) {
  const std::uint32_t rows = call.call_slot(shape.mesh, height_field::kGetRows, {});
  const std::uint32_t columns = call.call_slot(shape.mesh, height_field::kGetColumns, {});
  const std::uint32_t stride = call.call_slot(shape.mesh, height_field::kGetStride, {});
  std::vector<std::uint8_t> samples(static_cast<std::size_t>(rows) * columns * stride);
  call.guest.bytes(call.call_slot(shape.mesh, height_field::kGetCells, {}), samples);
  const auto sample = [&](std::uint32_t row, std::uint32_t column) {
    return (static_cast<std::size_t>(row) * columns + column) * stride;
  };
  JPH::VertexList vertices;
  JPH::IndexedTriangleList triangles;
  vertices.reserve(static_cast<std::size_t>(rows) * columns);
  // Mirrored scales turn the triangles over.
  const bool upright = shape.size.GetX() * shape.size.GetY() * shape.size.GetZ() >= 0;
  const auto add = [&](std::uint32_t a, std::uint32_t b, std::uint32_t c, std::uint32_t material) {
    triangles.emplace_back(a, upright ? b : c, upright ? c : b, 0, material);
  };
  for (std::uint32_t row = 0; row < rows; ++row) {
    for (std::uint32_t column = 0; column < columns; ++column) {
      const std::size_t offset = sample(row, column);
      vertices.emplace_back(static_cast<float>(row) * shape.size.GetY(),
                            static_cast<float>(at<std::int16_t>(samples, offset)) * shape.size.GetX(),
                            static_cast<float>(column) * shape.size.GetZ());
      if (row + 1 == rows || column + 1 == columns) {
        continue;
      }
      const std::uint32_t corner = row * columns + column;
      const std::uint32_t across = corner + 1;
      const std::uint32_t down = corner + columns;
      const std::uint32_t opposite = down + 1;
      const std::uint32_t first = at<std::uint8_t>(samples, offset + 2);
      const std::uint32_t material0 = first & 0x7fu;
      const std::uint32_t material1 = at<std::uint8_t>(samples, offset + 3) & 0x7fu;
      const bool solid0 = material0 != hole_material;
      const bool solid1 = material1 != hole_material;
      if ((first & 0x80u) != 0) {
        if (solid0) {
          add(corner, opposite, down, material0);
        }
        if (solid1) {
          add(corner, across, opposite, material1);
        }
      } else {
        if (solid0) {
          add(corner, across, down, material0);
        }
        if (solid1) {
          add(across, opposite, down, material1);
        }
      }
    }
  }
  if (triangles.empty()) { // a hidden patch of terrain is all holes
    JPH::ShapeSettings::ShapeResult nothing;
    nothing.Set(new JPH::EmptyShape());
    return nothing;
  }
  return built(std::move(vertices), std::move(triangles), true);
}

JPH::ShapeSettings::ShapeResult made_from(const NxCall &call, const NxShape &shape) {
  const auto solid = [&](JPH::ConvexShape *made) {
    made->SetDensity(1);
    JPH::ShapeSettings::ShapeResult result;
    result.Set(made);
    return result;
  };
  switch (shape.type) {
  case nx::ShapeType::kPlane: {
    return JPH::PlaneShapeSettings(JPH::Plane(shape.size, -shape.height), nullptr, kPlaneExtent).Create();
  }
  case nx::ShapeType::kSphere:
    return solid(new JPH::SphereShape(std::max(shape.size.GetX(), kSmallestSize)));
  case nx::ShapeType::kBox: {
    const JPH::Vec3 half = JPH::Vec3::sMax(shape.size, JPH::Vec3::sReplicate(kSmallestSize));
    return solid(new JPH::BoxShape(half, std::min(kEdgeRadius, half.ReduceMin() * 0.5f)));
  }
  case nx::ShapeType::kCapsule:
    return solid(new JPH::CapsuleShape(std::max(shape.height * 0.5f, kSmallestSize),
                                       std::max(shape.size.GetX(), kSmallestSize)));
  case nx::ShapeType::kConvex:
    return convex_hull(call, shape.mesh);
  case nx::ShapeType::kMesh:
    return triangle_mesh(call, shape.mesh);
  case nx::ShapeType::kHeightField:
    return height_mesh(call, shape, shape.hole_material);
  case nx::ShapeType::kWheel:
    break;
  }
  return {};
}

} // namespace

JPH::RefConst<JPH::Shape> NxGeometry::make(const NxCall &call, const NxShape &shape) {
  if (shape.type == nx::ShapeType::kWheel) {
    return nullptr;
  }
  // Height fields are scaled by their shape, so each has its own.
  Mesh *shared =
      shape.type == nx::ShapeType::kConvex || shape.type == nx::ShapeType::kMesh ? &meshes_.at(shape.mesh) : nullptr;
  if (shared != nullptr && shared->shape != nullptr) {
    return shared->shape;
  }
  const auto begin = std::chrono::steady_clock::now();
  const JPH::ShapeSettings::ShapeResult result = made_from(call, shape);
  seconds_ += std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
  ++made_;
  if (!result.IsValid()) {
    lucent::warn("physics",
                 "a shape of type {} (mesh {:#x}) has no geometry: {}",
                 static_cast<std::uint32_t>(shape.type),
                 shape.mesh,
                 result.HasError() ? std::string(result.GetError()) : "unknown type");
    return nullptr;
  }
  if (shared != nullptr) {
    shared->shape = result.Get();
  }
  return result.Get();
}

void NxGeometry::next_frame() {
  constexpr double kWorthNaming = 0.004;
  if (seconds_ - seconds_before_ > kWorthNaming) {
    lucent::debug("physics",
                  "{} shapes built in a frame, in {:.1f} ms",
                  made_ - made_before_,
                  1000.0 * (seconds_ - seconds_before_));
  }
  seconds_before_ = seconds_;
  made_before_ = made_;
}

void NxGeometry::hold(const GuestValues &guest, std::uint32_t mesh) {
  ++meshes_[mesh].holders;
  guest.put_word(mesh + kReferences, guest.word(mesh + kReferences) + 1);
}

void NxGeometry::let_go(const GuestValues &guest, std::uint32_t mesh) {
  const auto held = meshes_.find(mesh);
  if (held == meshes_.end()) {
    return;
  }
  guest.put_word(mesh + kReferences, guest.word(mesh + kReferences) - 1);
  if (--held->second.holders == 0) {
    meshes_.erase(held);
  }
}

} // namespace bl2::physics
