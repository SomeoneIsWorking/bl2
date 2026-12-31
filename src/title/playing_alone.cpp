#include "title/playing_alone.hpp"

#include "title/engine_objects.hpp"
#include "title/object_flags.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <span>
#include <string_view>
#include <vector>

namespace bl2::title {
namespace {

using win32guest::memory::AddressSpace;
using win32guest::services::load32;

// Of the engine's script code.
constexpr std::uint8_t kZero = 0x25;
constexpr std::uint8_t kOne = 0x26;
constexpr std::uint8_t kEndOfArguments = 0x16;
// The end of "GetNumPlayers() == 1".
constexpr std::array<std::uint8_t, 3> kIsOne{kEndOfArguments, kOne, kEndOfArguments};

// Where that 1 is in a function of `object`'s class; 0 when it is not there once.
std::uint32_t find_one(const AddressSpace &memory, std::uint32_t object, std::string_view name) {
  const std::uint32_t function = find_field(memory, object, name);
  if (function == 0) {
    return 0;
  }
  const std::uint32_t code = load32(memory, function + exe::UStruct_script);
  std::vector<std::uint8_t> bytes(load32(memory, function + exe::UStruct_script + 4));
  if (!memory.read(code, bytes)) {
    return 0;
  }
  const auto found = std::ranges::search(bytes, kIsOne);
  if (found.empty() || !std::ranges::search(std::ranges::subrange(found.end(), bytes.end()), kIsOne).empty()) {
    return 0;
  }
  return code + static_cast<std::uint32_t>(found.begin() - bytes.begin()) + 1;
}

} // namespace

void PlayingAlone::set(const Frame &frame, bool others) {
  if (others == others_) {
    return;
  }
  AddressSpace &memory = frame.process.memory();
  if (!found_) {
    const std::uint32_t controller = first_player_controller(memory);
    const std::uint32_t hud =
        controller == 0 || find_field(memory, controller, "myHUD") == 0 ? 0 : value_of(memory, controller, "myHUD");
    const std::uint32_t movie =
        hud == 0 || find_field(memory, hud, "HUDMovie") == 0 ? 0 : value_of(memory, hud, "HUDMovie");
    if (movie == 0) {
      return;
    }
    ones_ = {find_one(memory, movie, "AddTrainingText"), find_one(memory, hud, "TryFakePauseInSinglePlayer")};
    found_ = true;
    if (std::ranges::count(ones_, 0U) != 0) {
      lucent::error("worlds", "one player's help or inventory may stop the other's game: its check is not as known");
    }
  }
  const std::uint8_t alone = others ? kZero : kOne; // no region counts 0 players while somebody asks
  for (const std::uint32_t one : ones_) {
    if (one != 0) {
      static_cast<void>(memory.write(one, std::span(&alone, 1)));
    }
  }
  others_ = others;
}

} // namespace bl2::title
