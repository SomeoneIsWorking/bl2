#pragma once

#include "title/device_rows.hpp"
#include "title/every_frame.hpp"
#include "title/worlds.hpp"

#include <chrono>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace bl2::title {

// What a tool has the game do, in place of the presses that would lead there: each command calls what the button would
// call, on the game's own thread before the next frame, and `state` says when it came true.
class GameCommands {
public:
  struct Answer {
    bool done = false;
    std::string text; // the state, or why it could not be done
  };
  // A script function of the open movie of a class, or of a player's controller ("player1", "player2").
  struct ScriptCall {
    std::string on;
    std::string function;
    std::vector<std::uint32_t> numbers; // its parameters: numbers, and true or false as 1 or 0
  };

  // `devices`, if any, are those of the controller page.
  GameCommands(std::shared_ptr<DeviceRows> devices, Worlds &worlds) : devices_(std::move(devices)), worlds_(&worlds) {}

  // Any thread may ask for these; they wait for the game.
  // {"loading" (its screen is up), "longest_frame_ms" (between two frames of the game's thread, since last asked),
  // "shown", "worlds" (the loaded maps), "players", "menus": [{"class", "player"}], "devices": [{"name", "player"}]}
  Answer state();
  Answer call(ScriptCall asked);
  // A line of the game's console, "open Ice_P".
  Answer console(std::uint32_t player, std::string line);
  // Gives the `device`th of the state's devices to player 1 or 2, or to nobody, 0.
  Answer give_device(std::size_t device, std::uint32_t player);
  // Player 1 or 2 goes to a travel station alone; from then on players may be in different regions.
  Answer travel(std::uint32_t player, std::string station);

  void before_frame(const Frame &frame);

private:
  using Work = std::function<std::string(const Frame &)>;
  Answer ask(Work work);
  [[nodiscard]] std::string describe(const Frame &frame);

  std::shared_ptr<DeviceRows> devices_;
  Worlds *worlds_;
  std::optional<std::chrono::steady_clock::time_point> last_frame_; // the game's thread alone
  std::chrono::duration<double, std::milli> longest_frame_{};
  std::mutex mutex_;
  std::vector<std::shared_ptr<std::packaged_task<std::string(const Frame &)>>> asked_;
};

} // namespace bl2::title
