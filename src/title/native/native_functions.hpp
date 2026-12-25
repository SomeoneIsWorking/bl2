#pragma once

#include "title/native/guest_function.hpp"
#include "title/native/patch.hpp"

#include "win32guest/d3d9/device_states.hpp"

#include "cpu.h"

#include <cstdint>
#include <functional>
#include <span>

namespace bl2::title::native {

// A hot function of the game written for the host (X86pJitLeafFn is its contract). Each does to memory exactly what the
// game's own does, or declines the call; `native_replay` checks them against recordings of the game's code.
struct Function {
  std::uint32_t address;
  const char *name;
  int (*leaf)(X86pCpu *cpu);
};

[[nodiscard]] std::span<const Function> native_functions();

// What makes the game's code call those native functions that stand for a part of a function. Without them the game's
// code must stay as it is.
[[nodiscard]] std::span<const Patch> native_patches();

// What the native functions reach of the process they run in.
struct Host {
  std::uint8_t *memory;                                                   // where guest address 0 lies
  int (*leaf)(X86pCpu *cpu) = nullptr;                                    // calls the host function at EIP
  const win32guest::d3d9::DeviceStates::Values *device_states = nullptr;  // null: every state is set anew
  std::function<void(const DrawnRectangle &)> before_rectangle = nullptr; // may be empty
};
// Before any of them runs.
void bind_native_functions(const Host &host);

} // namespace bl2::title::native
