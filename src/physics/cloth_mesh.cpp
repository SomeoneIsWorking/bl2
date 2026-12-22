#include "physics/cloth_mesh.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <map>
#include <utility>

namespace bl2::physics {
namespace {

using Side = std::pair<std::uint32_t, std::uint32_t>;

Side side_of(std::uint32_t a, std::uint32_t b) {
  return a < b ? Side{a, b} : Side{b, a};
}

Real3 minus(const Real3 &a, const Real3 &b) {
  return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

float dot(const Real3 &a, const Real3 &b) {
  return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]);
}

Real3 cross(const Real3 &a, const Real3 &b) {
  return {(a[1] * b[2]) - (a[2] * b[1]), (a[2] * b[0]) - (a[0] * b[2]), (a[0] * b[1]) - (a[1] * b[0])};
}

float distance(const Real3 &a, const Real3 &b) {
  const Real3 apart = minus(a, b);
  return std::sqrt(dot(apart, apart));
}

bool has(const Corner3 &triangle, std::uint32_t vertex) {
  return std::ranges::find(triangle, vertex) != triangle.end();
}

// The part of an error each cut puts right so that a sixtieth of a second puts right `stiffness` of it.
float share_of(float stiffness) {
  return 1.0f - std::pow(1.0f - std::clamp(stiffness, 0.0f, 1.0f), 1.0f / static_cast<float>(kClothCuts));
}

} // namespace

std::vector<ClothEdge> edges_of(const ClothMesh &mesh, const ClothStiffness &stiffness, std::uint32_t first) {
  std::map<Side, std::uint32_t> far_corner; // of the first triangle on each side
  std::vector<ClothEdge> edges;
  const auto keep = [&](std::uint32_t a, std::uint32_t b, float share) {
    if (a != b) {
      edges.push_back(
          {.a = first + a, .b = first + b, .rest = distance(mesh.rest.at(a), mesh.rest.at(b)), .share = share});
    }
  };
  const float stretch = share_of(stiffness.stretch);
  const float bend = share_of(stiffness.bend);
  for (const Corner3 &t : mesh.triangles) {
    for (std::size_t i = 0; i < t.size(); ++i) {
      const std::uint32_t a = t.at(i);
      const std::uint32_t b = t.at((i + 1) % 3);
      const std::uint32_t far = t.at((i + 2) % 3);
      const auto [known, fresh] = far_corner.try_emplace(side_of(a, b), far);
      if (fresh) {
        keep(a, b, stretch);
      } else if (bend > 0) {
        keep(known->second, far, bend);
      }
    }
  }
  return edges;
}

std::uint32_t add_in_runs(std::span<const ClothEdge> edges, ClothEdges &all) {
  constexpr std::uint32_t kMostRuns = 64;
  std::uint32_t vertices = 0;
  for (const ClothEdge &edge : edges) {
    vertices = std::max({vertices, edge.a + 1, edge.b + 1});
  }
  std::vector<std::uint64_t> taken(vertices); // a bit for each run a vertex is in
  std::vector<std::vector<ClothEdge>> runs;
  for (const ClothEdge &edge : edges) {
    const std::uint64_t used = taken[edge.a] | taken[edge.b];
    const auto run = static_cast<std::uint32_t>(std::countr_one(used));
    if (run >= kMostRuns) { // a vertex with 64 edges keeps the first ones
      continue;
    }
    taken[edge.a] |= std::uint64_t{1} << run;
    taken[edge.b] |= std::uint64_t{1} << run;
    if (run >= runs.size()) {
      runs.resize(run + 1);
    }
    runs[run].push_back(edge);
  }
  for (const std::vector<ClothEdge> &run : runs) {
    all.runs.push_back(
        {.first = static_cast<std::uint32_t>(all.edges.size()), .count = static_cast<std::uint32_t>(run.size())});
    all.edges.insert(all.edges.end(), run.begin(), run.end());
  }
  return static_cast<std::uint32_t>(runs.size());
}

std::optional<std::uint32_t>
tear_at(ClothMesh &mesh, std::uint32_t vertex, const Real3 &direction, std::span<const Real3> positions) {
  std::vector<Corner3 *> loose;
  std::size_t around = 0;
  for (Corner3 &t : mesh.triangles) {
    if (!has(t, vertex)) {
      continue;
    }
    ++around;
    float ahead = 0;
    for (const std::uint32_t corner : t) {
      ahead += dot(minus(positions[corner], positions[vertex]), direction);
    }
    if (ahead > 0) {
      loose.push_back(&t);
    }
  }
  if (loose.empty() || loose.size() == around) {
    return std::nullopt;
  }
  const auto torn = static_cast<std::uint32_t>(mesh.rest.size());
  for (Corner3 *t : loose) {
    std::ranges::replace(*t, vertex, torn);
  }
  mesh.rest.push_back(mesh.rest.at(vertex));
  mesh.parents.push_back(mesh.parents.at(vertex));
  return torn;
}

std::optional<Tear> tear(ClothMesh &mesh,
                         std::uint32_t a,
                         std::uint32_t b,
                         std::span<const Real3> positions,
                         const std::function<bool(std::uint32_t)> &held) {
  if (std::ranges::none_of(mesh.triangles, [&](const Corner3 &t) {
        return has(t, a) && has(t, b);
      })) {
    return std::nullopt; // no side of a triangle: it only resists bending
  }
  for (const auto &[at, other] : {std::pair{a, b}, std::pair{b, a}}) {
    if (!held(at)) {
      // The side stays with the triangles it pulls on; those behind come loose.
      if (const auto torn = tear_at(mesh, at, minus(positions[at], positions[other]), positions)) {
        return Tear{.vertex = *torn, .from = at};
      }
    }
  }
  return std::nullopt;
}

std::optional<ClothHit>
hit_by(const ClothMesh &mesh, std::span<const Real3> positions, const Real3 &origin, const Real3 &direction) {
  float nearest = std::numeric_limits<float>::max();
  std::optional<ClothHit> hit;
  for (const Corner3 &t : mesh.triangles) {
    const Real3 &corner = positions[t[0]];
    const Real3 edge1 = minus(positions[t[1]], corner);
    const Real3 edge2 = minus(positions[t[2]], corner);
    const Real3 across = cross(direction, edge2);
    const float facing = dot(edge1, across);
    if (facing == 0) {
      continue;
    }
    const Real3 from = minus(origin, corner);
    const float u = dot(from, across) / facing;
    const Real3 turned = cross(from, edge1);
    const float v = dot(direction, turned) / facing;
    const float along = dot(edge2, turned) / facing;
    if (u < 0 || v < 0 || u + v > 1 || along < 0 || along >= nearest) {
      continue;
    }
    nearest = along;
    const std::size_t closest = u > v ? (u > 1 - u - v ? 1 : 0) : (v > 1 - u - v ? 2 : 0);
    hit = {.at = {origin[0] + (direction[0] * along),
                  origin[1] + (direction[1] * along),
                  origin[2] + (direction[2] * along)},
           .vertex = t.at(closest)};
  }
  return hit;
}

std::vector<Real3> normals_of(const ClothMesh &mesh, std::span<const Real3> positions) {
  std::vector<Real3> normals(positions.size());
  for (const Corner3 &t : mesh.triangles) {
    const Real3 face = cross(minus(positions[t[1]], positions[t[0]]), minus(positions[t[2]], positions[t[0]]));
    for (const std::uint32_t corner : t) {
      for (std::size_t axis = 0; axis < face.size(); ++axis) {
        normals[corner].at(axis) += face.at(axis);
      }
    }
  }
  for (Real3 &normal : normals) {
    const float size = std::sqrt(dot(normal, normal));
    for (float &part : normal) {
      part = size > 0 ? part / size : 0;
    }
  }
  return normals;
}

} // namespace bl2::physics
