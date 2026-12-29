#pragma once

#include "title/player_tick.hpp"

#include "win32guest/memory/address_space.hpp"
#include "win32guest/process/guest_overrides.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <vector>

namespace bl2::title {

// What the player has before them.
enum class Shown : std::uint8_t {
  kNothing, // logos, loading: there is nothing to steer
  kMenu,    // the main menu, the pause menu, the status menu or a dialog
  kPlay,
};
// Any thread may ask while the game runs.
Shown shown(const win32guest::memory::AddressSpace &memory);

// The menus, dialogs and the like that take input, as the GFxMoviePlayer each belongs to.
std::vector<std::uint32_t> open_menus(const win32guest::memory::AddressSpace &memory);
// The PlayerController one of them belongs to; 0 when it says none.
std::uint32_t menu_owner(const win32guest::memory::AddressSpace &memory, std::uint32_t menu);
// Whether the movie of `object`, a GFxMoviePlayer, plays; `object` itself may be gone.
bool movie_open(const win32guest::memory::AddressSpace &memory, std::uint32_t object);
// Whether one of them is the player's own, 0 for the first.
bool has_menu(const win32guest::memory::AddressSpace &memory, std::uint32_t player);

// The start of the game: whether the main menu, or a question the game asks before it, is open. The title screen before
// them takes input too, and counts only for one who `wants_title`.
class FirstMenu {
public:
  explicit FirstMenu(bool wants_title) : wants_title_(wants_title) {}
  void watch(const win32guest::memory::AddressSpace &memory) {
    memory_ = &memory;
  }
  // From any thread; false until watch().
  [[nodiscard]] bool opens() const;

private:
  bool wants_title_;
  std::atomic<const win32guest::memory::AddressSpace *> memory_ = nullptr;
};

// Whether the game draws its crosshair red: an enemy is under it. Asked from one thread.
class Crosshair {
public:
  bool on_enemy(const win32guest::memory::AddressSpace &memory);

private:
  // Fields' offsets, 0 until an object that has them was seen.
  std::uint32_t hud_ = 0;
  std::uint32_t movie_ = 0;
  std::uint32_t color_ = 0;
};

// The enemy that makes the first player's crosshair red; 0 for none.
std::uint32_t enemy_at_crosshair(const win32guest::memory::AddressSpace &memory);

// What the player could do now. Asked from one thread.
class Chances {
public:
  // Something in reach that the use button acts on: a switch, a chest, a thing to pick up, a friend who is down.
  bool to_use(const win32guest::memory::AddressSpace &memory);
  // A character has one from their fifth level on.
  bool action_skill(const win32guest::memory::AddressSpace &memory);
  // The gunzerker holds a second weapon, which the aiming button then fires.
  bool two_guns(const win32guest::memory::AddressSpace &memory);
  bool driving(const win32guest::memory::AddressSpace &memory);

private:
  // The player's pawn, its class looked at; 0 for none.
  std::uint32_t pawn(const win32guest::memory::AddressSpace &memory);

  std::array<std::uint32_t, 4> offsets_{}; // as in Crosshair
  std::uint32_t character_ = 0;
  std::uint32_t level_ = 0;
  std::uint32_t pawn_class_ = 0;
  bool vehicle_ = false;
  std::uint32_t second_weapon_ = 0; // its offset, 0 when this pawn has none
};

// The game drops the mouse in its menus while a gamepad is in use, and the controls on the screen are one to it. While
// `touching()`, its menus take the mouse and play has the gamepad, or the keyboard while `typing()` (bl2-decomp
// docs/notes/look-input.md).
win32guest::process::GuestOverride menus_by_touch_override(std::function<bool()> touching,
                                                           std::function<bool()> typing);

// While `touching()`, a press of the game's crouch button toggles, and aiming lasts as long as its button is held,
// whatever the player's options say; and while `runs()` too, a player who stands runs whenever the game lets them. The
// panels shown in play (health, ammunition, the map) are `panel_scale()` times as large.
PlayerTickAction
ways_by_touch(std::function<bool()> touching, std::function<bool()> runs, std::function<float()> panel_scale);

} // namespace bl2::title
