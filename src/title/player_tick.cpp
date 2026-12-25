#include "title/player_tick.hpp"

#include "title/engine_objects.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include "cpu.h"

#include <memory>
#include <unordered_set>
#include <utility>

namespace bl2::title {
namespace {

// The engine runs PlayerController.PlayerTick for each player.
class TickEvents {
public:
  bool is_tick(const win32guest::memory::AddressSpace &memory, std::uint32_t function) {
    const std::uint32_t name = win32guest::services::load32(memory, function + exe::UObject_name);
    if (tick_ == 0 && !known_others_.contains(name)) {
      if (object_named(memory, function, "PlayerTick")) {
        tick_ = name;
      } else {
        known_others_.insert(name);
      }
    }
    return tick_ != 0 && name == tick_;
  }

private:
  std::uint32_t tick_ = 0; // g_Names index of PlayerTick
  std::unordered_set<std::uint32_t> known_others_;
};

} // namespace

ScriptEventListener before_player_tick(std::vector<PlayerTickAction> actions) {
  return [actions = std::move(actions), events = std::make_shared<TickEvents>()](
             win32guest::abi::GuestCall &call, win32guest::process::Process &process) {
    if (!events->is_tick(process.memory(), call.arg(0))) {
      return;
    }
    const std::uint32_t player = call.cpu().reg[kX86pEcx];
    if (player != first_player_controller(process.memory())) {
      return;
    }
    for (const PlayerTickAction &action : actions) {
      action({.process = process, .thread_id = call.thread_id(), .player = player});
    }
  };
}

} // namespace bl2::title
