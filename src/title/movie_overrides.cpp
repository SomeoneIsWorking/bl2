#include "title/movie_overrides.hpp"

#include "title/guest_frame.hpp"

#include "borderlands2_symbols.hpp"
#include "win32guest/process/process.hpp"

#include <lucent/log.h>

#include "cpu.h"

#include <cstdint>
#include <stdexcept>

namespace bl2::title {
namespace {

// The mode bit FullScreenMovie_Play reads as "never skippable" (its `test [ebp+8], 0x400`).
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
  continue_past_frame_setup(call, process, symbols::borderlands2::FullScreenMovie_Play);
}

} // namespace

win32guest::process::GuestOverride skippable_movies_override() {
  return {.module = "Borderlands2.exe",
          .address = symbols::borderlands2::FullScreenMovie_Play,
          .name = "FullScreenMovie_Play",
          .handler = play_movie,
          .stdcall_arguments = 0};
}

} // namespace bl2::title
