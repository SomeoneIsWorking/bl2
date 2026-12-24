#include "title/open_menu.hpp"

#include "title/engine_objects.hpp"

#include <cstdint>

namespace bl2::title {

bool menu_open(const win32guest::memory::AddressSpace &memory) {
  constexpr std::uint32_t kGfxMenuOpen = 0x10000;
  const std::uint32_t player = first_player_controller(memory);
  const std::uint32_t info =
      player == 0 ? 0 : memory.read32(player + exe::PlayerController_playerReplicationInfo).value_or(0);
  if (info == 0) {
    return true;
  }
  return (memory.read32(info + exe::WillowPlayerReplicationInfo_menuFlags).value_or(0) & kGfxMenuOpen) != 0;
}

} // namespace bl2::title
