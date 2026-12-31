#include "title/guest_frame.hpp"

#include "cpu.h"

#include <algorithm>
#include <array>
#include <format>
#include <span>
#include <stdexcept>

namespace bl2::title {
namespace {

// push ebp; mov ebp, esp
constexpr std::array<std::uint8_t, 3> kFrameSetup = {0x55, 0x8b, 0xec};
// push ebx; mov ebx, esp
constexpr std::array<std::uint8_t, 3> kAlignedFrameSetup = {0x53, 0x8b, 0xdc};
// sub esp, imm8, whose third byte is the size
constexpr std::array<std::uint8_t, 2> kStackReserve = {0x83, 0xec};
constexpr std::uint32_t kEntryBytes = 3;

} // namespace

void continue_past_frame_setup(win32guest::abi::GuestCall &call,
                               win32guest::process::Process &process,
                               std::uint32_t function) {
  const auto entry = std::span(process.overrides().entry_code(function)).first<kEntryBytes>();
  X86pCpu &cpu = call.cpu();
  if (std::ranges::equal(entry.first<kStackReserve.size()>(), kStackReserve) && entry[2] < 0x80) {
    // The flags SUB writes are dead at a function's entry.
    cpu.reg[kX86pEsp] -= entry[2];
    cpu.eip = function + kEntryBytes;
    call.transfer();
    return;
  }
  const bool aligned = std::ranges::equal(entry, kAlignedFrameSetup);
  if (!aligned && !std::ranges::equal(entry, kFrameSetup)) {
    throw std::runtime_error(std::format(
        "{:#010x} starts with none of push ebp; mov ebp, esp, push ebx; mov ebx, esp and sub esp, imm8", function));
  }
  const auto base = aligned ? kX86pEbx : kX86pEbp;
  const std::uint32_t frame = cpu.reg[kX86pEsp] - 4;
  if (!process.memory().write32(frame, cpu.reg[base])) {
    throw std::runtime_error("the guest stack is unwritable");
  }
  cpu.reg[kX86pEsp] = frame;
  cpu.reg[base] = frame;
  cpu.eip = function + kEntryBytes;
  call.transfer();
}

} // namespace bl2::title
