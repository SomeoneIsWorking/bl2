#include "title/world_objects.hpp"

#include "title/engine_arrays.hpp"
#include "title/engine_objects.hpp"
#include "title/object_flags.hpp"
#include "title/script_call.hpp"
#include "title/stations.hpp"

#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/threads.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <algorithm>
#include <array>

namespace bl2::title {

using win32guest::memory::AddressSpace;
using win32guest::services::load32;
using win32guest::services::store32;

namespace {

// Of UObject.flagsHigh.
constexpr std::uint32_t kBeingDestroyed = 0x20000000;
// Of Package.flags.
constexpr std::uint32_t kHoldsLevel = 0x20000;

std::uint32_t player_list(const AddressSpace &memory) {
  return load32(memory, exe::g_Engine) + exe::Engine_gamePlayers;
}

} // namespace

std::vector<std::uint32_t> read_players(const AddressSpace &memory) {
  const std::uint32_t list = player_list(memory);
  std::vector<std::uint32_t> players(load32(memory, list + 4));
  for (std::size_t i = 0; i < players.size(); ++i) {
    players[i] = load32(memory, load32(memory, list) + static_cast<std::uint32_t>(i * 4));
  }
  return players;
}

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

std::uint32_t guests_of(const AddressSpace &memory, std::uint32_t world) {
  const std::uint32_t network = world == 0 ? 0 : load32(memory, world + exe::World_netDriver);
  return network == 0 ? 0 : static_cast<std::uint32_t>(read_array(memory, network + exe::NetDriver_guests).size());
}

bool is_elsewhere(const AddressSpace &memory, std::uint32_t world) {
  const std::uint32_t network = load32(memory, world + exe::World_netDriver);
  return network != 0 && load32(memory, network + exe::NetDriver_host) != 0;
}

bool level_of_another(win32guest::process::Process &process,
                      std::uint32_t thread_id,
                      std::uint32_t package,
                      std::uint32_t world) {
  const AddressSpace &memory = process.memory();
  const auto is_level = [&](std::uint32_t object) {
    return (load32(memory, object + exe::Package_flags) & kHoldsLevel) != 0;
  };
  if (const std::uint32_t file = load32(memory, package + exe::Package_inside); file != 0 && !is_level(package)) {
    ParameterBlock block(process);
    const std::uint32_t text = block.put(engine_text(engine_name(memory, file).value_or("")));
    package = process.threads().running(thread_id).call(exe::UObject_StaticFindObject,
                                                        std::array<std::uint32_t, 4>{0, 0, text, 0});
  }
  if (package == 0 || !is_level(package) || load32(memory, world + exe::UObject_outer) == package) {
    return false;
  }
  const std::uint32_t name = load32(memory, package + exe::UObject_name);
  const std::uint32_t info = world_info(process, thread_id, world);
  return std::ranges::none_of(read_array(memory, place_of(memory, info, "StreamingLevels")), [&](std::uint32_t level) {
    return value_of(memory, level, "PackageName") == name;
  });
}

bool goes_elsewhere(const Frame &frame, std::uint32_t world) {
  const AddressSpace &memory = frame.process.memory();
  return load32(memory, place_of(memory, world_info(frame.process, frame.thread_id, world), "NextURL") + 4) > 1;
}

} // namespace bl2::title
