#include "title/movie_overrides.hpp"

#include "win32guest/process/process.hpp"

#include <lucent/log.h>

#include "cpu.h"

#include <cstdint>
#include <stdexcept>

namespace bl2::title {
namespace {

constexpr std::uint32_t kGameThreadPlayMovie = 0x005b0b30;
// Past `push ebp` (55) and `mov ebp, esp` (8B EC), the instructions the override does itself.
constexpr std::uint32_t kAfterPrologue = kGameThreadPlayMovie + 3;
// The mode bit GameThreadPlayMovie reads as "never skippable" (its `test [ebp+8], 0x400`).
constexpr std::uint32_t kUnskippable = 0x400;

void play_movie(win32guest::abi::GuestCall &call, win32guest::process::Process &process) {
  X86pCpu &cpu = call.cpu();
  win32guest::memory::AddressSpace &memory = process.memory();
  const std::uint32_t mode = call.arg(0); // thiscall: ECX is the movie, [ESP+4] the mode
  if ((mode & kUnskippable) != 0) {
    if (!memory.write32(cpu.reg[kX86pEsp] + 4, mode & ~kUnskippable)) {
      throw std::runtime_error("the play mode is unwritable");
    }
    lucent::info("movie", "play mode {:#x} leaves skipping to SkippableMovies", mode);
  }
  const std::uint32_t frame = cpu.reg[kX86pEsp] - 4;
  if (!memory.write32(frame, cpu.reg[kX86pEbp])) {
    throw std::runtime_error("the guest stack is unwritable");
  }
  cpu.reg[kX86pEsp] = frame;
  cpu.reg[kX86pEbp] = frame;
  cpu.eip = kAfterPrologue;
  call.transfer();
}

} // namespace

win32guest::process::GuestOverride skippable_movies_override() {
  return {.module = "Borderlands2.exe",
          .address = kGameThreadPlayMovie,
          .name = "GameThreadPlayMovie",
          .handler = play_movie,
          .stdcall_arguments = 0};
}

} // namespace bl2::title
