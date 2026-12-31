#include "title/leaving_save.hpp"

#include "title/engine_objects.hpp"
#include "title/object_flags.hpp"
#include "title/script_call.hpp"

#include "win32guest/process/process.hpp"

#include <SDL3/SDL_events.h>
#include <lucent/log.h>

#include <chrono>
#include <cstdint>

namespace bl2::title {
namespace {

using win32guest::process::Process;

// Whether there is a player with a character to save.
bool can_save(const win32guest::memory::AddressSpace &memory, std::uint32_t player) {
  return player != 0 && memory.read32(player + exe::PlayerController_pawn).value_or(0) != 0 &&
         find_field(memory, player, "bSaveGameLoaded") != 0 && // the main menu's player has none
         has_flag(memory, player, flag_of(memory, player, "bSaveGameLoaded"));
}

// The host's events come on the thread the game ticks on, while it takes its messages: no script runs then.
class LeavingEvents final : public win32guest::process::HostEventFilter {
public:
  explicit LeavingEvents(std::shared_ptr<const std::uint32_t> thread) : thread_(std::move(thread)) {}

  bool take(Process &process, const SDL_Event &event) override {
    if ((event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED || event.type == SDL_EVENT_WILL_ENTER_BACKGROUND) &&
        *thread_ != 0) {
      save_character(process, *thread_, first_player_controller(process.memory()));
    }
    return false;
  }

private:
  std::shared_ptr<const std::uint32_t> thread_;
};

} // namespace

bool save_character(Process &process, std::uint32_t thread_id, std::uint32_t player) {
  if (!can_save(process.memory(), player)) {
    return false;
  }
  const auto start = std::chrono::steady_clock::now();
  run_script(process, thread_id, player, "SaveGame", 0); // no file name: the character's own
  lucent::info("save",
               "the character is saved before it leaves, in {} ms",
               std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
  return true;
}

LeavingSave leaving_save() {
  auto thread = std::make_shared<std::uint32_t>(0);
  return {.events = std::make_unique<LeavingEvents>(thread), .tick = [thread](const PlayerTick &tick) {
            *thread = tick.thread_id;
          }};
}

} // namespace bl2::title
