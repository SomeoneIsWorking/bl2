#pragma once

#include "physics/solver_data.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace bl2::physics {

using Corner3 = std::array<std::uint32_t, 3>;

// A cloth's surface. Tearing adds vertices at the end and never moves one.
struct ClothMesh {
  std::vector<Real3> rest;            // each vertex's place in the cloth nothing pulls on
  std::vector<std::uint32_t> parents; // the vertex each was torn from; its own index for one of the first
  std::vector<Corner3> triangles;
};

struct ClothStiffness {
  float stretch = 1; // 0 to 1
  float bend = 0;    // 0 to 1; 0 folds freely
};

// The pairs of vertices the solver keeps apart: every triangle's sides and, when it resists bending, the two far
// corners of each pair of neighbouring triangles. Indices are the mesh's, plus `first`.
[[nodiscard]] std::vector<ClothEdge>
edges_of(const ClothMesh &mesh, const ClothStiffness &stiffness, std::uint32_t first = 0);

// Adds the same edges to `all`, sorted into runs that share no vertex, and gives back how many runs.
std::uint32_t add_in_runs(std::span<const ClothEdge> edges, ClothEdges &all);

// Opens the cloth at `vertex`: its triangles on the side `direction` points to get a vertex of their own, whose index
// is given back. Nothing when none of them, or all, are on that side.
[[nodiscard]] std::optional<std::uint32_t>
tear_at(ClothMesh &mesh, std::uint32_t vertex, const Real3 &direction, std::span<const Real3> positions);

struct Tear {
  std::uint32_t vertex; // the new one
  std::uint32_t from;
};

// Opens the cloth at an end of the side between vertices `a` and `b`, across the direction of that side. Nothing when
// neither end can open: held, or with no triangle on the far side.
[[nodiscard]] std::optional<Tear> tear(ClothMesh &mesh,
                                       std::uint32_t a,
                                       std::uint32_t b,
                                       std::span<const Real3> positions,
                                       const std::function<bool(std::uint32_t)> &held);

struct ClothHit {
  Real3 at{};
  std::uint32_t vertex = 0; // the nearest corner of the triangle
};

// Where the ray from `origin` first meets the cloth, from either side; `direction` need not be of length 1.
[[nodiscard]] std::optional<ClothHit>
hit_by(const ClothMesh &mesh, std::span<const Real3> positions, const Real3 &origin, const Real3 &direction);

[[nodiscard]] std::vector<Real3> normals_of(const ClothMesh &mesh, std::span<const Real3> positions);

} // namespace bl2::physics
