#include "title/stations.hpp"

#include "title/engine_objects.hpp"
#include "title/object_flags.hpp"
#include "title/script_call.hpp"

#include "win32guest/services/guest_buffers.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <format>
#include <stdexcept>

namespace bl2::title {
namespace {

using win32guest::memory::AddressSpace;
using win32guest::services::load32;
using win32guest::services::store32;

// What a script function without parameters returns.
std::uint32_t result_of(const Frame &frame, std::uint32_t object, std::string_view function) {
  ParameterBlock block(frame.process);
  const std::uint32_t answer = block.put(std::array<std::uint32_t, 1>{0});
  run_script(frame.process, frame.thread_id, object, function, answer);
  return load32(frame.process.memory(), answer);
}

// An object's name: which one, and the number behind it.
std::array<std::uint32_t, 2> name_of(const AddressSpace &memory, std::uint32_t object) {
  return {load32(memory, object + exe::UObject_name), load32(memory, object + exe::UObject_name + 4)};
}

} // namespace

std::string region_name(const AddressSpace &memory, std::uint32_t name) {
  std::string region = engine_name(memory, name).value_or("");
  std::ranges::transform(region, region.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return region;
}

std::uint32_t find_station(const Frame &frame, std::uint32_t controller, std::string_view name) {
  const AddressSpace &memory = frame.process.memory();
  ParameterBlock block(frame.process);
  // FindTravelStationLookupObject(its name): the station
  const std::uint32_t found = block.put(std::array<std::uint32_t, 3>{find_name(memory, name), 0, 0});
  run_script(frame.process,
             frame.thread_id,
             result_of(frame, result_of(frame, controller, "GetWillowGlobals"), "GetFastTravelStationsLookup"),
             "FindTravelStationLookupObject",
             found);
  const std::uint32_t station = load32(memory, found + 8);
  if (station == 0) {
    throw std::runtime_error(std::format("there is no travel station {}", name));
  }
  return station;
}

std::string region_of(const Frame &frame, std::uint32_t station) {
  const AddressSpace &memory = frame.process.memory();
  ParameterBlock block(frame.process);
  const std::uint32_t name = block.put(std::array<std::uint32_t, 2>{});
  run_script(frame.process, frame.thread_id, station, "GetStationLevelName", name);
  return region_name(memory, load32(memory, name));
}

void start_at(const Frame &frame, const Visit &visit) {
  const std::uint32_t controller = visit.controller;
  AddressSpace &memory = frame.process.memory();
  // A new object with every call: a change counts only once it is handed back.
  const std::uint32_t save = result_of(frame, controller, "GetCachedSaveGame");
  if (save == 0) {
    throw std::runtime_error("the game keeps no character for a player who travels");
  }
  const std::uint32_t last = place_of(memory, save, "LastVisitedTeleporter");
  const std::array<std::uint32_t, 2> name = name_of(memory, visit.station);
  store32(memory, last, name[0]);
  store32(memory, last + 4, name[1]);
  const std::uint32_t pad = result_of(frame, controller, "GetMyControllerId") & 0xffU;
  ParameterBlock block(frame.process);
  run_script(frame.process,
             frame.thread_id,
             result_of(frame, result_of(frame, controller, "GetWillowGlobals"), "GetWillowSaveGameManager"),
             "SetCachedPlayerSaveGame",
             block.put(std::array<std::uint32_t, 2>{pad, save}));
}

void teleport_to(const Frame &frame, const Visit &visit) {
  ParameterBlock block(frame.process);
  const std::uint32_t name = block.put(name_of(frame.process.memory(), visit.station));
  run_script(frame.process, frame.thread_id, visit.controller, "TeleportPlayerToStation", name);
}

} // namespace bl2::title
