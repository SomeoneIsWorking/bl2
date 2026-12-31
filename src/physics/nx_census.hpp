#pragma once

#include "win32guest/imports/catalog.hpp"
#include "win32guest/process/guest_overrides.hpp"
#include "win32guest/process/host_extension.hpp"
#include "win32guest/process/process.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace bl2::physics {

// Counts every virtual call Borderlands2.exe makes into the game's own PhysX modules, by vtable and
// slot: the exact surface a replacement must answer (bl2-decomp docs/notes/physx.md). Each slot of every vtable
// those modules' constructors store is pointed at a host thunk that counts the call when it comes from
// the exe, then goes on to the slot's own function. It slows PhysX, so it is for measuring calls only.
class NxCensus final : public win32guest::process::HostExtension {
public:
  // Adds the thunks' services to `catalog`; call once, before the process is made.
  explicit NxCensus(win32guest::imports::Catalog &catalog);

  // The override that points the slots at the thunks, just before the game creates its first scene.
  static win32guest::process::GuestOverride install_override();

  // Run end: one line per slot the exe called, with its calls, callers and first arguments.
  void report() const;

  // A run that counts calls is not one to go on with later.
  void save(win32guest::state::Writer & /*out*/, win32guest::process::Process & /*process*/) override {
    throw win32guest::state::Refused("the calls into PhysX are being counted");
  }
  void load(win32guest::state::Reader & /*in*/, win32guest::process::Process & /*process*/) override {
    throw win32guest::state::Refused("the calls into PhysX are being counted");
  }

private:
  struct Slot {
    std::string module;
    std::uint32_t vtable = 0; // relative to the module's base
    std::uint32_t index = 0;
    std::uint32_t function = 0;
    std::uint64_t calls = 0;
    std::map<std::uint32_t, std::uint64_t> callers{}; // return address in the exe
    std::array<std::uint32_t, 6> arguments{};         // of the first call
  };

  static void called(win32guest::abi::GuestCall &call, win32guest::process::Process &process);
  void install(win32guest::process::Process &process);
  void install_module(win32guest::process::Process &process, const win32guest::image::MappedImage &image);

  std::vector<std::string> names_; // of the services, whose names are views of these
  std::vector<Slot> slots_;
  std::unordered_map<std::uint32_t, std::uint32_t> by_thunk_;
  std::uint32_t exe_begin_ = 0;
  std::uint32_t exe_end_ = 0;
  bool installed_ = false;
};

} // namespace bl2::physics
