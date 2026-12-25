#pragma once

#include "win32guest/d3d9/device_states.hpp"

#include "cpu.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <span>

// What the native functions share: guest memory and the calling conventions of the game's compiler.
namespace bl2::title::native {

// Where guest address 0 lies; set once, before any guest code runs (bind_native_functions).
inline std::uint8_t *guest_memory = nullptr;
// A leaf (X86pJitLeafFn) that calls the host function at EIP, a Direct3D method for one.
inline int (*host_leaf)(X86pCpu *cpu) = nullptr;
// The states the game's Direct3D device has already; null when nothing keeps them, and every call is made.
inline const win32guest::d3d9::DeviceStates::Values *device_states = nullptr;

// Two triangles the game draws from its memory, 16 bits an index.
struct DrawnRectangle {
  std::uint32_t direct3d; // the guest's device
  std::span<const std::uint8_t> vertices;
  std::uint32_t stride;
  std::span<const std::uint8_t> indices;
};
// What the host does before such a draw, for one that replaces the whole target; may be empty.
inline std::function<void(const DrawnRectangle &)> before_rectangle;

// Plain accesses: a native function reads what its thread may read without a race, and the guest's own stores after it
// publish what it wrote.
class Memory {
public:
  template <typename T> [[nodiscard]] T load(std::uint32_t address) const {
    T value;
    std::memcpy(&value, base_ + address, sizeof value);
    return value;
  }
  template <typename T> void store(std::uint32_t address, const T &value) const {
    std::memcpy(base_ + address, &value, sizeof value);
  }
  [[nodiscard]] std::uint32_t word(std::uint32_t address) const {
    return load<std::uint32_t>(address);
  }
  [[nodiscard]] std::uint8_t *at(std::uint32_t address) const {
    return base_ + address;
  }

private:
  std::uint8_t *base_ = guest_memory;
};

// A CALL as its function finds it: the return address on top of the stack, the arguments above it.
class Call {
public:
  explicit Call(X86pCpu &cpu) : cpu_(cpu), stack_(cpu.reg[kX86pEsp]) {}
  Call(const Call &) = delete;
  Call &operator=(const Call &) = delete;
  Call(Call &&) = delete;
  Call &operator=(Call &&) = delete;
  ~Call() = default;

  [[nodiscard]] std::uint32_t arg(std::uint32_t index) const {
    return memory.word(stack_ + 4 + index * 4);
  }
  [[nodiscard]] std::uint32_t arg_address(std::uint32_t index) const {
    return stack_ + 4 + index * 4;
  }
  [[nodiscard]] float float_arg(std::uint32_t index) const {
    return memory.load<float>(stack_ + 4 + index * 4);
  }
  [[nodiscard]] std::uint32_t object() const {
    return cpu_.reg[kX86pEcx];
  }

  // A method of a host COM object, called with its arguments on the guest's stack as the game would. Every method the
  // native functions call has a leaf; one that refuses met a call it does not support, which would end the game too.
  template <typename... Arguments>
  std::uint32_t method(std::uint32_t object, std::uint32_t slot, Arguments... arguments) {
    const std::array<std::uint32_t, 2 + sizeof...(arguments)> frame{memory.word(stack_), object, arguments...};
    const std::array registers = std::to_array(cpu_.reg);
    const std::uint32_t function = cpu_.eip;
    const std::uint32_t top = stack_ - static_cast<std::uint32_t>(sizeof frame);
    memory.store(top, frame);
    cpu_.reg[kX86pEsp] = top;
    cpu_.eip = memory.word(memory.word(object) + slot);
    if (host_leaf(&cpu_) == 0) {
      refused(cpu_.eip);
    }
    const std::uint32_t result = cpu_.reg[kX86pEax];
    std::ranges::copy(registers, cpu_.reg);
    cpu_.eip = function; // where the game's own code starts if this function declines after all
    return result;
  }
  // The function's RET, popping `arguments` words of its own; the leaf's result.
  int returns(std::uint32_t arguments = 0) {
    cpu_.eip = memory.word(stack_);
    cpu_.reg[kX86pEsp] = stack_ + 4 + arguments * 4;
    return 1;
  }
  Call &result(std::uint32_t value) {
    cpu_.reg[kX86pEax] = value;
    return *this;
  }

  const Memory memory;

private:
  [[noreturn]] static void refused(std::uint32_t address) {
    std::fprintf(stderr, "a native function's call to the host at %08x was refused\n", address);
    std::abort();
  }

  X86pCpu &cpu_;
  std::uint32_t stack_;
};

// The leaf's result when the game's own code is to run instead; nothing may have changed.
inline constexpr int kDeclined = 0;

} // namespace bl2::title::native
