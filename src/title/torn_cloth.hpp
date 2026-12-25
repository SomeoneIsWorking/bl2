#pragma once

#include "win32guest/process/guest_overrides.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace bl2::title {

// A vertex as the game hands it to the renderer.
struct SkinnedVertex {
  std::array<float, 3> position{};
  std::uint32_t colour = 0;
  std::array<std::uint8_t, 4> tangent{};
  std::array<std::uint8_t, 4> normal{}; // the fourth is the side the third axis is on
  std::array<float, 4> places{};        // in the textures, two of them
};

// Which vertices of a mesh a torn cloth is.
struct TornCloth {
  std::span<const std::uint32_t> to_vertex; // the mesh's vertex for each the cloth began with
  std::span<const std::uint32_t> parents;   // for each it has now, the one it was torn from
  std::size_t mesh_vertices = 0;            // those tearing added follow the mesh's own
};

// Gives each vertex tearing added the colour and the tangent of the one it was torn from, the tangent turned to lie
// across its own normal.
void finish_torn_vertices(const TornCloth &cloth, std::span<SkinnedVertex> vertices);

// The game leaves both out, so they are whatever the memory held and torn cloth turns dark for single frames
// (issue 0041). It makes a cloth's vertices in two places.
std::vector<win32guest::process::GuestOverride> torn_cloth_overrides();

} // namespace bl2::title
