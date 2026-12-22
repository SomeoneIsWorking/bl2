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

} // namespace

void continue_past_frame_setup(win32guest::abi::GuestCall &call,
                               win32guest::process::Process &process,
                               std::uint32_t function) {
  if (!std::ranges::equal(std::span(process.overrides().entry_code(function)).first<kFrameSetup.size()>(), kFrameSetup)) {
    throw std::runtime_error(std::format("{:#010x} does not start with push ebp; mov ebp, esp", function));
  }
  X86pCpu &cpu = call.cpu();
  const std::uint32_t frame = cpu.reg[kX86pEsp] - 4;
  if (!process.memory().write32(frame, cpu.reg[kX86pEbp])) {
    throw std::runtime_error("the guest stack is unwritable");
  }
  cpu.reg[kX86pEsp] = frame;
  cpu.reg[kX86pEbp] = frame;
  cpu.eip = function + kFrameSetup.size();
  call.transfer();
}

} // namespace bl2::title
