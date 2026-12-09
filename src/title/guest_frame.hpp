#pragma once

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/memory/address_space.hpp"

#include <cstdint>

namespace bl2::title {

// An override that lets the overridden function run after all: does the function's own
// `push ebp; mov ebp, esp` and continues at the instruction after it. Throws std::runtime_error when
// the function does not start with those bytes or the guest stack is unwritable.
void continue_past_frame_setup(win32guest::abi::GuestCall &call,
                               win32guest::memory::AddressSpace &memory,
                               std::uint32_t function);

} // namespace bl2::title
