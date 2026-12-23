#include "title/engine_arrays.hpp"

#include "title/engine_objects.hpp"

#include "win32guest/process/threads.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <stdexcept>

namespace bl2::title {
namespace {

using win32guest::services::load32;
using win32guest::services::store32;

constexpr std::uint32_t kArrayBytes = 12;
constexpr std::uint32_t kAlignment = 8; // what the engine asks for its own arrays

} // namespace

std::vector<std::uint32_t> engine_text(std::string_view text) {
  std::vector<std::uint32_t> words((text.size() + 2) / 2, 0);
  for (std::size_t i = 0; i < text.size(); ++i) {
    words[i / 2] |= static_cast<std::uint32_t>(static_cast<unsigned char>(text[i])) << (i % 2 * 16);
  }
  return words;
}

EngineArrays::EngineArrays(win32guest::process::Process &process, std::uint32_t thread_id)
    : process_(process), thread_(process.threads().running(thread_id)) {}

std::uint32_t EngineArrays::reallocate(std::uint32_t block, std::uint32_t bytes) {
  const std::uint32_t allocator = load32(process_.memory(), exe::g_Allocator);
  if (allocator == 0) {
    throw std::runtime_error("the engine's allocator does not exist yet");
  }
  const std::uint32_t function =
      load32(process_.memory(), load32(process_.memory(), allocator) + exe::Allocator_reallocate);
  const std::array<std::uint32_t, 3> arguments = {block, bytes, kAlignment};
  const std::uint32_t made = thread_.call_member(function, allocator, arguments);
  if (bytes != 0 && made == 0) {
    throw std::runtime_error("the engine's allocator has no room for an array");
  }
  return made;
}

void EngineArrays::set_words(std::uint32_t array, std::span<const std::uint32_t> words, std::uint32_t count) {
  win32guest::memory::AddressSpace &memory = process_.memory();
  const std::uint32_t data =
      reallocate(load32(memory, array), static_cast<std::uint32_t>(words.size() * sizeof(std::uint32_t)));
  for (std::size_t i = 0; i < words.size(); ++i) {
    store32(memory, data + static_cast<std::uint32_t>(i * sizeof(std::uint32_t)), words[i]);
  }
  store32(memory, array, data);
  store32(memory, array + 4, count);
  store32(memory, array + 8, count);
}

void EngineArrays::keep_strings(std::uint32_t array, std::uint32_t count) {
  win32guest::memory::AddressSpace &memory = process_.memory();
  const std::uint32_t data = load32(memory, array);
  const std::uint32_t held = load32(memory, array + 4);
  for (std::uint32_t i = count; i < held; ++i) {
    if (const std::uint32_t text = load32(memory, data + i * kArrayBytes); text != 0) {
      reallocate(text, 0);
    }
  }
  if (count < held) {
    store32(memory, array + 4, count);
  }
}

void EngineArrays::set_strings(std::uint32_t array, std::span<const std::string> texts) {
  win32guest::memory::AddressSpace &memory = process_.memory();
  keep_strings(array, 0);
  const std::vector<std::uint32_t> empty(texts.size() * (kArrayBytes / 4), 0);
  set_words(array, empty, static_cast<std::uint32_t>(texts.size()));
  const std::uint32_t data = load32(memory, array);
  for (std::size_t i = 0; i < texts.size(); ++i) {
    set_words(data + static_cast<std::uint32_t>(i) * kArrayBytes, engine_text(texts[i]), engine_text_units(texts[i]));
  }
}

} // namespace bl2::title
