#include "title/play_state.hpp"

#include "title/engine_objects.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include "cpu.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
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

// Whether one of the movies in the array at `list` is there to be used. The game's thread may be changing it.
bool takes_input(const win32guest::memory::AddressSpace &memory, std::uint32_t list) {
  constexpr std::uint32_t kMost = 64;
  const std::uint32_t movies = memory.read32(list).value_or(0);
  const std::uint32_t count = std::min(memory.read32(list + 4).value_or(0), kMost);
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint32_t movie = memory.read32(movies + i * 4).value_or(0);
    if (movie != 0 && memory.read32(movie + exe::OpenMovie_visible).value_or(0) != 0 &&
        memory.read32(movie + exe::OpenMovie_takesInput).value_or(0) != 0) {
      return true;
    }
  }
  return false;
}

// A true-or-false field of the game's objects.
struct Flag {
  std::uint32_t offset = 0;
  std::uint32_t mask = 0;
};

Flag flag_of(const win32guest::memory::AddressSpace &memory, std::uint32_t object, std::string_view name) {
  const std::uint32_t field = find_field(memory, object, name);
  if (field == 0) {
    throw std::runtime_error("an object of the game has no " + std::string(name));
  }
  return {.offset = win32guest::services::load32(memory, field + exe::UProperty_offset),
          .mask = win32guest::services::load32(memory, field + exe::UBoolProperty_mask)};
}

void set_flag(win32guest::memory::AddressSpace &memory, std::uint32_t object, const Flag &flag, bool value) {
  const std::uint32_t place = object + flag.offset;
  const std::uint32_t others = win32guest::services::load32(memory, place) & ~flag.mask;
  win32guest::services::store32(memory, place, value ? others | flag.mask : others);
}

// The engine runs PlayerController.PlayerTick once a frame for each player, before it handles their input.
class Toggles {
public:
  void before(win32guest::abi::GuestCall &call, win32guest::memory::AddressSpace &memory) {
    const std::uint32_t function = call.arg(0);
    const std::uint32_t name = win32guest::services::load32(memory, function + exe::UObject_name);
    if (tick_ == 0 && !known_others_.contains(name)) {
      if (object_named(memory, function, "PlayerTick")) {
        tick_ = name;
      } else {
        known_others_.insert(name);
      }
    }
    if (tick_ == 0 || name != tick_) {
      return;
    }
    const std::uint32_t player = call.cpu().reg[kX86pEcx];
    if (player != first_player_controller(memory)) {
      return;
    }
    // A level may bring a player of another class.
    const std::uint32_t player_class = win32guest::services::load32(memory, player + exe::UObject_class);
    if (player_class != class_) {
      class_ = player_class;
      crouch_ = flag_of(memory, player, "bCrouchToggle");
      zoom_ = flag_of(memory, player, "bZoomToggle");
    }
    set_flag(memory, player, crouch_, true);
    set_flag(memory, player, zoom_, false);
  }

private:
  std::uint32_t tick_ = 0; // g_Names index of PlayerTick
  std::unordered_set<std::uint32_t> known_others_;
  std::uint32_t class_ = 0;
  Flag crouch_;
  Flag zoom_;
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

bool Crosshair::on_enemy(const win32guest::memory::AddressSpace &memory) {
  constexpr std::uint32_t kRed = 2;
  const std::uint32_t hud = follow(memory, first_player_controller(memory), "myHUD", hud_);
  const std::uint32_t movie = follow(memory, hud, "HUDMovie", movie_);
  return (follow(memory, movie, "DesiredCrosshairColor", color_) & 0xFFU) == kRed;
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

win32guest::process::GuestOverride menus_by_touch_override(std::function<bool()> touching) {
  return {
      .module = "Borderlands2.exe",
      .address = exe::WillowPlayerInput_UpdateUsingGamepad,
      .name = "WillowPlayerInput_UpdateUsingGamepad",
      .handler =
          [touching = std::move(touching)](win32guest::abi::GuestCall &call, win32guest::process::Process &process) {
            win32guest::memory::AddressSpace &memory = process.memory();
            if (touching()) {
              win32guest::services::store32(memory, exe::g_GamepadInUse, shown(memory) == Shown::kPlay ? 1U : 0U);
            }
            const std::uint32_t place = call.cpu().reg[kX86pEcx] + exe::PlayerInput_flags;
            const std::uint32_t in_use = win32guest::services::load32(memory, exe::g_GamepadInUse) & 1U;
            win32guest::services::store32(memory, place, (win32guest::services::load32(memory, place) & ~1U) | in_use);
            call.ret(0);
          },
      .stdcall_arguments = 0};
}

ScriptEventListener toggles_by_touch(std::function<bool()> touching) {
  return [touching = std::move(touching), toggles = std::make_shared<Toggles>()](
             win32guest::abi::GuestCall &call, win32guest::process::Process &process) {
    if (touching()) {
      toggles->before(call, process.memory());
    }
  };
}

} // namespace bl2::title
