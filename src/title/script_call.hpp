#pragma once

#include "win32guest/process/process.hpp"

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace bl2::title {

// Runs the script function `name` of `object` on the guest thread `thread_id`, which is in a call of ours, with the
// parameter block at `parameters` (0 for none), which may be shorter than the function's own: what it leaves out is
// zero, and results past its end are lost. Throws std::runtime_error when the object has none.
void run_script(win32guest::process::Process &process,
                std::uint32_t thread_id,
                std::uint32_t object,
                std::string_view name,
                std::uint32_t parameters);

// Has `controller`, a PlayerController, run a line of the game's console.
void run_console(win32guest::process::Process &process,
                 std::uint32_t thread_id,
                 std::uint32_t controller,
                 std::string_view line);

// The parameters of a script function in guest memory, for as long as this lives; the function copies what it keeps.
class ParameterBlock {
public:
  explicit ParameterBlock(win32guest::process::Process &process);
  ~ParameterBlock();
  ParameterBlock(const ParameterBlock &) = delete;
  ParameterBlock &operator=(const ParameterBlock &) = delete;
  ParameterBlock(ParameterBlock &&) = delete;
  ParameterBlock &operator=(ParameterBlock &&) = delete;

  // Appends `text` as the engine's string: data, count, room.
  void add(std::vector<std::uint32_t> &words, std::string_view text);
  // Where `words` now lie.
  std::uint32_t put(std::span<const std::uint32_t> words);

private:
  win32guest::process::Process &process_;
  std::uint32_t heap_;
  std::vector<std::uint32_t> blocks_;
};

} // namespace bl2::title
