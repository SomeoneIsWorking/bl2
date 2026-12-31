#include "title/shared_halves.hpp"

#include "title/engine_objects.hpp"
#include "title/object_flags.hpp"

#include "win32guest/services/guest_buffers.hpp"

#include <algorithm>

namespace bl2::title {
namespace {

using win32guest::memory::AddressSpace;
using win32guest::services::load32;
using win32guest::services::store32;

// How a screen is shared by two, as the engine counts it: one above the other, or side by side.
constexpr std::uint8_t kAbove = 1;
constexpr std::uint8_t kBeside = 2;

bool wants_whole_picture(const AddressSpace &memory, std::uint32_t player) {
  const std::uint32_t controller = load32(memory, player + exe::LocalPlayer_actor);
  return controller == 0 || value_of(memory, controller, "Pawn") == 0 ||
         has_flag(memory, controller, flag_of(memory, controller, "bCinematicMode"));
}

} // namespace

bool keep_halves(AddressSpace &memory, std::span<const std::uint32_t> players) {
  if (players.size() != 2 || std::ranges::none_of(players, [&](std::uint32_t player) {
        return wants_whole_picture(memory, player);
      })) {
    return false;
  }
  const std::uint32_t client = value_of(memory, players.front(), "ViewportClient");
  const std::uint32_t wanted = place_of(memory, client, "DesiredSplitscreenType");
  auto shape = static_cast<std::uint8_t>(load32(memory, wanted));
  if (shape != kAbove && shape != kBeside) {
    shape = kAbove;
  }
  static_cast<void>(memory.write(place_of(memory, client, "ActiveSplitscreenType"), std::span(&shape, 1)));
  // An array of shapes, each an array with a player's width, height, left and top as parts of the picture.
  const std::uint32_t shapes = load32(memory, place_of(memory, client, "SplitscreenInfo"));
  const std::uint32_t halves = load32(memory, shapes + shape * 12U);
  for (std::uint32_t i = 0; i < 2; ++i) {
    const std::uint32_t size = place_of(memory, players[i], "Size");
    const std::uint32_t origin = place_of(memory, players[i], "Origin");
    for (std::uint32_t axis = 0; axis < 8; axis += 4) {
      store32(memory, size + axis, load32(memory, halves + i * 16 + axis));
      store32(memory, origin + axis, load32(memory, halves + i * 16 + 8 + axis));
    }
  }
  return true;
}

} // namespace bl2::title
