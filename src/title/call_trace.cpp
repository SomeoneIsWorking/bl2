#include "title/call_trace.hpp"

#include "title/guest_frame.hpp"
#include "win32guest/process/process.hpp"

#include "cpu.h"

#include <lucent/log.h>

#include <format>
#include <optional>
#include <string>

namespace bl2::title {
namespace {

constexpr unsigned kLoggedArguments = 4;
constexpr std::size_t kTextLimit = 260;

// The text at `address` when it is a NUL-terminated UTF-16 string of printable ASCII, as a path or
// a name is; nothing otherwise.
std::optional<std::string> wide_text(const win32guest::memory::AddressSpace &memory, std::uint32_t address) {
  if (address < 0x10000) {
    return std::nullopt;
  }
  std::string text;
  for (std::size_t i = 0; i < kTextLimit; ++i) {
    const auto pair = memory.read32(address + static_cast<std::uint32_t>(i * 2));
    if (!pair) {
      return std::nullopt;
    }
    const std::uint32_t unit = *pair & 0xffffU;
    if (unit == 0) {
      return text.empty() ? std::nullopt : std::optional(text);
    }
    if (unit < 0x20 || unit > 0x7e) {
      return std::nullopt;
    }
    text.push_back(static_cast<char>(unit));
  }
  return std::nullopt;
}

} // namespace

win32guest::process::GuestOverride call_trace_override(std::uint32_t address) {
  return {.module = "Borderlands2.exe",
          .address = address,
          .name = std::format("trace {:#010x}", address),
          .handler =
              [address](win32guest::abi::GuestCall &call, win32guest::process::Process &process) {
                win32guest::memory::AddressSpace &memory = process.memory();
                std::string line = std::format(
                    "{:#010x} from {:#010x} ecx={:#x}", address, call.return_address(), call.cpu().reg[kX86pEcx]);
                for (unsigned i = 0; i < kLoggedArguments; ++i) {
                  const std::uint32_t value = call.arg(i);
                  line += std::format(" {:#x}", value);
                  if (const auto text = wide_text(memory, value)) {
                    line += std::format("=\"{}\"", *text);
                  }
                }
                lucent::info("trace", "{}", line);
                continue_past_frame_setup(call, process, address);
              },
          .stdcall_arguments = 0};
}

} // namespace bl2::title
