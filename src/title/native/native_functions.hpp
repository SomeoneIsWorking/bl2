#pragma once

#include "title/native/patch.hpp"

#include "cpu.h"

#include <cstdint>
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

// Before any of them runs: where guest address 0 lies, and the leaf that calls the host function at EIP.
void bind_native_functions(std::uint8_t *guest_memory, int (*host_leaf)(X86pCpu *cpu));

} // namespace bl2::title::native
