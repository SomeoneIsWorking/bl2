#include "title/worlds.hpp"

#include "title/engine_arrays.hpp"
#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"
#include "title/leaving_save.hpp"
#include "title/object_flags.hpp"
#include "title/script_call.hpp"
#include "title/shared_halves.hpp"
#include "title/stations.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/threads.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include "cpu.h"

#include <lucent/log.h>

#include <algorithm>
#include <format>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace bl2::title {
namespace {

using win32guest::memory::AddressSpace;
using win32guest::process::GuestOverride;
using win32guest::services::load32;
using win32guest::services::store32;

// The map every journey starts from; the region is streamed into it.
constexpr std::string_view kLoaderMap = "Loader";
constexpr std::uint32_t kNoWorldYet = 1;
// What the methods of the game's window that take input are given: which controller it is from, and how many arguments.
constexpr unsigned kInputController = 1;
constexpr std::size_t kInputArguments = 7;
constexpr std::uint32_t kLeaveLoadersAlone = 1;
constexpr std::uint32_t kMarkNothingChanged = 4;
// What the engine tells whoever listens: a level is gone from its world.
constexpr std::uint32_t kLevelRemoved = 0x36;
// Objects with this flag, in the upper half of 64, outlive the clean-up.
constexpr std::uint32_t kKeptObjects = 0x4000000;
// And this one there has every reference to the object cleared.
constexpr std::uint32_t kBeingDestroyed = 0x20000000;

std::uint32_t player_list(const AddressSpace &memory) {
  return load32(memory, exe::g_Engine) + exe::Engine_gamePlayers;
}

std::vector<std::uint32_t> read_players(const AddressSpace &memory) {
  const std::uint32_t list = player_list(memory);
  std::vector<std::uint32_t> players(load32(memory, list + 4));
  for (std::size_t i = 0; i < players.size(); ++i) {
    players[i] = load32(memory, load32(memory, list) + static_cast<std::uint32_t>(i * 4));
  }
  return players;
}

// Never more players than the list held once, so there is room.
void write_players(AddressSpace &memory, std::span<const std::uint32_t> players) {
  const std::uint32_t list = player_list(memory);
  for (std::size_t i = 0; i < players.size(); ++i) {
    store32(memory, load32(memory, list) + static_cast<std::uint32_t>(i * 4), players[i]);
  }
  store32(memory, list + 4, static_cast<std::uint32_t>(players.size()));
}

std::uint32_t world_info(win32guest::process::Process &process, std::uint32_t thread_id, std::uint32_t world) {
  return process.threads().running(thread_id).call_member(
      exe::World_GetWorldInfo, world, std::array<std::uint32_t, 1>{0});
}

// The map streamed into a world, in small letters.
std::string region_in(const Frame &frame, std::uint32_t world) {
  const AddressSpace &memory = frame.process.memory();
  ParameterBlock block(frame.process);
  const std::uint32_t name = block.put(std::array<std::uint32_t, 2>{});
  run_script(frame.process,
             frame.thread_id,
             world_info(frame.process, frame.thread_id, world),
             "GetStreamingPersistentMapName",
             name);
  return region_name(memory, load32(memory, name));
}

std::vector<std::uint32_t> read_array(const AddressSpace &memory, std::uint32_t array) {
  std::vector<std::uint32_t> items(load32(memory, array + 4));
  for (std::size_t i = 0; i < items.size(); ++i) {
    items[i] = load32(memory, load32(memory, array) + static_cast<std::uint32_t>(i * 4));
  }
  std::erase(items, 0U);
  return items;
}

void mark_destroyed(AddressSpace &memory, std::uint32_t object) {
  const std::uint32_t flags = object + exe::UObject_flagsHigh;
  store32(memory, flags, load32(memory, flags) | kBeingDestroyed);
}

// Whether a world is asked for another map.
bool goes_elsewhere(const Frame &frame, std::uint32_t world) {
  const AddressSpace &memory = frame.process.memory();
  return load32(memory, place_of(memory, world_info(frame.process, frame.thread_id, world), "NextURL") + 4) > 1;
}

} // namespace

template <typename Work>
void Worlds::with_only(AddressSpace &memory, const std::vector<std::uint32_t> &players, Work work) {
  std::vector<std::uint32_t> listed = read_players(memory);
  std::vector<std::uint32_t> before = std::exchange(players_, everyone(memory));
  write_players(memory, players);
  work();
  // Whoever left the game meanwhile stays gone.
  const std::vector<std::uint32_t> still = read_players(memory);
  const auto left = [&](std::uint32_t player) {
    return std::ranges::find(players, player) != players.end() && std::ranges::find(still, player) == still.end();
  };
  std::erase_if(listed, left);
  std::erase_if(before, left);
  write_players(memory, listed);
  players_ = std::move(before);
}

template <typename Work> void Worlds::with_everyone(AddressSpace &memory, Work work) {
  std::vector<std::uint32_t> listed = read_players(memory);
  std::vector<std::uint32_t> before = std::exchange(players_, {});
  write_players(memory, before.empty() ? listed : before);
  work();
  const std::vector<std::uint32_t> still = read_players(memory);
  const auto left = [&](std::uint32_t player) {
    return std::ranges::find(still, player) == still.end();
  };
  std::erase_if(listed, left);
  std::erase_if(before, left);
  write_players(memory, listed);
  players_ = std::move(before);
}

std::vector<GuestOverride> Worlds::overrides() {
  const auto entry = [](std::uint32_t address, const char *name, auto handler, std::uint8_t arguments) {
    return GuestOverride{.module = "Borderlands2.exe",
                         .address = address,
                         .name = name,
                         .handler = std::move(handler),
                         .stdcall_arguments = arguments};
  };
  std::vector<GuestOverride> all = sound_.overrides();
  std::ranges::move(missions_.overrides(), std::back_inserter(all));
  all.push_back(entry(
      exe::GameEngine_LoadMap,
      "GameEngine_LoadMap",
      [this](GuestCall &call, Process &process) {
        load_map(call, process);
      },
      3));
  all.push_back(entry(
      exe::World_Tick,
      "World_Tick",
      [this](GuestCall &call, Process &process) {
        if (nested_ || worlds_.empty()) {
          continue_past_frame_setup(call, process, exe::World_Tick);
          return;
        }
        run_in_each(call, process, exe::World_Tick, {call.arg(0), call.arg(1)});
      },
      2));
  all.push_back(entry(
      exe::GameViewportClient_Draw,
      "GameViewportClient_Draw",
      [this](GuestCall &call, Process &process) {
        if (nested_ || worlds_.empty()) {
          continue_past_frame_setup(call, process, exe::GameViewportClient_Draw);
          return;
        }
        draw_each(call, process);
      },
      2));
  // A world that is still there after the last one was taken down is a leak to the engine, which stops the game over
  // it.
  all.push_back(entry(
      exe::GameEngine_LoadMap_worldsLeft,
      "GameEngine_LoadMap_worldsLeft",
      [this](GuestCall &call, Process &process) {
        X86pCpu &cpu = call.cpu();
        if (!worlds_.empty()) {
          store32(process.memory(), cpu.reg[kX86pEbp] - 0x104, 0xffffffff); // the iterator's place: past the end
        }
        cpu.eip = exe::GameEngine_LoadMap_worldsLeft + 2; // the instruction this stands in place of does nothing
        call.transfer();
      },
      0));
  all.push_back(entry(
      exe::GameEngine_LoadMap_cleanedUp,
      "GameEngine_LoadMap_cleanedUp",
      [this](GuestCall &call, Process &process) {
        // The call this stands in place of.
        static_cast<void>(process.threads()
                              .running(call.thread_id())
                              .call_member(exe::World_TellMapCloses, 0, std::array<std::uint32_t, 0>{}));
        if (worlds_.empty()) {
          call.cpu().eip = exe::GameEngine_LoadMap_cleanedUp + 5;
        } else {
          forget_levels(process, call.thread_id()); // the engine would have every world's forgotten
          call.cpu().eip = exe::GameEngine_LoadMap_levelsForgotten;
        }
        call.transfer();
      },
      0));
  all.push_back(entry(
      exe::WillowGameInfo_TravelToStation,
      "WillowGameInfo_TravelToStation",
      [this](GuestCall &call, Process &process) {
        if (journey_asked(call, process)) {
          call.ret(0);
          return;
        }
        continue_past_frame_setup(call, process, exe::WillowGameInfo_TravelToStation);
      },
      2));
  // The engine pauses the region a journey starts from until it has another; whoever stays there plays on.
  all.push_back(entry(
      exe::WillowGameEngine_eventPauseForLevelLoad,
      "WillowGameEngine_eventPauseForLevelLoad",
      [this](GuestCall &call, Process &process) {
        const AddressSpace &memory = process.memory();
        const std::vector<std::uint32_t> players = everyone(memory);
        const std::uint32_t world = load32(memory, exe::g_World);
        // It asks twice: before the journey, and when the map is about to be put into the world.
        const bool travellers = journey_ ? players_of(players, world) == std::vector{journey_->player}
                                         : arriving_ == 0 || arriving_ == world;
        if (!travellers) {
          call.ret(0);
          return;
        }
        continue_past_frame_setup(call, process, exe::WillowGameEngine_eventPauseForLevelLoad);
      },
      2));
  // The HUDs and menus of both players are drawn in one go, over the last region's part.
  all.push_back(entry(
      exe::GFxEngine_DrawMovies,
      "GFxEngine_DrawMovies",
      [this](GuestCall &call, Process &process) {
        if (more_to_draw_) {
          call.ret(0);
          return;
        }
        continue_past_frame_setup(call, process, exe::GFxEngine_DrawMovies);
      },
      3));
  // All HUDs and menus are kept up to date in one go. Each asks the current world who and what is around, so it gets
  // its player's.
  all.push_back(entry(
      exe::GFxEngine_Tick,
      "GFxEngine_Tick",
      [this](GuestCall &call, Process &process) {
        if (nested_ || worlds_.empty() || std::exchange(movies_, true)) {
          continue_past_frame_setup(call, process, exe::GFxEngine_Tick);
          return;
        }
        const std::size_t before = current_;
        static_cast<void>(
            process.threads()
                .running(call.thread_id())
                .call_member(exe::GFxEngine_Tick, call.cpu().reg[kX86pEcx], std::array<std::uint32_t, 1>{call.arg(0)}));
        movies_ = false;
        sound_.in(0);
        make_current(process.memory(), before);
        call.ret(0);
      },
      1));
  all.push_back(entry(
      exe::GFxMoviePlayer_Tick,
      "GFxMoviePlayer_Tick",
      [this](GuestCall &call, Process &process) {
        if (movies_) {
          enter_movies_world(process.memory(), call.cpu().reg[kX86pEcx]);
        }
        continue_past_frame_setup(call, process, exe::GFxMoviePlayer_Tick);
      },
      1));
  // A key press opens and closes them outside of that.
  for (const auto &[function, name] :
       {std::pair{exe::GFxMoviePlayer_execStart, "GFxMoviePlayer_execStart"},
        std::pair{exe::GFxMoviePlayer_execAdvance, "GFxMoviePlayer_execAdvance"},
        std::pair{exe::WillowHUDGFxMovie_execDoInitialSetupStuff, "WillowHUDGFxMovie_execDoInitialSetupStuff"}}) {
    all.push_back(entry(
        function,
        name,
        [this, function](GuestCall &call, Process &process) {
          // One menu's own update may open the HUDs of all players, and so may a region's turn.
          if (worlds_.empty() || std::exchange(passes_, false)) {
            continue_past_frame_setup(call, process, function);
            return;
          }
          const std::size_t before = current_;
          const std::uint32_t movie = call.cpu().reg[kX86pEcx];
          enter_movies_world(process.memory(), movie);
          with_everyone(process.memory(), [&] {
            passes_ = true;
            static_cast<void>(
                process.threads()
                    .running(call.thread_id())
                    .call_member(function, movie, std::array<std::uint32_t, 2>{call.arg(0), call.arg(1)}));
          });
          sound_.in(movies_ || nested_ ? worlds_[before].world : 0);
          make_current(process.memory(), before);
          call.ret(0);
        },
        2));
  }
  // A HUD or menu knows its player by the place in the list of all players, in a region's turn too.
  all.push_back(entry(
      exe::GFxMoviePlayer_SetLocalPlayer,
      "GFxMoviePlayer_SetLocalPlayer",
      [this](GuestCall &call, Process &process) {
        const std::vector<std::uint32_t> players = everyone(process.memory());
        const auto found = std::ranges::find(players, call.arg(0));
        store32(process.memory(),
                call.cpu().reg[kX86pEcx] + exe::GFxMoviePlayer_owner,
                found == players.end() ? 0 : static_cast<std::uint32_t>(found - players.begin()));
        call.ret(0);
      },
      1));
  all.push_back(entry(
      exe::GFxMoviePlayer_GetLocalPlayer,
      "GFxMoviePlayer_GetLocalPlayer",
      [this](GuestCall &call, Process &process) {
        call.ret(player_of_movie(process.memory(), call.cpu().reg[kX86pEcx]));
      },
      0));
  // Which half a HUD is in goes by all players, not by those of its region.
  all.push_back(entry(
      exe::WillowHUDGFxMovie_UpdateCachedViewportInfo,
      "WillowHUDGFxMovie_UpdateCachedViewportInfo",
      [this](GuestCall &call, Process &process) {
        if (players_.empty()) {
          continue_past_frame_setup(call, process, exe::WillowHUDGFxMovie_UpdateCachedViewportInfo);
          return;
        }
        std::uint32_t changed = 0;
        with_everyone(process.memory(), [&] {
          changed = process.threads()
                        .running(call.thread_id())
                        .call_member(exe::WillowHUDGFxMovie_UpdateCachedViewportInfo,
                                     call.cpu().reg[kX86pEcx],
                                     std::array<std::uint32_t, 0>{});
        });
        call.ret(changed);
      },
      0));
  // Each region's picture would black out the others'.
  all.push_back(entry(
      exe::GameViewportClient_Draw_beforeBars,
      "GameViewportClient_Draw_beforeBars",
      [this](GuestCall &call, Process &process) {
        X86pCpu &cpu = call.cpu();
        const std::uint32_t frame = cpu.reg[kX86pEbp];
        if (keeps_picture_) {
          cpu.reg[kX86pEdi] = load32(process.memory(), frame - 0x13c); // the canvas
          cpu.eip = exe::GameViewportClient_Draw_afterBars;
        } else {
          cpu.reg[kX86pEcx] = 0; // the instruction this stands in place of
          cpu.eip = exe::GameViewportClient_Draw_beforeBars + 2;
        }
        call.transfer();
      },
      0));
  all.push_back(entry(
      exe::GameViewportClient_Draw_afterBars,
      "GameViewportClient_Draw_afterBars",
      [this](GuestCall &call, Process &process) {
        X86pCpu &cpu = call.cpu();
        if (!more_to_draw_) {
          draw_loading({.process = process, .thread_id = call.thread_id()},
                       load32(process.memory(), cpu.reg[kX86pEbp] - 0x148));
        }
        cpu.reg[kX86pEsp] -= 4; // the instruction this stands in for, which hands over a zero
        store32(process.memory(), cpu.reg[kX86pEsp], 0);
        cpu.eip = exe::GameViewportClient_Draw_afterBars + 2;
        call.transfer();
      },
      0));
  // The engine has just looked up the script that lays out the players' parts of the picture.
  all.push_back(entry(
      exe::GameEngine_Tick_layoutFound,
      "GameEngine_Tick_layoutFound",
      [this](GuestCall &call, Process &process) {
        X86pCpu &cpu = call.cpu();
        if (!worlds_.empty() && keep_halves(process.memory(), read_players(process.memory()))) {
          cpu.reg[kX86pEsp] += 8; // what the script would have been given
          cpu.eip = exe::GameEngine_Tick_layoutDone;
        } else {
          cpu.reg[kX86pEdx] = load32(process.memory(), cpu.reg[kX86pEbp] - 0x14); // the instruction this stands in for
          cpu.eip = exe::GameEngine_Tick_layoutFound + 3;
        }
        call.transfer();
      },
      0));
  // What begins its life with a level enters itself with every player it finds, and the display of one would name what
  // lies in another's region.
  all.push_back(entry(
      exe::World_UpdateLevelStreaming,
      "World_UpdateLevelStreaming",
      [this](GuestCall &call, Process &process) {
        const std::uint32_t world = call.cpu().reg[kX86pEcx];
        const std::size_t index = index_of(world);
        const auto plays = [&](std::uint32_t player) {
          return load32(process.memory(), player + exe::LocalPlayer_actor) != 0;
        };
        // The engine hides the levels of a region nobody is in, and freeing it would show them again, half of it
        // entered twice.
        if (index != worlds_.size() && world != arriving_ && !goes_ &&
            std::ranges::none_of(players_of(read_players(process.memory()), world), plays)) {
          call.ret(0);
          return;
        }
        if (nested_ || index == worlds_.size() || goes_) {
          continue_past_frame_setup(call, process, exe::World_UpdateLevelStreaming);
          return;
        }
        nested_ = true;
        in_world(process.memory(), index, [&] {
          static_cast<void>(
              process.threads()
                  .running(call.thread_id())
                  .call_member(exe::World_UpdateLevelStreaming, world, std::array<std::uint32_t, 1>{call.arg(0)}));
        });
        nested_ = false;
        call.ret(0);
      },
      1));
  // A piece of a level's paths enters itself in the current world's list when it is loaded, and leaves the current
  // world's when it is freed, whichever that is by then.
  all.push_back(entry(
      exe::NavMeshWorld_Add,
      "NavMeshWorld_Add",
      [this](GuestCall &call, Process &process) {
        const std::size_t index = index_of(arriving_);
        if (index == worlds_.size() || index == current_) {
          continue_past_frame_setup(call, process, exe::NavMeshWorld_Add);
          return;
        }
        const std::size_t before = current_;
        make_current(process.memory(), index);
        static_cast<void>(process.threads()
                              .running(call.thread_id())
                              .call(exe::NavMeshWorld_Add, std::array<std::uint32_t, 1>{call.arg(0)}));
        make_current(process.memory(), before);
        call.ret(0);
      },
      0));
  all.push_back(entry(
      exe::NavMesh_BeginDestroy,
      "NavMesh_BeginDestroy",
      [this](GuestCall &call, Process &process) {
        const AddressSpace &memory = process.memory();
        for (const Held &held : worlds_) {
          if (held.world == 0 || held.world == load32(memory, exe::g_World)) {
            continue;
          }
          if (const std::uint32_t paths = load32(memory, held.world + exe::World_navMeshes); paths != 0) {
            ParameterBlock block(process);
            const std::uint32_t mesh = block.put(std::array<std::uint32_t, 1>{call.cpu().reg[kX86pEcx]});
            static_cast<void>(process.threads()
                                  .running(call.thread_id())
                                  .call_member(exe::NavMeshMap_Remove,
                                               paths + exe::NavMeshWorld_active,
                                               std::array<std::uint32_t, 1>{mesh}));
          }
        }
        continue_past_frame_setup(call, process, exe::NavMesh_BeginDestroy);
      },
      0));
  // A streamed level is told to the current world, whichever asked for it.
  all.push_back(entry(
      exe::World_StreamedLevelLoaded,
      "World_StreamedLevelLoaded",
      [this](GuestCall &call, Process &process) {
        if (nested_ || worlds_.empty()) {
          continue_past_frame_setup(call, process, exe::World_StreamedLevelLoaded);
          return;
        }
        run_in_each(call, process, exe::World_StreamedLevelLoaded, {call.arg(0), call.arg(1)});
      },
      0));
  return all;
}

std::uint32_t Worlds::world_of(const AddressSpace &memory, std::uint32_t player) const {
  if (worlds_.empty()) {
    return load32(memory, exe::g_World);
  }
  const auto found = world_of_.find(player);
  return found == world_of_.end() ? worlds_.front().world : found->second;
}

std::vector<std::uint32_t> Worlds::players_of(const std::vector<std::uint32_t> &all, std::uint32_t world) const {
  if (worlds_.empty()) {
    return all;
  }
  std::vector<std::uint32_t> here;
  std::ranges::copy_if(all, std::back_inserter(here), [&](std::uint32_t player) {
    const auto found = world_of_.find(player);
    return (found == world_of_.end() ? worlds_.front().world : found->second) == world;
  });
  return here;
}

std::uint32_t Worlds::place_among(const AddressSpace &memory, std::uint32_t player, const Held &region) const {
  std::uint32_t place = 0;
  for (const std::uint32_t other : everyone(memory)) {
    if (other == player) {
      break;
    }
    place += world_of(memory, other) == region.world ? 1 : 0;
  }
  return place;
}

std::size_t Worlds::index_of(std::uint32_t world) const {
  return static_cast<std::size_t>(std::ranges::find(worlds_, world, &Held::world) - worlds_.begin());
}

void Worlds::make_current(AddressSpace &memory, std::size_t index) {
  if (index == current_) {
    return;
  }
  const auto exchange = [&](std::uint32_t address, auto &leaves, const auto &comes) {
    for (std::size_t i = 0; i < leaves.size(); ++i) {
      const std::uint32_t word = address + static_cast<std::uint32_t>(i * 4);
      leaves[i] = load32(memory, word);
      store32(memory, word, comes[i]);
    }
  };
  exchange(exe::g_NextMaps, worlds_[current_].next_maps, worlds_[index].next_maps);
  exchange(exe::g_FirstMap, worlds_[current_].first_map, worlds_[index].first_map);
  store32(memory, exe::g_World, worlds_[index].world);
  current_ = index;
}

void Worlds::enter_movies_world(AddressSpace &memory, std::uint32_t movie) {
  const std::uint32_t player = player_of_movie(memory, movie);
  const std::uint32_t world = world_of(memory, player == 0 ? everyone(memory).front() : player);
  make_current(memory, index_of(world));
  sound_.in(world);
}

std::vector<std::uint32_t> Worlds::everyone(const AddressSpace &memory) const {
  return players_.empty() ? read_players(memory) : players_;
}

std::uint32_t Worlds::player_of_movie(const AddressSpace &memory, std::uint32_t movie) const {
  const std::vector<std::uint32_t> players = everyone(memory);
  const std::uint32_t place = load32(memory, movie + exe::GFxMoviePlayer_owner);
  if (static_cast<std::int32_t>(place) < 0) {
    return players.empty() ? 0 : players.front();
  }
  return place < players.size() ? players[place] : 0;
}

// With nobody apart there is one world, and it is current.
template <typename Work> void Worlds::in_world(AddressSpace &memory, std::size_t index, Work work) {
  if (worlds_.empty()) {
    work();
    return;
  }
  const std::size_t before = current_;
  const std::uint32_t sounds = sound_.now_in();
  make_current(memory, index);
  sound_.in(worlds_[index].world);
  with_only(memory, players_of(everyone(memory), worlds_[index].world), work);
  sound_.in(sounds);
  make_current(memory, before);
}

void Worlds::as_owner(AddressSpace &memory, std::uint32_t object, const std::function<void()> &work) {
  if (worlds_.empty()) {
    work();
    return;
  }
  const std::vector<std::uint32_t> players = everyone(memory);
  const auto owner = std::ranges::find_if(players, [&](std::uint32_t player) {
    return player == object || load32(memory, player + exe::LocalPlayer_actor) == object;
  });
  const std::size_t before = current_;
  const std::uint32_t sounds = sound_.now_in();
  if (owner == players.end()) {
    enter_movies_world(memory, object);
  } else {
    make_current(memory, index_of(world_of(memory, *owner)));
    sound_.in(worlds_[current_].world);
  }
  work();
  make_current(memory, before);
  sound_.in(sounds);
}

std::vector<std::uint32_t> Worlds::beside(const AddressSpace &memory, std::uint32_t player) const {
  const std::vector<std::uint32_t> players = everyone(memory);
  std::vector<std::uint32_t> controllers;
  if (player >= players.size()) {
    return controllers;
  }
  controllers.push_back(load32(memory, players[player] + exe::LocalPlayer_actor));
  for (const std::uint32_t other : players_of(players, world_of(memory, players[player]))) {
    if (other != players[player]) {
      controllers.push_back(load32(memory, other + exe::LocalPlayer_actor));
    }
  }
  std::erase(controllers, 0U);
  return controllers;
}

bool Worlds::has_turn(const AddressSpace &memory, std::uint32_t player) const {
  const std::vector<std::uint32_t> players = everyone(memory);
  return worlds_.empty() ||
         (player < players.size() && world_of(memory, players[player]) == load32(memory, exe::g_World));
}

bool Worlds::take_input(GuestCall &call, Process &process, std::uint32_t function) {
  if (nested_ || worlds_.empty() || std::exchange(passes_, false)) {
    return false;
  }
  AddressSpace &memory = process.memory();
  const std::vector<std::uint32_t> players = everyone(memory);
  const auto owner = std::ranges::find_if(players, [&](std::uint32_t player) {
    return value_of(memory, player, "ControllerId") == call.arg(kInputController);
  });
  if (owner == players.end()) {
    return false;
  }
  const std::uint32_t self = call.cpu().reg[kX86pEcx];
  std::array<std::uint32_t, kInputArguments> arguments{};
  for (unsigned i = 0; i < arguments.size(); ++i) {
    arguments[i] = call.arg(i);
  }
  std::uint32_t taken = 0;
  as_owner(memory, *owner, [&] {
    passes_ = true;
    taken = process.threads().running(call.thread_id()).call_member(function, self, arguments);
  });
  call.ret(taken);
  return true;
}

void Worlds::run_in_each(GuestCall &call,
                         Process &process,
                         std::uint32_t function,
                         std::vector<std::uint32_t> arguments) {
  AddressSpace &memory = process.memory();
  const std::uint32_t self = call.cpu().reg[kX86pEcx];
  const std::size_t before = current_;
  const std::vector<std::uint32_t> players = everyone(memory);
  nested_ = true;
  for (std::size_t i = 0; i < worlds_.size(); ++i) {
    const std::vector<std::uint32_t> here = players_of(players, worlds_[i].world);
    if (here.empty()) { // they have just left the game: it goes before the next frame
      continue;
    }
    make_current(memory, i);
    sound_.in(worlds_[i].world);
    with_only(memory, here, [&] {
      static_cast<void>(process.threads()
                            .running(call.thread_id())
                            .call_member(function, function == exe::World_Tick ? worlds_[i].world : self, arguments));
    });
  }
  nested_ = false;
  sound_.in(0);
  make_current(memory, before);
  call.ret(0);
}

void Worlds::draw_each(GuestCall &call, Process &process) {
  AddressSpace &memory = process.memory();
  const std::uint32_t client = call.cpu().reg[kX86pEcx];
  const std::array<std::uint32_t, 2> arguments{call.arg(0), call.arg(1)};
  const std::size_t before = current_;
  const std::vector<std::uint32_t> players = read_players(memory);
  std::vector<std::uint32_t> controllers;
  controllers.reserve(players.size());
  for (const std::uint32_t player : players) {
    controllers.push_back(load32(memory, player + exe::LocalPlayer_actor));
  }
  nested_ = true;
  for (std::size_t i = 0; i < worlds_.size(); ++i) {
    make_current(memory, i);
    // Everyone counts, for the shape of the view and the place of the ears; only one with a controller is drawn.
    for (std::size_t p = 0; p < players.size(); ++p) {
      const bool here = world_of(memory, players[p]) == worlds_[i].world;
      store32(memory, players[p] + exe::LocalPlayer_actor, here ? controllers[p] : 0);
    }
    keeps_picture_ = i > 0;
    more_to_draw_ = i + 1 < worlds_.size();
    sound_.in(worlds_[i].world);
    static_cast<void>(
        process.threads().running(call.thread_id()).call_member(exe::GameViewportClient_Draw, client, arguments));
  }
  for (std::size_t p = 0; p < players.size(); ++p) {
    store32(memory, players[p] + exe::LocalPlayer_actor, controllers[p]);
  }
  nested_ = false;
  keeps_picture_ = false;
  more_to_draw_ = false;
  sound_.in(0);
  make_current(memory, before);
  call.ret(0);
}

void Worlds::draw_loading(const Frame &frame, std::uint32_t canvas) {
  for (const Traveller &traveller : travelling_) {
    draw_loading_half(frame, traveller, canvas);
  }
}

bool Worlds::arrives(const Frame &frame, std::uint32_t world) const {
  // The level of the map the world was given last, none until then.
  return value_of(frame.process.memory(),
                  world_info(frame.process, frame.thread_id, world),
                  "CommittedPersistentLevel") == 0;
}

void Worlds::set_countdown(const Frame &frame) {
  AddressSpace &memory = frame.process.memory();
  const std::uint32_t world = load32(memory, exe::g_World);
  if (world == 0) {
    return;
  }
  if (countdown_.world != world) {
    const std::uint32_t game = value_of(memory, world_info(frame.process, frame.thread_id, world), "Game");
    const std::uint32_t globals =
        game == 0 || find_field(memory, game, "MyGlobals") == 0 ? 0 : value_of(memory, game, "MyGlobals");
    if (globals == 0) {
      return;
    }
    const std::uint32_t place = place_of(memory, globals, "TravelDelay");
    if (countdown_.place != place) {
      countdown_ = {.place = place, .seconds = load32(memory, place)};
    }
    countdown_.world = world;
  }
  const std::uint32_t wanted = apart_() ? 0 : countdown_.seconds;
  if (load32(memory, countdown_.place) != wanted) {
    store32(memory, countdown_.place, wanted);
  }
}

void Worlds::before_frame(const Frame &frame) {
  const AddressSpace &memory = frame.process.memory();
  set_countdown(frame);
  std::erase_if(travelling_, [&](const Traveller &traveller) {
    const std::uint32_t controller = load32(memory, traveller.player + exe::LocalPlayer_actor);
    return std::ranges::count(read_players(memory), traveller.player) == 0 ||
           (controller != 0 && value_of(memory, controller, "Pawn") != 0 &&
            (arriving_ == 0 || arriving_ != world_of(memory, traveller.player)));
  });
  if (worlds_.empty()) {
    static_cast<void>(missions_.take()); // they count for everyone as it is
  }
  if (arriving_ != 0) {
    if (arrives(frame, arriving_)) {
      make_current(frame.process.memory(), index_of(arriving_)); // the engine puts the map into this one
      return;
    }
    lucent::info("worlds", "the region is there");
    arriving_ = 0;
    make_current(frame.process.memory(), 0);
  }
  if (journey_) {
    return;
  }
  for (std::size_t i = 0; i < worlds_.size(); ++i) {
    if (goes_elsewhere(frame, worlds_[i].world)) {
      keep_only(frame, i);
      return;
    }
  }
  for (std::size_t i = worlds_.size(); i-- > 0;) {
    if (players_of(read_players(memory), worlds_[i].world).empty()) { // they left the game
      take_down(frame, i);
    }
  }
  end_when_together(frame);
  share_pause(frame);
  share_missions(frame);
  tell_sound(frame);
  finish_arrivals(frame);
  if (!asked_.empty()) {
    const Journey journey = asked_.front();
    asked_.erase(asked_.begin());
    set_out(frame, journey);
  }
}

void Worlds::send(const Frame &frame, std::uint32_t player, std::string_view station) {
  const AddressSpace &memory = frame.process.memory();
  const std::vector<std::uint32_t> players = read_players(memory);
  const std::uint32_t controller =
      player < players.size() ? load32(memory, players[player] + exe::LocalPlayer_actor) : 0;
  if (controller == 0 || players.size() < 2) {
    throw std::runtime_error("there is no such player, or nobody to part from");
  }
  const std::uint32_t found = find_station(frame, controller, station);
  as_owner(frame.process.memory(), controller, [&] {
    ParameterBlock block(frame.process);
    run_script(frame.process,
               frame.thread_id,
               controller,
               "ServerTeleportPlayerToStation",
               block.put(std::array<std::uint32_t, 1>{found}));
  });
}

bool Worlds::journey_asked(GuestCall &call, Process &process) {
  const Frame frame{.process = process, .thread_id = call.thread_id()};
  const std::uint32_t game = call.cpu().reg[kX86pEcx];
  const std::uint32_t station = call.arg(0);
  const AddressSpace &memory = frame.process.memory();
  const std::vector<std::uint32_t> players = everyone(memory);
  if (station == 0 || players.size() < 2 || (!apart_() && worlds_.empty())) {
    return false;
  }
  const std::uint32_t controller = value_of(memory, game, "TravelInstigator");
  const auto traveller = std::ranges::find_if(players, [&](std::uint32_t player) {
    return controller != 0 && load32(memory, player + exe::LocalPlayer_actor) == controller;
  });
  if (traveller == players.end()) {
    return false;
  }
  const std::string region = region_of(frame, station);
  asked_.push_back({.player = *traveller, .station = station, .region = region});
  if (!apart_()) { // the setting was changed while they were apart: this journey brings them together
    for (const std::uint32_t player : players) {
      if (player != *traveller) {
        asked_.push_back({.player = player, .station = station, .region = region});
      }
    }
  }
  return true;
}

void Worlds::set_out(const Frame &frame, const Journey &journey) {
  AddressSpace &memory = frame.process.memory();
  const std::uint32_t world = world_of(memory, journey.player);
  const std::uint32_t controller = load32(memory, journey.player + exe::LocalPlayer_actor);
  if (controller == 0 || std::ranges::count(read_players(memory), journey.player) == 0) {
    return; // gone meanwhile
  }
  if (find_name(memory, journey.region) == 0) {
    lucent::error("worlds", "a player asks for a region the game does not have: {}", journey.region);
    return;
  }
  const std::string here = worlds_.empty() ? region_in(frame, world) : worlds_[index_of(world)].region;
  if (journey.region == here) {
    in_world(memory, index_of(world), [&] {
      teleport_to(frame, {.controller = controller, .station = journey.station});
    });
    return;
  }
  in_world(memory, index_of(world), [&] {
    static_cast<void>(save_character(frame.process, frame.thread_id, controller));
    start_at(frame, {.controller = controller, .station = journey.station});
  });
  const auto there = std::ranges::find(worlds_, journey.region, &Held::region);
  // SetRestartPlayerAfterLogin(which player of the region, whether): straight into play over there, not to the choice
  // of a character.
  const std::uint32_t place = there == worlds_.end() ? 0 : place_among(memory, journey.player, *there);
  ParameterBlock restart(frame.process);
  run_script(frame.process,
             frame.thread_id,
             value_of(memory, world_info(frame.process, frame.thread_id, world), "Game"),
             "SetRestartPlayerAfterLogin",
             restart.put(std::array<std::uint32_t, 2>{place, 1}));
  if (there != worlds_.end()) {
    join(frame, journey, static_cast<std::size_t>(there - worlds_.begin()));
    return;
  }
  if (worlds_.empty()) {
    worlds_ = {{.world = world, .region = here}};
    current_ = 0;
    for (const std::uint32_t player : read_players(memory)) {
      world_of_[player] = world;
    }
  }
  journey_ = journey;
  if (players_of(read_players(memory), world).size() == 1) { // nobody stays in it
    in_world(memory, index_of(world), [&] {
      take_out(frame, journey.player);
    });
    world_of_.erase(journey.player);
    take_down(frame, index_of(world));
  }
  // The engine loads a map late in its frame, when its world asks for one: ServerTravel(where to, not relative, telling
  // nobody). It waits a while first, for players of other machines to hear of it.
  ParameterBlock block(frame.process);
  std::vector<std::uint32_t> words;
  block.add(words, kLoaderMap);
  words.insert(words.end(), {1, 1});
  const std::uint32_t asks = world_info(frame.process, frame.thread_id, load32(memory, exe::g_World));
  run_script(frame.process, frame.thread_id, asks, "ServerTravel", block.put(words));
  store32(memory, place_of(memory, asks, "NextSwitchCountdown"), 0);
}

void Worlds::load_map(GuestCall &call, Process &process) {
  if (nested_ || !journey_) {
    if (!nested_ && !worlds_.empty()) { // another map altogether, the main menu's
      keep_only({.process = process, .thread_id = call.thread_id()}, current_);
    }
    continue_past_frame_setup(call, process, exe::GameEngine_LoadMap);
    return;
  }
  const Journey journey = std::exchange(journey_, std::nullopt).value_or(Journey{});
  const Frame frame{.process = process, .thread_id = call.thread_id()};
  AddressSpace &memory = process.memory();
  win32guest::process::GuestThread &thread = process.threads().running(call.thread_id());
  const std::uint32_t engine = call.cpu().reg[kX86pEcx];
  const std::array<std::uint32_t, 3> arguments{call.arg(0), call.arg(1), call.arg(2)};
  const std::size_t asker = current_;

  in_world(memory, index_of(world_of(memory, journey.player)), [&] {
    take_out(frame, journey.player);
  });
  travelling_.push_back({.player = journey.player, .station = journey.station});
  tell_sound(frame); // the engine silences what it takes for the only world as it loads the next
  const std::size_t index = worlds_.size();
  worlds_.push_back({});
  // Every region is streamed into a copy of the same map, and two packages cannot have one name.
  for (std::size_t i = 0; i < worlds_.size(); ++i) {
    if (i != index && !std::exchange(worlds_[i].renamed, true)) {
      ParameterBlock block(process);
      const std::uint32_t name = block.put(engine_text(std::format("{}Kept{}", kLoaderMap, ++renamed_)));
      static_cast<void>(
          thread.call_member(exe::UObject_Rename,
                             load32(memory, worlds_[i].world + exe::UObject_outer),
                             std::array<std::uint32_t, 3>{name, 0, kLeaveLoadersAlone | kMarkNothingChanged}));
    }
  }
  make_current(memory, index);
  store32(memory, exe::g_FirstMap, find_name(memory, journey.region));
  store32(memory, exe::g_FirstMap + 4, 0);
  lucent::info("worlds",
               "loading {} beside {} other region{}",
               journey.region,
               worlds_.size() - 1,
               worlds_.size() == 2 ? "" : "s");
  sound_.in(kNoWorldYet); // until it has a place in memory
  nested_ = true;
  std::uint32_t loaded = 0;
  with_only(memory, {journey.player}, [&] {
    loaded = thread.call_member(exe::GameEngine_LoadMap, engine, arguments);
  });
  nested_ = false;
  sound_.in(0);
  Held &held = worlds_[index];
  held.world = load32(memory, exe::g_World);
  sound_.rename({.from = kNoWorldYet, .to = held.world});
  held.region = journey.region;
  world_of_[journey.player] = held.world;
  arriving_ = held.world;
  lucent::info("worlds", "loaded: {}, world {:#010x}", loaded, held.world);
  // The engine goes on with the world that asked for the journey, and clears its request.
  make_current(memory, asker);
  call.ret(loaded);
}

void Worlds::take_out(const Frame &frame, std::uint32_t player) {
  AddressSpace &memory = frame.process.memory();
  const std::uint32_t controller = load32(memory, player + exe::LocalPlayer_actor);
  if (controller == 0) {
    return;
  }
  // The script's Destroy leaves a controller that has a player.
  const auto destroy = [&](std::uint32_t actor) {
    static_cast<void>(frame.process.threads()
                          .running(frame.thread_id)
                          .call_member(exe::World_DestroyActor,
                                       load32(memory, exe::g_World),
                                       std::array<std::uint32_t, 3>{actor, 1, 1}));
  };
  std::uint32_t pawn = value_of(memory, controller, "Pawn");
  if (pawn != 0 && find_field(memory, pawn, "Driver") != 0) { // a car, which stays, for whoever else is in it too
    ParameterBlock block(frame.process);
    run_script(frame.process, frame.thread_id, pawn, "DriverLeave", block.put(std::array<std::uint32_t, 2>{1, 0}));
    pawn = value_of(memory, controller, "Pawn");
  }
  if (pawn != 0) {
    // What they carry goes with them; the engine would drop it where they stood.
    if (const std::uint32_t carried = value_of(memory, pawn, "InvManager"); carried != 0) {
      ParameterBlock block(frame.process);
      run_script(
          frame.process, frame.thread_id, carried, "DiscardInventory", block.put(std::array<std::uint32_t, 1>{1}));
    }
    destroy(pawn);
  }
  // Nobody is told that they gave up: they are still in the game.
  if (const std::uint32_t entry = value_of(memory, controller, "PlayerReplicationInfo"); entry != 0) {
    set_flag(memory, entry, flag_of(memory, entry, "bIsInactive"), true);
  }
  destroy(controller);
  store32(memory, player + exe::LocalPlayer_actor, 0);
}

void Worlds::forget_levels(Process &process, std::uint32_t thread_id) {
  AddressSpace &memory = process.memory();
  win32guest::process::GuestThread &thread = process.threads().running(thread_id);
  const std::uint32_t world = load32(memory, exe::g_World);
  const std::uint32_t listeners = load32(memory, exe::g_EngineEvents);
  const std::uint32_t send = load32(memory, load32(memory, listeners) + exe::EngineEventsMethods_send);
  for (const std::uint32_t level : read_array(memory, world + exe::World_levels)) {
    static_cast<void>(thread.call_member(send, listeners, std::array<std::uint32_t, 2>{kLevelRemoved, level}));
    // As the engine does it for a level streamed out: what lives on, a sound for one, may still refer to something of
    // it.
    mark_destroyed(memory, level);
    for (const std::uint32_t component : read_array(memory, level + exe::Level_modelComponents)) {
      mark_destroyed(memory, component);
    }
    for (const std::uint32_t actor : read_array(memory, level + exe::Level_actors)) {
      const std::uint32_t methods = load32(memory, actor);
      const std::uint32_t leave = load32(memory, methods + exe::ActorMethods_leaveWorld);
      const std::uint32_t destroy = load32(memory, methods + exe::ActorMethods_destroyComponents);
      static_cast<void>(thread.call_member(leave, actor, std::array<std::uint32_t, 0>{}));
      static_cast<void>(thread.call_member(destroy, actor, std::array<std::uint32_t, 1>{0}));
      mark_destroyed(memory, actor);
    }
    for (const std::uint32_t sequence : read_array(memory, level + exe::Level_sequences)) {
      static_cast<void>(thread.call_member(exe::Sequence_Destroy, sequence, std::array<std::uint32_t, 0>{}));
    }
  }
  mark_destroyed(memory, world);
}

void Worlds::take_down(const Frame &frame, std::size_t index) {
  AddressSpace &memory = frame.process.memory();
  win32guest::process::GuestThread &thread = frame.process.threads().running(frame.thread_id);
  lucent::info("worlds", "nobody is in {} any more", worlds_[index].region);
  const std::uint32_t goes_on = current_ == index ? worlds_[index == 0 ? 1 : 0].world : worlds_[current_].world;
  make_current(memory, index);
  const std::uint32_t world = worlds_[index].world;
  sound_.silence(frame, world);
  // As the engine does it before it loads the next map.
  const auto run = [&](std::uint32_t function, std::uint32_t self, auto... arguments) {
    static_cast<void>(
        thread.call_member(function, self, std::array<std::uint32_t, sizeof...(arguments)>{arguments...}));
  };
  goes_ = true;
  run(exe::World_FlushLevelStreaming, world, 0U, 1U, 0U, 0U);
  goes_ = false;
  run(exe::World_TermPhysics, world);
  run(exe::World_Cleanup, world, 0U);
  run(exe::World_TellMapCloses, 0);
  forget_levels(frame.process, frame.thread_id);
  run(exe::AnimNodeSlot_CleanUpSequencePool, 0);
  run(exe::UObject_RemoveFromRoot, world);
  // The next one takes its place without this one's values being kept.
  worlds_.erase(worlds_.begin() + static_cast<std::ptrdiff_t>(index));
  current_ = index_of(goes_on);
  store32(memory, exe::g_World, 0);
  run(exe::Objects_CollectGarbage, 0, 0U, kKeptObjects, 1U);
  const Held &next = worlds_[current_];
  for (std::uint32_t i = 0; i < next.next_maps.size(); ++i) {
    store32(memory, exe::g_NextMaps + i * 4, next.next_maps[i]);
  }
  for (std::uint32_t i = 0; i < next.first_map.size(); ++i) {
    store32(memory, exe::g_FirstMap + i * 4, next.first_map[i]);
  }
  store32(memory, exe::g_World, next.world);
}

void Worlds::join(const Frame &frame, const Journey &journey, std::size_t target) {
  AddressSpace &memory = frame.process.memory();
  const std::uint32_t there = worlds_[target].world;
  lucent::info("worlds", "a player joins the others in {}", journey.region);
  const std::size_t left = index_of(world_of(memory, journey.player));
  in_world(memory, left, [&] {
    take_out(frame, journey.player);
  });
  travelling_.push_back({.player = journey.player, .station = journey.station});
  world_of_[journey.player] = there;
  if (players_of(read_players(memory), worlds_[left].world).empty()) {
    take_down(frame, left);
  }
  in_world(memory, index_of(there), [&] {
    // SpawnPlayActor(the address asked for, what went wrong): whether it went well
    ParameterBlock block(frame.process);
    run_script(
        frame.process, frame.thread_id, journey.player, "SpawnPlayActor", block.put(std::array<std::uint32_t, 7>{}));
  });
  arrivals_.push_back(journey);
}

void Worlds::finish_arrivals(const Frame &frame) {
  AddressSpace &memory = frame.process.memory();
  std::erase_if(arrivals_, [&](const Journey &journey) {
    const std::uint32_t controller = load32(memory, journey.player + exe::LocalPlayer_actor);
    if (controller != 0 && (value_of(memory, controller, "Pawn") == 0 ||
                            !has_flag(memory, controller, flag_of(memory, controller, "bSaveGameLoaded")))) {
      return false;
    }
    if (controller != 0) {
      in_world(memory, index_of(world_of(memory, journey.player)), [&] {
        teleport_to(frame, {.controller = controller, .station = journey.station});
      });
      lucent::info("worlds", "the player is taken to the station");
    }
    return true;
  });
}

void Worlds::keep_only(const Frame &frame, std::size_t index) {
  AddressSpace &memory = frame.process.memory();
  const std::uint32_t kept = worlds_[index].world;
  for (std::size_t i = worlds_.size(); i-- > 0;) {
    if (worlds_[i].world == kept) {
      continue;
    }
    in_world(memory, i, [&] {
      for (const std::uint32_t player : read_players(memory)) {
        static_cast<void>(
            save_character(frame.process, frame.thread_id, load32(memory, player + exe::LocalPlayer_actor)));
        take_out(frame, player);
      }
    });
    take_down(frame, i);
  }
  arriving_ = 0;
  asked_.clear();
  arrivals_.clear();
  end_when_together(frame);
  tell_sound(frame);
}

void Worlds::share_missions(const Frame &frame) {
  for (const SharedMissions::Step &step : missions_.take()) {
    for (std::size_t i = 0; i < worlds_.size(); ++i) {
      in_world(frame.process.memory(), i, [&] {
        missions_.count(frame, step);
      });
    }
  }
}

void Worlds::share_pause(const Frame &frame) {
  AddressSpace &memory = frame.process.memory();
  std::vector<std::uint32_t> places;
  bool paused = false;
  for (Held &held : worlds_) {
    places.push_back(place_of(memory, world_info(frame.process, frame.thread_id, held.world), "Pauser"));
    const std::uint32_t pauser = load32(memory, places.back());
    held.pause_lent = held.pause_lent && pauser != 0;
    paused = paused || (pauser != 0 && !held.pause_lent);
  }
  for (std::size_t i = 0; i < worlds_.size(); ++i) {
    if (paused && load32(memory, places[i]) == 0) {
      const std::vector<std::uint32_t> here = players_of(read_players(memory), worlds_[i].world);
      const std::uint32_t controller = load32(memory, here.front() + exe::LocalPlayer_actor);
      if (controller != 0) {
        store32(memory, places[i], value_of(memory, controller, "PlayerReplicationInfo"));
        worlds_[i].pause_lent = true;
      }
    } else if (!paused && std::exchange(worlds_[i].pause_lent, false)) {
      store32(memory, places[i], 0);
    }
  }
}

void Worlds::tell_sound(const Frame &frame) {
  std::vector<RegionSound::Region> regions;
  const std::vector<std::uint32_t> players = read_players(frame.process.memory());
  for (const Held &held : worlds_) {
    std::uint32_t here = 0;
    for (std::size_t i = 0; i < players.size(); ++i) {
      here |= world_of(frame.process.memory(), players[i]) == held.world ? 1U << i : 0U;
    }
    regions.push_back({.world = held.world, .players = here});
  }
  sound_.set(frame.process, frame.thread_id, std::move(regions));
}

void Worlds::end_when_together(const Frame &frame) {
  if (worlds_.size() == 1) {
    AddressSpace &memory = frame.process.memory();
    make_current(memory, 0);
    tell_sound(frame); // which of them it is that stays
    if (worlds_.front().pause_lent) {
      store32(memory, place_of(memory, world_info(frame.process, frame.thread_id, worlds_.front().world), "Pauser"), 0);
    }
    worlds_.clear();
    world_of_.clear();
    current_ = 0;
  }
}

} // namespace bl2::title
