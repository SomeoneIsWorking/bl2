#pragma once

#include "title/player_tick.hpp"

#include "win32guest/imports/catalog.hpp"
#include "win32guest/process/host_extension.hpp"

#include <array>
#include <cstdint>
#include <functional>

namespace bl2::title {

// A shot fired with an enemy at the crosshair leaves as if the player had aimed at that enemy's body (plan 0049). The
// view stays. What the weapon then does to the shot, its spread and the bullet's flight, stays the game's.
class AimHelp final : public win32guest::process::HostExtension {
public:
  // Adds its service to `catalog`; call before the process is made. `on` is asked at every shot.
  AimHelp(win32guest::imports::Catalog &catalog, std::function<bool()> on);

  // Puts it in the way of the game's own aiming, once the player holds a weapon.
  static PlayerTickAction install_action();
  // How many shots of the player's there were, and how many it bent.
  void report() const;

  void save(win32guest::state::Writer &out, win32guest::process::Process &process) override;
  void load(win32guest::state::Reader &in, win32guest::process::Process &process) override;

private:
  struct Shot;
  void install(const PlayerTick &tick);
  void aim(win32guest::abi::GuestCall &call, win32guest::process::Process &process);
  // Turns `rotation` (pitch, yaw) from the player's own aim to the enemy at the crosshair.
  void bend(const Shot &shot, std::array<std::int32_t, 3> &rotation);

  std::function<bool()> on_;
  bool installed_ = false;
  std::uint32_t function_ = 0; // GetAdjustedAim
  std::uint32_t scratch_ = 0;  // guest memory for the parameters of the functions run here
  std::uint32_t shots_ = 0;
  std::uint32_t bent_ = 0;
};

} // namespace bl2::title
