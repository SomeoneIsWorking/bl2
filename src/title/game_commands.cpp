#include "title/game_commands.hpp"

#include "title/engine_objects.hpp"
#include "title/object_flags.hpp"
#include "title/play_state.hpp"
#include "title/script_call.hpp"
#include "title/split_screen.hpp"

#include "win32guest/process/process.hpp"

#include <lucent/log.h>
#include <lucent/text.h>

#include <algorithm>
#include <chrono>
#include <exception>
#include <format>
#include <ranges>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace bl2::title {
namespace {

using win32guest::memory::AddressSpace;

// A level load can hold the game's thread off.
constexpr std::chrono::seconds kGameWait{120};
// Room for every parameter a function leaves unsaid and for its result; what is unsaid is 0.
constexpr std::size_t kParameterWords = 64;
constexpr std::uint32_t kPlayers = 2;

std::string class_of(const AddressSpace &memory, std::uint32_t object) {
  const std::uint32_t type = memory.read32(object + exe::UObject_class).value_or(0);
  return engine_name(memory, memory.read32(type + exe::UObject_name).value_or(0)).value_or("");
}

std::uint32_t object_called(const AddressSpace &memory, std::string_view on) {
  for (std::uint32_t player = 0; player < kPlayers; ++player) {
    if (on == std::format("player{}", player + 1)) {
      if (const std::uint32_t controller = player_controller(memory, player); controller != 0) {
        return controller;
      }
      throw std::runtime_error(std::format("there is no {}", on));
    }
  }
  const std::vector<std::uint32_t> menus = open_menus(memory);
  const auto found = std::ranges::find_if(menus, [&](std::uint32_t menu) {
    return class_of(memory, menu) == on;
  });
  if (found == menus.end()) {
    throw std::runtime_error(std::format("no open menu is a {}", on));
  }
  return *found;
}

std::string_view name_of(Shown shown) {
  switch (shown) {
  case Shown::kMenu:
    return "menu";
  case Shown::kPlay:
    return "play";
  case Shown::kNothing:
    break;
  }
  return "nothing";
}

} // namespace

GameCommands::Answer GameCommands::ask(Work work) {
  auto task = std::make_shared<std::packaged_task<std::string(const Frame &)>>(std::move(work));
  std::future<std::string> told = task->get_future();
  {
    const std::scoped_lock lock(mutex_);
    asked_.push_back(task);
  }
  if (told.wait_for(kGameWait) != std::future_status::ready) {
    const std::scoped_lock lock(mutex_);
    std::erase(asked_, task);
    return {.done = false, .text = "the game started no frame"};
  }
  try {
    return {.done = true, .text = told.get()};
  } catch (const std::exception &failure) {
    return {.done = false, .text = failure.what()};
  }
}

void GameCommands::before_frame(const Frame &frame) {
  const auto now = std::chrono::steady_clock::now();
  if (const auto last = std::exchange(last_frame_, now)) {
    longest_frame_ = std::max<std::chrono::duration<double, std::milli>>(longest_frame_, now - *last);
  }
  std::vector<std::shared_ptr<std::packaged_task<std::string(const Frame &)>>> asked;
  {
    const std::scoped_lock lock(mutex_);
    asked.swap(asked_);
  }
  for (const auto &task : asked) {
    (*task)(frame);
  }
}

GameCommands::Answer GameCommands::state() {
  return ask([this](const Frame &frame) {
    return describe(frame);
  });
}

GameCommands::Answer GameCommands::call(ScriptCall asked) {
  return ask([this, asked = std::move(asked)](const Frame &frame) {
    lucent::info("control", "{}.{} with {} numbers", asked.on, asked.function, asked.numbers.size());
    // "player1.WorldInfo.GRI" is what the player's fields lead to.
    const std::string_view on = asked.on;
    const std::uint32_t owner = object_called(frame.process.memory(), on.substr(0, on.find('.')));
    std::uint32_t object = owner;
    for (const auto field : std::views::split(on, '.') | std::views::drop(1)) {
      object = value_of(frame.process.memory(), object, std::string_view(field.begin(), field.end()));
      if (object == 0) {
        throw std::runtime_error(std::format("{} leads nowhere", on));
      }
    }
    std::vector<std::uint32_t> words = asked.numbers;
    words.resize(kParameterWords);
    ParameterBlock block(frame.process);
    worlds_->as_owner(frame.process.memory(), owner, [&] {
      run_script(frame.process, frame.thread_id, object, asked.function, block.put(words));
    });
    return describe(frame);
  });
}

GameCommands::Answer GameCommands::console(std::uint32_t player, std::string line) {
  return ask([this, player, line = std::move(line)](const Frame &frame) {
    lucent::info("control", "console: {}", line);
    const std::uint32_t object = object_called(frame.process.memory(), player == 2 ? "player2" : "player1");
    worlds_->as_owner(frame.process.memory(), object, [&] {
      run_console(frame.process, frame.thread_id, object, line);
    });
    return describe(frame);
  });
}

GameCommands::Answer GameCommands::give_device(std::size_t device, std::uint32_t player) {
  return ask([this, device, player](const Frame &frame) {
    if (devices_ == nullptr || device >= devices_->rows().size()) {
      throw std::runtime_error("there is no such device");
    }
    using User = DeviceRows::User;
    lucent::info("control", "device {} for player {}", device, player);
    devices_->choose(device, player == 0 ? User::Nobody : player == 1 ? User::First : User::Second, {});
    return describe(frame);
  });
}

GameCommands::Answer GameCommands::travel(std::uint32_t player, std::string station) {
  return ask([this, player, station = std::move(station)](const Frame &frame) {
    lucent::info("control", "player {} travels to {}", player, station);
    worlds_->send(frame, player - 1, station);
    return describe(frame);
  });
}

std::string GameCommands::describe(const Frame &frame) {
  const AddressSpace &memory = frame.process.memory();
  std::string menus;
  for (const std::uint32_t menu : open_menus(memory)) {
    const std::uint32_t owner = menu_owner(memory, menu);
    std::uint32_t player = 0;
    for (std::uint32_t i = 0; i < kPlayers && player == 0; ++i) {
      player = owner != 0 && owner == player_controller(memory, i) ? i + 1 : 0;
    }
    menus += std::format("{}{{\"class\":{},\"player\":{}}}",
                         menus.empty() ? "" : ",",
                         lucent::text::json_quote(class_of(memory, menu)),
                         player);
  }
  std::string devices;
  if (devices_ != nullptr) {
    for (const DeviceRows::Row &row : devices_->rows()) {
      const int player = row.user == DeviceRows::User::First ? 1 : row.user == DeviceRows::User::Second ? 2 : 0;
      devices += std::format(
          "{}{{\"name\":{},\"player\":{}}}", devices.empty() ? "" : ",", lucent::text::json_quote(row.caption), player);
    }
  }
  bool loading = false;
  if (const std::uint32_t player = player_controller(memory, 0); player != 0) {
    ParameterBlock block(frame.process);
    const std::uint32_t result = block.put(std::vector<std::uint32_t>(kParameterWords));
    run_script(frame.process, frame.thread_id, player, "IsLoadingMoviePlaying", result);
    loading = memory.read32(result).value_or(0) != 0;
  }
  const double longest = std::exchange(longest_frame_, {}).count();
  std::string worlds;
  if (const auto loaded = loaded_objects(memory)) {
    for (const std::string &world : loaded->worlds) {
      worlds += std::format("{}{}", worlds.empty() ? "" : ",", lucent::text::json_quote(world));
    }
  }
  return std::format("{{\"loading\":{},\"longest_frame_ms\":{:.1f},\"shown\":\"{}\",\"worlds\":[{}],\"players\":{},"
                     "\"menus\":[{}],\"devices\":[{}]}}",
                     loading,
                     longest,
                     name_of(shown(memory)),
                     worlds,
                     players_here(memory),
                     menus,
                     devices);
}

} // namespace bl2::title
