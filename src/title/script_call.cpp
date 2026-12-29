#include "title/script_call.hpp"

#include "title/engine_arrays.hpp"
#include "title/engine_objects.hpp"

#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/threads.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <cstddef>
#include <stdexcept>
#include <string>

namespace bl2::title {

void run_script(win32guest::process::Process &process,
                std::uint32_t thread_id,
                std::uint32_t object,
                std::string_view name,
                std::uint32_t parameters) {
  const std::uint32_t function = find_field(process.memory(), object, name);
  if (function == 0) {
    throw std::runtime_error("an object of the game has no " + std::string(name));
  }
  const std::array<std::uint32_t, 3> arguments = {function, parameters, 0};
  static_cast<void>(process.threads().running(thread_id).call_member(exe::UObject_RunFunction, object, arguments));
}

void run_console(win32guest::process::Process &process,
                 std::uint32_t thread_id,
                 std::uint32_t controller,
                 std::string_view line) {
  constexpr std::size_t kWords = 16; // the line, whether to log it, and room for the answer
  ParameterBlock block(process);
  std::vector<std::uint32_t> words;
  block.add(words, line);
  words.resize(kWords);
  run_script(process, thread_id, controller, "ConsoleCommand", block.put(words));
}

ParameterBlock::ParameterBlock(win32guest::process::Process &process)
    : process_(process), heap_(process.heaps().process_heap()) {}

ParameterBlock::~ParameterBlock() {
  for (const std::uint32_t block : blocks_) {
    static_cast<void>(process_.heaps().free(heap_, block));
  }
}

void ParameterBlock::add(std::vector<std::uint32_t> &words, std::string_view text) {
  words.insert(words.end(), {put(engine_text(text)), engine_text_units(text), engine_text_units(text)});
}

std::uint32_t ParameterBlock::put(std::span<const std::uint32_t> words) {
  const auto block = process_.heaps().allocate(heap_, static_cast<std::uint32_t>(words.size() * 4), false);
  if (!block) {
    throw std::runtime_error("no guest room for a script function's parameters");
  }
  blocks_.push_back(*block);
  for (std::size_t i = 0; i < words.size(); ++i) {
    win32guest::services::store32(process_.memory(), *block + static_cast<std::uint32_t>(i * 4), words[i]);
  }
  return *block;
}

} // namespace bl2::title
