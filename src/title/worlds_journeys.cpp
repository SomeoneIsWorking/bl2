// How a player of title::Worlds gets from one region to another, and how regions come and go.
#include "title/worlds.hpp"

#include "title/engine_arrays.hpp"
#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"
#include "title/leaving_save.hpp"
#include "title/object_flags.hpp"
#include "title/script_call.hpp"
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
#include <stdexcept>
#include <string_view>
#include <utility>

namespace bl2::title {
namespace {

using win32guest::memory::AddressSpace;
using win32guest::services::load32;
using win32guest::services::store32;

// The map every journey starts from; the region is streamed into it.
constexpr std::string_view kLoaderMap = "Loader";
constexpr std::uint32_t kNoWorldYet = 1;
constexpr std::uint32_t kLeaveLoadersAlone = 1;
constexpr std::uint32_t kMarkNothingChanged = 4;
// What the engine tells whoever listens: a level is gone from its world.
constexpr std::uint32_t kLevelRemoved = 0x36;
// Objects with this flag, in the upper half of 64, outlive the clean-up.
constexpr std::uint32_t kKeptObjects = 0x4000000;

} // namespace

void Worlds::send(const Frame &frame, std::uint32_t player, std::string_view station) {
  const AddressSpace &memory = frame.process.memory();
  const std::vector<std::uint32_t> players = read_players(memory);
  const std::uint32_t controller =
      player < players.size() ? load32(memory, players[player] + exe::LocalPlayer_actor) : 0;
  if (controller == 0 ||
      (worlds_.empty() && !talk_.is_guest() && !has_anyone(memory, load32(memory, exe::g_World), players[player]))) {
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
  const bool alone = players.size() < 2 && worlds_.empty() && guests_of(memory, load32(memory, exe::g_World)) == 0;
  const bool alone_in_session = alone && talk_.is_guest(); // in a region of their own, others being elsewhere
  if (station == 0 || (!alone_in_session && (alone || (!apart_() && worlds_.empty())))) {
    return false;
  }
  const std::uint32_t controller = value_of(memory, game, "TravelInstigator");
  const auto traveller = std::ranges::find_if(players, [&](std::uint32_t player) {
    return controller != 0 && load32(memory, player + exe::LocalPlayer_actor) == controller;
  });
  if (traveller == players.end()) {
    // Otherwise the wish of a guest whose copy takes no part would end the regions that others are in.
    return guest_asks(frame, controller, station) || !worlds_.empty();
  }
  const std::string region = region_of(frame, station);
  if (alone_in_session) {
    if (region == region_in(frame, load32(memory, exe::g_World))) {
      return false;
    }
    talk_.ask(
        {.station = engine_name(memory, load32(memory, station + exe::UObject_name)).value_or(""), .region = region});
    return true;
  }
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
  if (!has_anyone(memory, world, journey.player)) {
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
  // Every region is streamed into a copy of the same map, and two packages cannot have one name. The region that has
  // the name gets it back: its guests are sent only what is in a map of the name theirs has.
  const auto rename = [&](std::uint32_t world, std::string_view name) {
    ParameterBlock block(process);
    static_cast<void>(thread.call_member(
        exe::UObject_Rename,
        load32(memory, world + exe::UObject_outer),
        std::array<std::uint32_t, 3>{block.put(engine_text(name)), 0, kLeaveLoadersAlone | kMarkNothingChanged}));
  };
  const auto named = std::ranges::find_if(worlds_, [&](const Held &held) {
    return held.world != 0 && object_named(memory, load32(memory, held.world + exe::UObject_outer), kLoaderMap);
  });
  const std::uint32_t keeps_name = named == worlds_.end() ? 0 : named->world;
  if (keeps_name != 0) {
    rename(keeps_name, std::format("{}Beside{}", kLoaderMap, ++renamed_));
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
  if (keeps_name != 0) {
    rename(held.world, std::format("{}Beside{}", kLoaderMap, ++renamed_));
    rename(keeps_name, kLoaderMap);
  }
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
  for (const std::uint32_t network : {exe::World_netDriver, exe::World_peerNetDriver, exe::World_secondPeerNetDriver}) {
    store32(memory, world + network, 0); // the clean-up ends it
  }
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
  if (!has_anyone(memory, worlds_[left].world)) {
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

} // namespace bl2::title
