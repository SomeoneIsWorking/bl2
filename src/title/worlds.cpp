#include "title/worlds.hpp"
#include "suspend/kept_state.hpp"

#include "title/engine_arrays.hpp"
#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"
#include "title/leaving_save.hpp"
#include "title/object_flags.hpp"
#include "title/script_call.hpp"
#include "title/shared_halves.hpp"
#include "title/stations.hpp"
#include "title/world_objects.hpp"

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

// What the methods of the game's window that take input are given: which controller it is from, and how many arguments.
constexpr unsigned kInputController = 1;
constexpr std::size_t kInputArguments = 7;

} // namespace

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
  std::ranges::move(talk_.overrides(), std::back_inserter(all));
  all.push_back(numbers_.override([this] {
    return nested_ && worlds_.size() > 1;
  }));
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
        const std::uint32_t world = load32(memory, exe::g_World);
        // It asks twice: before the journey, and when the map is about to be put into the world.
        const bool travellers =
            journey_ ? !has_anyone(memory, world, journey_->player) : arriving_ == 0 || arriving_ == world;
        if (!travellers) {
          call.ret(0);
          return;
        }
        continue_past_frame_setup(call, process, exe::WillowGameEngine_eventPauseForLevelLoad);
      },
      2));
  // The pictures of the items in a menu are asked of the region its player is in.
  all.push_back(entry(
      exe::Viewport_Draw_itemPictures,
      "Viewport_Draw_itemPictures",
      [this](GuestCall &call, Process &process) {
        const auto draw = [&] { // the call this stands in place of
          static_cast<void>(process.threads()
                                .running(call.thread_id())
                                .call_member(exe::Globals_DrawItemPictures, 0, std::array<std::uint32_t, 0>{}));
        };
        if (nested_ || worlds_.empty()) { // a region that is being loaded has the loading screen drawn
          draw();
        } else {
          const std::size_t before = current_;
          const std::vector<std::uint32_t> players = read_players(process.memory());
          for (std::size_t i = 0; i < worlds_.size(); ++i) {
            if (!players_of(players, worlds_[i].world).empty()) {
              make_current(process.memory(), i);
              draw();
            }
          }
          make_current(process.memory(), before);
        }
        call.cpu().eip = exe::Viewport_Draw_itemPictures + 5;
        call.transfer();
      },
      0));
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
  // Whoever joins is told to load the map by the name it has in the game's files, not by the one it has here beside
  // others.
  all.push_back(entry(
      exe::World_WelcomePlayer,
      "World_WelcomePlayer",
      [this](GuestCall &call, Process &process) {
        AddressSpace &memory = process.memory();
        const std::uint32_t world = call.cpu().reg[kX86pEcx];
        const std::uint32_t name = load32(memory, world + exe::UObject_outer) + exe::UObject_name;
        if (std::exchange(welcomes_, false) ||
            !engine_name(memory, load32(memory, name)).value_or("").starts_with(kLoaderBeside)) {
          continue_past_frame_setup(call, process, exe::World_WelcomePlayer);
          return;
        }
        const std::array<std::uint32_t, 2> here{load32(memory, name), load32(memory, name + 4)};
        store32(memory, name, find_name(memory, kLoaderMap));
        store32(memory, name + 4, 0);
        welcomes_ = true;
        static_cast<void>(process.threads()
                              .running(call.thread_id())
                              .call_member(exe::World_WelcomePlayer, world, std::array<std::uint32_t, 1>{call.arg(0)}));
        store32(memory, name, here[0]);
        store32(memory, name + 4, here[1]);
        call.ret(0);
      },
      1));
  // A guest loads whatever package their host does, the whole levels of a region they are not in too.
  all.push_back(entry(
      exe::NetDriver_PackageLoaded,
      "NetDriver_PackageLoaded",
      [this](GuestCall &call, Process &process) {
        const std::uint32_t network = call.cpu().reg[kX86pEcx] - exe::NetDriver_packageNotify;
        const auto region = std::ranges::find_if(worlds_, [&](const Held &held) {
          return held.world != 0 && load32(process.memory(), held.world + exe::World_netDriver) == network;
        });
        if (region != worlds_.end() && region->world != arriving_ &&
            level_of_another(process, call.thread_id(), call.arg(0), region->world)) {
          call.ret(0);
          return;
        }
        continue_past_frame_setup(call, process, exe::NetDriver_PackageLoaded);
      },
      1));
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

bool Worlds::has_anyone(const AddressSpace &memory, std::uint32_t world, std::uint32_t leaves) const {
  return guests_of(memory, world) != 0 ||
         std::ranges::any_of(players_of(everyone(memory), world), [leaves](std::uint32_t player) {
           return player != leaves;
         });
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
    if (here.empty() && guests_of(memory, worlds_[i].world) == 0) { // left just now: it goes before the next frame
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
  std::vector<std::size_t> seen; // guests see theirs at their own machine
  for (std::size_t i = 0; i < worlds_.size(); ++i) {
    if (!players_of(players, worlds_[i].world).empty()) {
      seen.push_back(i);
    }
  }
  nested_ = true;
  for (const std::size_t i : seen) {
    make_current(memory, i);
    // Everyone counts, for the shape of the view and the place of the ears; only one with a controller is drawn.
    for (std::size_t p = 0; p < players.size(); ++p) {
      const bool here = world_of(memory, players[p]) == worlds_[i].world;
      store32(memory, players[p] + exe::LocalPlayer_actor, here ? controllers[p] : 0);
    }
    keeps_picture_ = i != seen.front();
    more_to_draw_ = i != seen.back();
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

void Worlds::before_frame(const Frame &frame) {
  const AddressSpace &memory = frame.process.memory();
  rules_.set(frame, apart_());
  playing_alone_.set(frame, !worlds_.empty() || talk_.has_others());
  std::erase_if(travelling_, [&](const Traveller &traveller) {
    const std::uint32_t controller = load32(memory, traveller.player + exe::LocalPlayer_actor);
    return std::ranges::count(read_players(memory), traveller.player) == 0 ||
           (controller != 0 && value_of(memory, controller, "Pawn") != 0 &&
            (arriving_ == 0 || arriving_ != world_of(memory, traveller.player)));
  });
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
  share_regions(frame);
  for (std::size_t i = 0; i < worlds_.size(); ++i) {
    if (goes_elsewhere(frame, worlds_[i].world)) {
      keep_only(frame, i);
      return;
    }
  }
  for (std::size_t i = worlds_.size(); i-- > 0;) {
    if (!has_anyone(memory, worlds_[i].world)) { // they left the game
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

void Worlds::share_missions(const Frame &frame) {
  AddressSpace &memory = frame.process.memory();
  const std::uint32_t only = worlds_.empty() ? load32(memory, exe::g_World) : 0;
  // A guest's trackers are a likeness of those of whoever holds the region, who counts.
  const bool counts = only == 0 || !is_elsewhere(memory, only);
  const auto count = [&](const SharedMissions::Step &step) {
    if (only != 0 && counts) {
      missions_.count(frame, step);
    }
    for (std::size_t i = 0; i < worlds_.size(); ++i) {
      in_world(memory, i, [&] {
        missions_.count(frame, step);
      });
    }
  };
  for (const SharedMissions::Step &step : missions_.take()) {
    count(step);
    if (const auto told = counts && talk_.has_others() ? SharedMissions::for_others(frame, step) : std::nullopt) {
      talk_.tell(*told);
    }
  }
  for (const session::Step &told : talk_.steps()) {
    if (const auto step = SharedMissions::from_another(frame, told)) {
      count(*step);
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
    const std::vector<std::uint32_t> here = players_of(read_players(memory), worlds_[i].world);
    if (paused && load32(memory, places[i]) == 0 && !here.empty() && guests_of(memory, worlds_[i].world) == 0) {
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

namespace {

// A journey, of a kind private to Worlds.
template <class Journey> void save_journey(win32guest::state::Writer &out, const Journey &journey) {
  out.value(journey.player);
  out.value(journey.station);
  out.text(journey.region);
}
template <class Journey> void load_journey(win32guest::state::Reader &in, Journey &journey) {
  journey.player = in.value<std::uint32_t>();
  journey.station = in.value<std::uint32_t>();
  journey.region = in.text();
}
template <class Journey> void save_journeys(win32guest::state::Writer &out, const std::vector<Journey> &journeys) {
  out.value(static_cast<std::uint32_t>(journeys.size()));
  for (const Journey &journey : journeys) {
    save_journey(out, journey);
  }
}
template <class Journey> void load_journeys(win32guest::state::Reader &in, std::vector<Journey> &journeys) {
  journeys.resize(in.value<std::uint32_t>());
  for (Journey &journey : journeys) {
    load_journey(in, journey);
  }
}

} // namespace

void Worlds::save(win32guest::state::Writer &out) const {
  rules_.save(out);
  playing_alone_.save(out);
  sound_.save(out);
  missions_.save(out);
  numbers_.save(out);
  out.value(static_cast<std::uint32_t>(worlds_.size()));
  for (const Held &held : worlds_) {
    out.value(held.world);
    out.text(held.region);
    out.value(held.next_maps);
    out.value(held.first_map);
    out.value(held.pause_lent);
  }
  out.value(static_cast<std::uint32_t>(current_));
  suspend::save_map(out, world_of_);
  save_journeys(out, asked_);
  out.value(journey_.has_value());
  if (journey_) {
    save_journey(out, *journey_);
  }
  save_journeys(out, arrivals_);
  out.values(std::span<const Traveller>(travelling_));
  for (const std::uint32_t word : {closed_, leaving_, arriving_, renamed_}) {
    out.value(word);
  }
}

void Worlds::load(win32guest::state::Reader &in) {
  rules_.load(in);
  playing_alone_.load(in);
  sound_.load(in);
  missions_.load(in);
  numbers_.load(in);
  worlds_.resize(in.value<std::uint32_t>());
  for (Held &held : worlds_) {
    held.world = in.value<std::uint32_t>();
    held.region = in.text();
    held.next_maps = in.value<decltype(held.next_maps)>();
    held.first_map = in.value<decltype(held.first_map)>();
    held.pause_lent = in.value<bool>();
  }
  current_ = in.value<std::uint32_t>();
  suspend::load_map(in, world_of_);
  load_journeys(in, asked_);
  journey_.reset();
  if (in.value<bool>()) {
    journey_ = Journey{};
    load_journey(in, *journey_);
  }
  load_journeys(in, arrivals_);
  travelling_ = in.values<Traveller>();
  for (std::uint32_t *const word : {&closed_, &leaving_, &arriving_, &renamed_}) {
    *word = in.value<std::uint32_t>();
  }
}

} // namespace bl2::title
