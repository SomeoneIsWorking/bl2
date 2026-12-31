#include "title/aim_help.hpp"

#include "title/engine_objects.hpp"
#include "title/play_state.hpp"
#include "title/script_call.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/process/threads.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include "cpu.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace bl2::title {
namespace {

using win32guest::abi::GuestCall;
using win32guest::memory::AddressSpace;
using win32guest::process::Process;
using win32guest::services::load32;
using win32guest::services::store32;

constexpr std::string_view kModule = "bl2.aim-help";
constexpr std::string_view kAim = "GetAdjustedAim";
constexpr std::uint32_t kScratchBytes = 64;
constexpr std::uint32_t kNative = 0x400; // of UFunction's flags

// In parts of the enemy's half width and half height, from the middle.
// The game counts an enemy as at the crosshair up to three half widths beside it when it is near, and one far away.
constexpr float kReachAcross = 3.0F;
constexpr float kReachUp = 1.3F;
constexpr float kHeadFrom = 0.6F; // the head: a shot there stays the player's own
constexpr float kHeadAcross = 0.35F;
constexpr float kBodyLow = -0.3F; // where on the body the shot goes, at the crosshair's height as far as that goes
constexpr float kBodyHigh = 0.4F;
// An enemy wider than this (in Unreal units, 50 to a metre) is hard to miss, and what the player picks of it matters.
constexpr float kWidest = 100;

struct Vec {
  float x = 0;
  float y = 0;
  float z = 0;
};

float load_real(const AddressSpace &memory, std::uint32_t address) {
  return std::bit_cast<float>(load32(memory, address));
}

Vec load_vec(const AddressSpace &memory, std::uint32_t address) {
  return {.x = load_real(memory, address), .y = load_real(memory, address + 4), .z = load_real(memory, address + 8)};
}

void store_vec(AddressSpace &memory, std::uint32_t address, const Vec &value) {
  store32(memory, address, std::bit_cast<std::uint32_t>(value.x));
  store32(memory, address + 4, std::bit_cast<std::uint32_t>(value.y));
  store32(memory, address + 8, std::bit_cast<std::uint32_t>(value.z));
}

// What `object` has in its field `name`; 0 when its class has none.
std::uint32_t value_of(const AddressSpace &memory, std::uint32_t object, std::string_view name) {
  const std::uint32_t field = object == 0 ? 0 : find_field(memory, object, name);
  return field == 0 ? 0 : load32(memory, object + load32(memory, field + exe::UProperty_offset));
}

// The engine's angles have 65536 to a turn.
constexpr float kTurn = 65536;
float radians(std::int32_t angle) {
  return static_cast<float>(static_cast<std::int16_t>(angle)) * (2 * std::numbers::pi_v<float> / kTurn);
}
std::int32_t angle_units(float radians) {
  return static_cast<std::int32_t>(std::lround(radians * (kTurn / (2 * std::numbers::pi_v<float>))));
}

// An enemy as an upright cylinder.
struct Body {
  Vec middle;
  float radius = 0;
  float half_height = 0;
};

std::optional<Body> body_of(const AddressSpace &memory, std::uint32_t enemy) {
  const std::uint32_t cylinder = value_of(memory, enemy, "CylinderComponent");
  if (cylinder == 0) {
    return std::nullopt;
  }
  return Body{.middle = load_vec(memory, enemy + exe::AActor_location),
              .radius = std::bit_cast<float>(value_of(memory, cylinder, "CollisionRadius")),
              .half_height = std::bit_cast<float>(value_of(memory, cylinder, "CollisionHeight"))};
}

struct Aim { // radians
  float pitch;
  float yaw;
};

// Where on `body` a shot from `start` with `aim` goes; nullopt when it is to stay as it is.
std::optional<Vec> aim_point(const Vec &start, const Aim &aim, const Body &body) {
  const float east = body.middle.x - start.x;
  const float north = body.middle.y - start.y;
  const float away = std::hypot(east, north);
  if (away <= body.radius || body.radius <= 0 || body.radius > kWidest || body.half_height <= 0) {
    return std::nullopt;
  }
  const float beside = std::remainder(aim.yaw - std::atan2(north, east), 2 * std::numbers::pi_v<float>);
  if (std::abs(beside) > 1) {
    return std::nullopt;
  }
  const float across = std::abs(away * std::tan(beside)) / body.radius;
  const float up = (start.z + away * std::tan(aim.pitch) - body.middle.z) / body.half_height;
  if (across > kReachAcross || std::abs(up) > kReachUp || (up > kHeadFrom && across < kHeadAcross)) {
    return std::nullopt;
  }
  Vec point = body.middle;
  point.z += std::clamp(up, kBodyLow, kBodyHigh) * body.half_height;
  return point;
}

} // namespace

struct AimHelp::Shot {
  Process &process;
  std::uint32_t thread_id;
  std::uint32_t player; // their controller
  std::uint32_t pawn;
  Vec start;
};

AimHelp::AimHelp(win32guest::imports::Catalog &catalog, std::function<bool()> on) : on_(std::move(on)) {
  const std::array services{win32guest::imports::Service{{kModule, kAim},
                                                         [](GuestCall &call, Process &process) {
                                                           process.extension<AimHelp>().aim(call, process);
                                                         },
                                                         2}};
  catalog.add(services);
}

PlayerTickAction AimHelp::install_action() {
  return [](const PlayerTick &tick) {
    auto &help = tick.process.extension<AimHelp>();
    if (!help.installed_) {
      help.install(tick);
    }
  };
}

// WillowWeapon.GetAdjustedAim(StartFireLoc) is script, "return Instigator.GetAdjustedAimFor(self, StartFireLoc)", which
// adds the weapon's inaccuracy to the player's view. All shots but a vehicle's ask it; spread comes after it. It
// becomes a native function, ours.
void AimHelp::install(const PlayerTick &tick) {
  AddressSpace &memory = tick.process.memory();
  const std::uint32_t pawn = load32(memory, tick.player + exe::PlayerController_pawn);
  const std::uint32_t weapon = value_of(memory, pawn, "Weapon");
  const std::uint32_t function = weapon == 0 ? 0 : find_field(memory, weapon, kAim);
  if (function == 0 || !object_named(memory, load32(memory, function + exe::UObject_outer), "WillowWeapon")) {
    return;
  }
  const auto scratch = tick.process.heaps().allocate(tick.process.heaps().process_heap(), kScratchBytes, true);
  if (!scratch) {
    throw std::runtime_error("no guest room for the aim help");
  }
  scratch_ = *scratch;
  function_ = function;
  store32(memory, function + exe::UFunction_code, tick.process.thunks().bind({kModule, kAim}));
  store32(memory, function + exe::UFunction_flags, load32(memory, function + exe::UFunction_flags) | kNative);
  installed_ = true;
}

// GetAdjustedAim as a native function: (the caller's frame, result), __thiscall on the weapon.
void AimHelp::aim(GuestCall &call, Process &process) {
  AddressSpace &memory = process.memory();
  const std::uint32_t weapon = call.cpu().reg[kX86pEcx];
  const std::uint32_t frame = call.arg(0);
  const std::uint32_t result = call.arg(1);
  Vec start;
  if (load32(memory, frame + exe::ScriptFrame_function) == function_) {
    // The engine's own call: the frame is this function's, with the parameter in it.
    start = load_vec(memory, load32(memory, frame + exe::ScriptFrame_locals));
  } else {
    const std::array<std::uint32_t, 2> into = {load32(memory, frame + exe::ScriptFrame_object), scratch_};
    static_cast<void>(process.threads().running(call.thread_id()).call_member(exe::ScriptFrame_Step, frame, into));
    store32(memory, frame + exe::ScriptFrame_code, load32(memory, frame + exe::ScriptFrame_code) + 1);
    start = load_vec(memory, scratch_);
  }
  const std::uint32_t pawn = value_of(memory, weapon, "Instigator");
  std::array<std::int32_t, 3> rotation{};
  if (pawn != 0) {
    // GetAdjustedAimFor(the weapon, the start): the rotation comes after them
    store32(memory, scratch_, weapon);
    store_vec(memory, scratch_ + 4, start);
    run_script(process, call.thread_id(), pawn, "GetAdjustedAimFor", scratch_);
    for (std::uint32_t i = 0; i < 3; ++i) {
      rotation.at(i) = static_cast<std::int32_t>(load32(memory, scratch_ + 16 + i * 4));
    }
    const std::uint32_t player = value_of(memory, pawn, "Controller");
    if (player != 0 && player == first_player_controller(memory)) {
      ++shots_;
      if (on_()) {
        bend({.process = process, .thread_id = call.thread_id(), .player = player, .pawn = pawn, .start = start},
             rotation);
      }
    }
  }
  for (std::uint32_t i = 0; i < 3; ++i) {
    store32(memory, result + i * 4, static_cast<std::uint32_t>(rotation.at(i)));
  }
  call.ret(result);
}

void AimHelp::bend(const Shot &shot, std::array<std::int32_t, 3> &rotation) {
  AddressSpace &memory = shot.process.memory();
  const std::uint32_t enemy = enemy_at_crosshair(memory);
  const std::optional<Body> body = enemy == 0 ? std::nullopt : body_of(memory, enemy);
  if (!body) {
    return;
  }
  const auto pitch = static_cast<std::int32_t>(load32(memory, shot.player + exe::AActor_rotation));
  const auto yaw = static_cast<std::int32_t>(load32(memory, shot.player + exe::AActor_rotation + 4));
  const std::optional<Vec> point = aim_point(shot.start, {.pitch = radians(pitch), .yaw = radians(yaw)}, *body);
  if (!point) {
    return;
  }
  // FastTrace(to, from, the box's extent, as a bullet), then its answer: whether nothing of the level is between
  constexpr std::uint32_t kAnswer = 40;
  store_vec(memory, scratch_, *point);
  store_vec(memory, scratch_ + 12, shot.start);
  store_vec(memory, scratch_ + 24, {});
  store32(memory, scratch_ + 36, 1);
  store32(memory, scratch_ + kAnswer, 0);
  run_script(shot.process, shot.thread_id, shot.pawn, "FastTrace", scratch_);
  if ((load32(memory, scratch_ + kAnswer) & 1U) == 0) {
    return;
  }
  const float east = point->x - shot.start.x;
  const float north = point->y - shot.start.y;
  const float to_pitch = std::atan2(point->z - shot.start.z, std::hypot(east, north));
  const float by_yaw = std::remainder(std::atan2(north, east) - radians(yaw), 2 * std::numbers::pi_v<float>);
  rotation[0] += angle_units(to_pitch - radians(pitch));
  rotation[1] += angle_units(by_yaw);
  ++bent_;
}

void AimHelp::save(win32guest::state::Writer &out, Process & /*process*/) {
  out.value(installed_);
  for (const std::uint32_t word : {function_, scratch_, shots_, bent_}) {
    out.value(word);
  }
}

void AimHelp::load(win32guest::state::Reader &in, Process & /*process*/) {
  installed_ = in.value<bool>();
  for (std::uint32_t *const word : {&function_, &scratch_, &shots_, &bent_}) {
    *word = in.value<std::uint32_t>();
  }
}

void AimHelp::report() const {
  if (shots_ != 0) {
    lucent::info("aim-help", "{} of the player's {} shots went to the enemy at the crosshair", bent_, shots_);
  }
}

} // namespace bl2::title
