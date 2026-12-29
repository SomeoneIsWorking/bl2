#pragma once

#include "title/device_rows.hpp"
#include "title/every_frame.hpp"

#include "win32guest/process/guest_overrides.hpp"
#include "win32guest/process/host_event_filter.hpp"

#include <memory>
#include <vector>

namespace bl2::title {

// Which device plays for whom (plan 0051). The game gives its first player the keyboard, the mouse and the first
// gamepad, and its second player the second gamepad. Here a device plays for whoever the players say: Start or A on one
// that is not the first player's own asks in the main or pause menu, and the controller page has a row for each.
struct PlayerSeats {
  std::unique_ptr<win32guest::process::HostEventFilter> events;
  std::vector<win32guest::process::GuestOverride> overrides;
  FrameAction before_frame;
  std::shared_ptr<DeviceRows> rows;
};
PlayerSeats player_seats();

} // namespace bl2::title
