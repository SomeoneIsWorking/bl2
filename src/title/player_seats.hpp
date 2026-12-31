#pragma once

#include "title/device_rows.hpp"
#include "title/every_frame.hpp"
#include "title/worlds.hpp"

#include "win32guest/process/guest_overrides.hpp"
#include "win32guest/process/host_event_filter.hpp"

#include <SDL3/SDL_events.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace bl2::suspend {
class KeptState;
}

namespace bl2::title {

// Which device plays for whom (plan 0051). The game gives its first player the keyboard, the mouse and the first
// gamepad, and its second player the second gamepad. Here a device plays for whoever the players say: Start or A on one
// that is not the first player's own asks in the main or pause menu, and the controller page has a row for each.
struct PlayerSeats {
  // The player whose device an event of the host's comes from, counted from 0.
  using PlayerOf = std::function<std::uint32_t(const win32guest::memory::AddressSpace &, const SDL_Event &)>;

  std::unique_ptr<win32guest::process::HostEventFilter> events;
  std::vector<win32guest::process::GuestOverride> overrides;
  FrameAction before_frame;
  std::shared_ptr<DeviceRows> rows;
  PlayerOf player_of;
};
PlayerSeats player_seats(Worlds &worlds, suspend::KeptState &kept); // it must outlive the process

} // namespace bl2::title
