#include "title/travel_rules.hpp"

#include "title/engine_objects.hpp"
#include "title/object_flags.hpp"
#include "title/world_objects.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <span>
#include <vector>

namespace bl2::title {
namespace {

using win32guest::memory::AddressSpace;
using win32guest::services::load32;
using win32guest::services::store32;

// Of the engine's script code: both are followed by where to go on, two bytes.
constexpr std::uint8_t kJump = 0x06;
constexpr std::uint8_t kJumpUnless = 0x07;
// WillowGameInfo.CheckMapChangeConditions goes through all players: "unless this is not the traveller, on to 0x2F7".
constexpr std::array<std::uint8_t, 4> kPastTraveller{kJumpUnless, 0xf7, 0x02, 0x77};

std::uint32_t find_check_of_others(const AddressSpace &memory, std::uint32_t game) {
  const std::uint32_t function = find_field(memory, game, "CheckMapChangeConditions");
  if (function == 0) {
    return 0;
  }
  const std::uint32_t code = load32(memory, function + exe::UStruct_script);
  std::vector<std::uint8_t> bytes(load32(memory, function + exe::UStruct_script + 4));
  if (!memory.read(code, bytes)) {
    return 0;
  }
  // Behind the first byte, which another game of this run may have changed already.
  const auto found = std::ranges::search(bytes, std::span(kPastTraveller).subspan(1));
  return found.empty() || found.begin() == bytes.begin()
             ? 0
             : code + static_cast<std::uint32_t>(found.begin() - bytes.begin()) - 1;
}

} // namespace

void TravelRules::set(const Frame &frame, bool apart) {
  AddressSpace &memory = frame.process.memory();
  const std::uint32_t world = load32(memory, exe::g_World);
  if (world == 0) {
    return;
  }
  if (world_ != world) {
    const std::uint32_t game = value_of(memory, world_info(frame.process, frame.thread_id, world), "Game");
    const std::uint32_t globals =
        game == 0 || find_field(memory, game, "MyGlobals") == 0 ? 0 : value_of(memory, game, "MyGlobals");
    if (globals == 0) {
      return;
    }
    if (const std::uint32_t delay = place_of(memory, globals, "TravelDelay"); delay != delay_) {
      delay_ = delay;
      seconds_ = load32(memory, delay);
    }
    others_ = find_check_of_others(memory, game);
    if (others_ == 0) {
      lucent::error("worlds", "a journey alone waits for the other players: the game's check is not where it was");
    }
    world_ = world;
  }
  if (const std::uint32_t wanted = apart ? 0 : seconds_; load32(memory, delay_) != wanted) {
    store32(memory, delay_, wanted);
  }
  const std::uint8_t wanted = apart ? kJump : kJumpUnless;
  std::uint8_t now = wanted;
  if (others_ != 0 && memory.read(others_, std::span(&now, 1)) && now != wanted) {
    static_cast<void>(memory.write(others_, std::span(&wanted, 1)));
  }
}

} // namespace bl2::title
