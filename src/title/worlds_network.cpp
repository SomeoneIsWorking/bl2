// Regions of title::Worlds that players of other machines are in, or go to (plan 0053).
#include "title/worlds.hpp"

#include "title/engine_arrays.hpp"
#include "title/engine_objects.hpp"
#include "title/leaving_save.hpp"
#include "title/object_flags.hpp"
#include "title/script_call.hpp"
#include "title/stations.hpp"
#include "title/world_objects.hpp"

#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/threads.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/ipv4.h>
#include <lucent/log.h>
#include <lucent/udp_socket.h>

#include <algorithm>
#include <array>
#include <format>
#include <stdexcept>

namespace bl2::title {
namespace {

using win32guest::memory::AddressSpace;
using win32guest::services::load32;
using win32guest::services::store32;

constexpr std::string_view kMenuMap = "menumap";
// The engine's own port and those after it, one for each region of this machine.
constexpr std::uint16_t kFirstPort = 7777;
constexpr std::uint16_t kLastPort = 7789;
constexpr std::uint32_t kPackageEntrySize = 0x48;
constexpr std::uint32_t kPackageOfEntry = 0x8;
// The engine otherwise keeps the entry, without its package, for guests who count by its place; nobody is there yet.
constexpr std::uint32_t kAltogether = 1;

// The engine shares a port with whoever has it, and then either of them gets what comes.
std::uint16_t free_port() {
  for (std::uint16_t port = kFirstPort; port <= kLastPort; ++port) {
    std::string error;
    if (lucent::net::UdpSocket::bind(port, error)) {
      return port;
    }
  }
  return 0;
}

bool is_elsewhere(const AddressSpace &memory, std::uint32_t world) {
  const std::uint32_t network = load32(memory, world + exe::World_netDriver);
  return network != 0 && load32(memory, network + exe::NetDriver_host) != 0;
}

// What another copy calls a station; 0 when the game has none of that name.
std::uint32_t station_named(const Frame &frame, std::uint32_t controller, std::string_view name) {
  try {
    return find_station(frame, controller, name);
  } catch (const std::runtime_error &error) {
    lucent::warn("session", "{}", error.what());
    return 0;
  }
}

} // namespace

void Worlds::open_to_network(const Frame &frame, std::uint32_t world) {
  AddressSpace &memory = frame.process.memory();
  const std::uint16_t port = world == closed_ ? std::uint16_t{0} : free_port();
  if (port == 0) {
    return;
  }
  store32(memory, world + exe::World_port, port);
  in_world(memory, index_of(world), [&] {
    static_cast<void>(frame.process.threads()
                          .running(frame.thread_id)
                          .call(exe::World_StartListening, std::array<std::uint32_t, 0>{}));
  });
  const std::uint32_t network = load32(memory, world + exe::World_netDriver);
  if (network == 0) {
    closed_ = world;
    lucent::error("worlds", "a region could not be opened to the network at port {}", port);
    return;
  }
  // Whoever joins loads what is listed here: not the levels of other regions, and the map every region starts from
  // under the name it has in the game's files.
  const std::uint32_t packages = load32(memory, network + exe::NetDriver_packages);
  win32guest::process::GuestThread &thread = frame.process.threads().running(frame.thread_id);
  const std::uint32_t own = load32(memory, world + exe::UObject_outer);
  const auto entry_at = [&](std::uint32_t index) {
    return load32(memory, packages + exe::PackageMap_entries) + index * kPackageEntrySize;
  };
  std::vector<std::uint32_t> others;
  for (std::uint32_t i = 0; i < load32(memory, packages + exe::PackageMap_entries + 4); ++i) {
    const std::uint32_t package = load32(memory, entry_at(i) + kPackageOfEntry);
    if (package != 0 && package != own && level_of_another(frame.process, frame.thread_id, package, world)) {
      others.push_back(package);
    } else if (package != 0 && package == own) {
      store32(memory, entry_at(i), find_name(memory, kLoaderMap));
      store32(memory, entry_at(i) + 4, 0);
    }
  }
  for (const std::uint32_t package : others) {
    static_cast<void>(thread.call_member(
        exe::PackageMap_RemovePackage, packages, std::array<std::uint32_t, 2>{package, kAltogether}));
  }
  static_cast<void>(thread.call_member(load32(memory, load32(memory, packages) + exe::PackageMapMethods_compute),
                                       packages,
                                       std::array<std::uint32_t, 0>{}));
  lucent::info(
      "worlds", "a region is open to the network at port {}, without {} levels of others", port, others.size());
}

std::vector<session::Region> Worlds::own_regions(const Frame &frame) {
  const AddressSpace &memory = frame.process.memory();
  std::vector<session::Region> own;
  const auto add = [&](std::uint32_t world, const std::string &region) {
    if (region.empty() || region == kMenuMap || is_elsewhere(memory, world)) {
      closed_ = 0; // the next world may be at the same address
      leaving_ = 0;
      return;
    }
    if (world == leaving_) {
      return;
    }
    if (world != arriving_ && load32(memory, world + exe::World_netDriver) == 0) {
      open_to_network(frame, world);
    }
    const bool open = load32(memory, world + exe::World_netDriver) != 0;
    own.push_back(
        {.name = region,
         .port = open ? static_cast<std::uint16_t>(load32(memory, world + exe::World_port)) : std::uint16_t{0}});
  };
  if (const std::uint32_t world = load32(memory, exe::g_World); worlds_.empty() && world != 0) {
    const std::vector<std::uint32_t> players = read_players(memory);
    if (!players.empty() && player_controller(memory, 0) != 0 &&
        value_of(memory, player_controller(memory, 0), "Pawn") != 0) {
      add(world, region_in(frame, world));
    }
  }
  for (const Held &held : worlds_) {
    add(held.world, held.region);
  }
  return own;
}

void Worlds::keep_guests_in(const Frame &frame, std::uint32_t world) {
  AddressSpace &memory = frame.process.memory();
  const std::uint32_t network = load32(memory, world + exe::World_netDriver);
  const std::uint32_t package = load32(memory, world + exe::UObject_outer);
  if (network == 0 || object_named(memory, package, kLoaderMap)) {
    return;
  }
  // They are in a map of the name it has in the game's files, and are sent what is in the one they are said to be in.
  for (const std::uint32_t connection : read_array(memory, network + exe::NetDriver_guests)) {
    const std::uint32_t said = connection + exe::NetConnection_clientWorld;
    if (engine_name(memory, load32(memory, said)) == kLoaderMap) {
      store32(memory, said, load32(memory, package + exe::UObject_name));
      store32(memory, said + 4, load32(memory, package + exe::UObject_name + 4));
    }
  }
}

void Worlds::share_regions(const Frame &frame) {
  AddressSpace &memory = frame.process.memory();
  std::vector<std::uint32_t> worlds;
  worlds.reserve(worlds_.size() + 1);
  for (const Held &held : worlds_) {
    worlds.push_back(held.world);
  }
  if (const std::uint32_t world = load32(memory, exe::g_World); worlds.empty() && world != 0) {
    worlds.push_back(world);
  }
  for (const std::uint32_t world : worlds) {
    if (!is_elsewhere(memory, world)) {
      for (SessionTalk::Arrived &arrived : talk_.look_at(frame, world)) {
        expected_.push_back({.member = arrived.member, .station = std::move(arrived.station), .left = true});
      }
      keep_guests_in(frame, world);
    }
  }
  if (!talk_.active()) {
    return;
  }
  const std::vector<SessionTalk::Directions> goes = talk_.hear();
  const std::vector<session::Region> own = own_regions(frame);
  talk_.tell(own);
  for (const SessionTalk::Answered &answered : talk_.answer(own)) {
    lucent::info("session",
                 "copy {} goes to {}, {}",
                 answered.member,
                 answered.go.region.name,
                 answered.here                  ? "which is here"
                 : answered.go.region.port == 0 ? "which is theirs to open"
                                                : "which another holds");
    if (answered.here) {
      expected_.push_back({.member = answered.member, .station = answered.go.station});
    }
  }
  std::erase_if(expected_, [&](Expected &expected) {
    return place(frame, expected);
  });
  for (const SessionTalk::Directions &where : goes) {
    go_to(frame, where);
  }
}

bool Worlds::place(const Frame &frame, Expected &expected) {
  const AddressSpace &memory = frame.process.memory();
  const std::optional<SessionTalk::Guest> guest = talk_.guest_numbered(expected.member);
  expected.left = expected.left || !guest;
  if (!talk_.knows(expected.member)) {
    return true;
  }
  if (!expected.left || !guest || value_of(memory, guest->controller, "Pawn") == 0) {
    return false;
  }
  in_world(frame.process.memory(), index_of(guest->world), [&] {
    if (const std::uint32_t station = station_named(frame, guest->controller, expected.station); station != 0) {
      teleport_to(frame, {.controller = guest->controller, .station = station});
      lucent::info("session", "copy {} is taken to the station", expected.member);
    }
  });
  return true;
}

bool Worlds::guest_asks(const Frame &frame, std::uint32_t controller, std::uint32_t station) {
  const AddressSpace &memory = frame.process.memory();
  const std::optional<SessionTalk::Guest> guest = apart_() ? talk_.guest(controller) : std::nullopt;
  if (!guest) {
    return false;
  }
  const std::string region = region_of(frame, station);
  const std::string here = worlds_.empty() ? region_in(frame, guest->world) : worlds_[index_of(guest->world)].region;
  if (region == here) {
    in_world(frame.process.memory(), index_of(guest->world), [&] {
      teleport_to(frame, {.controller = controller, .station = station});
    });
    return true;
  }
  talk_.ask({.station = engine_name(memory, load32(memory, station + exe::UObject_name)).value_or(""),
             .region = region,
             .traveller = guest->member});
  return true;
}

void Worlds::go_to(const Frame &frame, const SessionTalk::Directions &where) {
  const session::Go &go = where.go;
  AddressSpace &memory = frame.process.memory();
  const std::uint32_t controller = player_controller(memory, 0);
  const std::uint32_t region = find_name(memory, go.region.name);
  if (controller == 0 || region == 0) {
    lucent::error("session", "this copy cannot go to {}", go.region.name);
    talk_.tell_again();
    return;
  }
  static_cast<void>(save_character(frame.process, frame.thread_id, controller));
  const auto run = [&](std::string_view function, std::span<const std::uint32_t> words) {
    ParameterBlock block(frame.process);
    run_script(frame.process, frame.thread_id, controller, function, block.put(words));
  };
  // Straight into play over there, not to the choice of a character.
  run("ClientSetRestartPlayerAfterLogin", std::array<std::uint32_t, 1>{1});
  if (go.region.port != 0) {
    const std::string address = std::format("{}:{}", lucent::net::format_ipv4(go.region.address), go.region.port);
    lucent::info("session", "to {} at {}", go.region.name, address);
    talk_.goes_on(where);
    leaving_ = load32(memory, exe::g_World);
    run_console(frame.process, frame.thread_id, controller, "open " + address);
    return;
  }
  lucent::info("session", "to {}, in this copy", go.region.name);
  closed_ = 0;
  leaving_ = 0;
  if (const std::uint32_t station = station_named(frame, controller, go.station); station != 0) {
    start_at(frame, {.controller = controller, .station = station});
  }
  store32(memory, exe::g_FirstMap, region);
  store32(memory, exe::g_FirstMap + 4, 0);
  // ClientTravel(where to, as an address of its own, ...)
  ParameterBlock block(frame.process);
  std::vector<std::uint32_t> words;
  block.add(words, kLoaderMap);
  words.push_back(0);
  run_script(frame.process, frame.thread_id, controller, "ClientTravel", block.put(words));
}

} // namespace bl2::title
