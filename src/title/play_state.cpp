#include "title/play_state.hpp"

#include "title/engine_objects.hpp"
#include "title/object_flags.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include "cpu.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>

namespace bl2::title {
namespace {

// What `object` has in its field `name`, a number or the object it points at; 0 for none. `offset` keeps where the
// field lies.
std::uint32_t follow(const win32guest::memory::AddressSpace &memory,
                     std::uint32_t object,
                     std::string_view name,
                     std::uint32_t &offset) {
  if (object == 0) {
    return 0;
  }
  if (offset == 0) {
    const std::uint32_t field = find_field(memory, object, name);
    offset = field == 0 ? 0 : memory.read32(field + exe::UProperty_offset).value_or(0);
  }
  return offset == 0 ? 0 : memory.read32(object + offset).value_or(0);
}

// A line of text over the game, such as that a player has joined, stays among the movies once it is gone from the
// screen, and has the mark for input but not the one for the focus.
bool is_menu(const win32guest::memory::AddressSpace &memory, std::uint32_t movie) {
  return memory.read32(movie + exe::OpenMovie_takesInput).value_or(0) != 0 &&
         memory.read32(movie + exe::OpenMovie_takesFocus).value_or(0) != 0;
}

// Whether one of the movies in the array at `list` is there to be used. The game's thread may be changing it.
bool takes_input(const win32guest::memory::AddressSpace &memory, std::uint32_t list) {
  constexpr std::uint32_t kMost = 64;
  const std::uint32_t movies = memory.read32(list).value_or(0);
  const std::uint32_t count = std::min(memory.read32(list + 4).value_or(0), kMost);
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint32_t movie = memory.read32(movies + i * 4).value_or(0);
    if (movie != 0 && memory.read32(movie + exe::OpenMovie_visible).value_or(0) != 0 && is_menu(memory, movie)) {
      return true;
    }
  }
  return false;
}

// The movies on the screen, each an OpenMovie.
std::vector<std::uint32_t> open_movies(const win32guest::memory::AddressSpace &memory) {
  constexpr std::uint32_t kMost = 64;
  const std::uint32_t player = memory.read32(exe::g_MoviePlayer).value_or(0);
  const std::uint32_t movies = player == 0 ? 0 : memory.read32(player + exe::MoviePlayer_open).value_or(0);
  const std::uint32_t count =
      movies == 0 ? 0 : std::min(memory.read32(player + exe::MoviePlayer_open + 4).value_or(0), kMost);
  std::vector<std::uint32_t> open;
  for (std::uint32_t i = 0; i < count; ++i) {
    if (const std::uint32_t movie = memory.read32(movies + i * 4).value_or(0); movie != 0) {
      open.push_back(movie);
    }
  }
  return open;
}

// What a player by touch has otherwise than the options say, set anew before each tick.
class TouchWays {
public:
  void before(const PlayerTick &tick, bool runs, float panel_scale) {
    win32guest::memory::AddressSpace &memory = tick.process.memory();
    // A level may bring a player of another class.
    const std::uint32_t player_class = win32guest::services::load32(memory, tick.player + exe::UObject_class);
    if (player_class != class_) {
      class_ = player_class;
      crouch_toggles_ = flag_of(memory, tick.player, "bCrouchToggle");
      zoom_toggles_ = flag_of(memory, tick.player, "bZoomToggle");
      sprint_ = flag_of(memory, tick.player, "bPressedSprint");
      duck_ = 0;
      panel_scale_ = 0;
    }
    set_flag(memory, tick.player, crouch_toggles_, true);
    set_flag(memory, tick.player, zoom_toggles_, false);
    // The game sizes its panels by it as they are made. It is the consoles' setting, which the PC's options leave out.
    if (const std::uint32_t scale = std::bit_cast<std::uint32_t>(panel_scale);
        follow(memory, tick.player, "HUDScaleE", panel_scale_) != scale && panel_scale_ != 0) {
      win32guest::services::store32(memory, tick.player + panel_scale_, scale);
    }
    // What the run button leaves for the tick, which then runs unless the player shoots, runs already and so on. The
    // button itself would also stand a crouched player up.
    if (runs && (follow(memory, tick.player, "bDuck", duck_) & 0xFFU) == 0) {
      set_flag(memory, tick.player, sprint_, true);
    }
  }

private:
  std::uint32_t class_ = 0;
  Flag crouch_toggles_;
  Flag zoom_toggles_;
  Flag sprint_;
  std::uint32_t duck_ = 0; // its offset, as is the next
  std::uint32_t panel_scale_ = 0;
};

} // namespace

Shown shown(const win32guest::memory::AddressSpace &memory) {
  const std::uint32_t movies = memory.read32(exe::g_MoviePlayer).value_or(0);
  if (movies != 0 &&
      (takes_input(memory, movies + exe::MoviePlayer_open) || takes_input(memory, movies + exe::MoviePlayer_inWorld))) {
    return Shown::kMenu;
  }
  const std::uint32_t player = first_player_controller(memory);
  return player != 0 && memory.read32(player + exe::PlayerController_pawn).value_or(0) != 0 ? Shown::kPlay
                                                                                            : Shown::kNothing;
}

std::vector<std::uint32_t> open_menus(const win32guest::memory::AddressSpace &memory) {
  std::vector<std::uint32_t> menus;
  for (const std::uint32_t movie : open_movies(memory)) {
    if (is_menu(memory, movie)) {
      if (const std::uint32_t object = memory.read32(movie + exe::OpenMovie_object).value_or(0); object != 0) {
        menus.push_back(object);
      }
    }
  }
  return menus;
}

bool movie_open(const win32guest::memory::AddressSpace &memory, std::uint32_t object) {
  return std::ranges::any_of(open_movies(memory), [&](std::uint32_t movie) {
    return memory.read32(movie + exe::OpenMovie_object) == object;
  });
}

std::uint32_t menu_owner(const win32guest::memory::AddressSpace &memory, std::uint32_t menu) {
  const std::uint32_t owner = find_field(memory, menu, "WPCOwner");
  return owner == 0 ? 0 : memory.read32(menu + memory.read32(owner + exe::UProperty_offset).value_or(0)).value_or(0);
}

bool has_menu(const win32guest::memory::AddressSpace &memory, std::uint32_t player) {
  const std::uint32_t controller = player_controller(memory, player);
  return controller != 0 && std::ranges::any_of(open_menus(memory), [&](std::uint32_t menu) {
           return menu_owner(memory, menu) == controller;
         });
}

bool FirstMenu::opens() const {
  const win32guest::memory::AddressSpace *const memory = memory_;
  if (memory == nullptr) {
    return false;
  }
  bool found = false;
  for (const std::uint32_t movie : open_movies(*memory)) {
    const std::uint32_t object = memory->read32(movie + exe::OpenMovie_object).value_or(0);
    const std::uint32_t type = object == 0 ? 0 : memory->read32(object + exe::UObject_class).value_or(0);
    if (type == 0) {
      continue;
    }
    if (!wants_title_ && object_named(*memory, type, "WillowGFxMoviePressStart")) {
      return false;
    }
    found = found || (memory->read32(movie + exe::OpenMovie_visible).value_or(0) != 0 &&
                      memory->read32(movie + exe::OpenMovie_takesInput).value_or(0) != 0);
  }
  return found;
}

bool Crosshair::on_enemy(const win32guest::memory::AddressSpace &memory) {
  constexpr std::uint32_t kRed = 2;
  const std::uint32_t hud = follow(memory, first_player_controller(memory), "myHUD", hud_);
  const std::uint32_t movie = follow(memory, hud, "HUDMovie", movie_);
  return (follow(memory, movie, "DesiredCrosshairColor", color_) & 0xFFU) == kRed;
}

std::uint32_t enemy_at_crosshair(const win32guest::memory::AddressSpace &memory) {
  std::uint32_t hud = 0;
  std::uint32_t movie = 0;
  std::uint32_t target = 0;
  if (!Crosshair().on_enemy(memory)) {
    return 0;
  }
  const std::uint32_t shown = follow(memory, first_player_controller(memory), "myHUD", hud);
  // An interface: the object, then its methods.
  return follow(memory, follow(memory, shown, "HUDMovie", movie), "CurrentTargetable", target);
}

bool Chances::to_use(const win32guest::memory::AddressSpace &memory) {
  constexpr std::array<std::string_view, 4> kThings{
      "CurrentUsableObject", "CurrentTouchedPickupable", "CurrentSeenPickupable", "ReviveTarget"};
  const std::uint32_t player = first_player_controller(memory);
  for (std::size_t i = 0; i < kThings.size(); ++i) {
    if (follow(memory, player, kThings.at(i), offsets_.at(i)) != 0) {
      return true;
    }
  }
  return false;
}

bool Chances::action_skill(const win32guest::memory::AddressSpace &memory) {
  constexpr std::uint32_t kFirstWithSkill = 5;
  const std::uint32_t character = follow(memory, first_player_controller(memory), "PlayerReplicationInfo", character_);
  return follow(memory, character, "ExpLevel", level_) >= kFirstWithSkill;
}

std::uint32_t Chances::pawn(const win32guest::memory::AddressSpace &memory) {
  const std::uint32_t player = first_player_controller(memory);
  const std::uint32_t pawn = player == 0 ? 0 : memory.read32(player + exe::PlayerController_pawn).value_or(0);
  if (pawn == 0) {
    return 0;
  }
  if (const std::uint32_t type = memory.read32(pawn + exe::UObject_class).value_or(0); type != pawn_class_) {
    pawn_class_ = type;
    vehicle_ = find_field(memory, pawn, "Driver") != 0;
    const std::uint32_t second = find_field(memory, pawn, "OffHandWeapon");
    second_weapon_ = second == 0 ? 0 : memory.read32(second + exe::UProperty_offset).value_or(0);
  }
  return pawn;
}

bool Chances::driving(const win32guest::memory::AddressSpace &memory) {
  return pawn(memory) != 0 && vehicle_;
}

bool Chances::two_guns(const win32guest::memory::AddressSpace &memory) {
  const std::uint32_t character = pawn(memory);
  return character != 0 && second_weapon_ != 0 && memory.read32(character + second_weapon_).value_or(0) != 0;
}

win32guest::process::GuestOverride menus_by_touch_override(std::function<bool()> touching,
                                                           std::function<bool()> typing) {
  return {.module = "Borderlands2.exe",
          .address = exe::WillowPlayerInput_UpdateUsingGamepad,
          .name = "WillowPlayerInput_UpdateUsingGamepad",
          .handler =
              [touching = std::move(touching), typing = std::move(typing)](win32guest::abi::GuestCall &call,
                                                                           win32guest::process::Process &process) {
                win32guest::memory::AddressSpace &memory = process.memory();
                if (touching()) {
                  win32guest::services::store32(
                      memory, exe::g_GamepadInUse, shown(memory) == Shown::kPlay && !typing() ? 1U : 0U);
                }
                const std::uint32_t place = call.cpu().reg[kX86pEcx] + exe::PlayerInput_flags;
                const std::uint32_t in_use = win32guest::services::load32(memory, exe::g_GamepadInUse) & 1U;
                win32guest::services::store32(
                    memory, place, (win32guest::services::load32(memory, place) & ~1U) | in_use);
                call.ret(0);
              },
          .stdcall_arguments = 0};
}

PlayerTickAction
ways_by_touch(std::function<bool()> touching, std::function<bool()> runs, std::function<float()> panel_scale) {
  return [touching = std::move(touching),
          runs = std::move(runs),
          panel_scale = std::move(panel_scale),
          ways = std::make_shared<TouchWays>()](const PlayerTick &tick) {
    if (touching()) {
      ways->before(tick, runs(), panel_scale());
    }
  };
}

} // namespace bl2::title
