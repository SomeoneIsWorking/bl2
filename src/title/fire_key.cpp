#include "title/fire_key.hpp"

#include "title/engine_objects.hpp"
#include "title/script_call.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace bl2::title {
namespace {

using win32guest::memory::AddressSpace;
using win32guest::services::load32;

constexpr std::string_view kMouse = "LeftMouseButton";
constexpr std::string_view kKey = "LeftAlt"; // the thumb's, and no other action's
// One of WillowPlayerInput.KeyRebindings: the key an action has by default and the one it has now, two names.
constexpr std::uint32_t kPairBytes = 16;
constexpr std::uint32_t kNowAt = 8;

// Where `object`'s field `name` lies; 0 when its class has none.
std::uint32_t place_of(const AddressSpace &memory, std::uint32_t object, std::string_view name) {
  const std::uint32_t field = object == 0 ? 0 : find_field(memory, object, name);
  return field == 0 ? 0 : object + load32(memory, field + exe::UProperty_offset);
}

// The game's own text of its changed keys, "default,now,default,now"; and whether FIRE needs no key of ours.
struct Changed {
  std::string text;
  bool has_fire = false;
};
Changed changed_keys(const AddressSpace &memory, std::uint32_t list) {
  Changed changed;
  const std::uint32_t pairs = load32(memory, list);
  for (std::uint32_t i = 0; i < load32(memory, list + 4); ++i) {
    const std::uint32_t pair = pairs + i * kPairBytes;
    const std::string usual = engine_name(memory, load32(memory, pair)).value_or("");
    const std::string now = engine_name(memory, load32(memory, pair + kNowAt)).value_or("");
    // Another action on our key keeps it, and FIRE is then the player's to place.
    changed.has_fire = changed.has_fire || usual == kMouse || now == kKey;
    changed.text.append(usual).append(",").append(now).append(",");
  }
  return changed;
}

} // namespace

PlayerTickAction fire_key(std::function<bool()> typing) {
  return [typing = std::move(typing)](const PlayerTick &tick) {
    if (!typing()) {
      return;
    }
    AddressSpace &memory = tick.process.memory();
    const std::uint32_t input_at = place_of(memory, tick.player, "PlayerInput");
    const std::uint32_t input = input_at == 0 ? 0 : load32(memory, input_at);
    const std::uint32_t list = place_of(memory, input, "KeyRebindings");
    if (list == 0) {
      return;
    }
    const Changed changed = changed_keys(memory, list);
    if (changed.has_fire) {
      return;
    }
    const std::string keys = changed.text + std::string(kMouse) + "," + std::string(kKey);
    ParameterBlock block(tick.process);
    std::vector<std::uint32_t> text;
    block.add(text, keys);
    run_script(tick.process, tick.thread_id, tick.player, "ApplyKeyRebinding", block.put(text));
    run_script(tick.process, tick.thread_id, tick.player, "SetupInputDevices", 0);
    lucent::info("keys", "FIRE is on {}", kKey);
  };
}

} // namespace bl2::title
