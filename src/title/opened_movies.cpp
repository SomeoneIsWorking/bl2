#include "title/opened_movies.hpp"
#include "suspend/kept_state.hpp"

#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include "cpu.h"

#include <zlib.h>

#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

namespace bl2::title {
namespace {

using Bytes = std::vector<std::uint8_t>;

std::string text_at(const win32guest::memory::AddressSpace &memory, std::uint32_t at) {
  constexpr std::size_t kLongest = 256;
  std::string text;
  while (text.size() < kLongest) {
    const std::uint32_t next =
        memory.read32(at + static_cast<std::uint32_t>(text.size() & ~std::size_t{3})).value_or(0);
    const auto letter = static_cast<char>(next >> (text.size() % 4 * 8) & 0xFFU);
    if (letter == 0) {
      break;
    }
    text.push_back(letter);
  }
  return text;
}

class Movies {
public:
  explicit Movies(std::vector<MovieEdit> edits) : edits_(std::move(edits)) {}

  // The movie file's constructor(its path, its data, how much), __thiscall: the file keeps the data's address.
  void opened(win32guest::abi::GuestCall &call, win32guest::process::Process &process) {
    win32guest::memory::AddressSpace &memory = process.memory();
    const std::uint32_t data = call.arg(1);
    const std::uint32_t size = call.arg(2);
    Bytes movie(size);
    if (!memory.read(data, movie)) {
      throw std::runtime_error("a movie's data is unreadable");
    }
    const auto [known, added] = changed_.try_emplace(crc32(0, movie.data(), size));
    if (added) {
      if (const std::optional<Bytes> changed = edited(text_at(memory, call.arg(0)), movie)) {
        known->second = put(process, *changed);
      }
    }
    if (known->second.address != 0) {
      const std::uint32_t arguments = call.cpu().reg[kX86pEsp] + 4;
      win32guest::services::store32(memory, arguments + 4, known->second.address);
      win32guest::services::store32(memory, arguments + 8, known->second.size);
    }
    continue_past_frame_setup(call, process, exe::MovieFile_Construct);
  }

  void save(win32guest::state::Writer &out) const {
    suspend::save_map(out, changed_);
  }
  void load(win32guest::state::Reader &in) {
    suspend::load_map(in, changed_);
  }

private:
  struct Place {
    std::uint32_t address = 0;
    std::uint32_t size = 0;
  };
  [[nodiscard]] std::optional<Bytes> edited(std::string_view path, const Bytes &movie) const {
    std::optional<Bytes> now;
    for (const MovieEdit &edit : edits_) {
      if (std::optional<Bytes> next = edit(path, now ? *now : movie)) {
        now = std::move(next);
      }
    }
    return now;
  }
  static Place put(win32guest::process::Process &process, const Bytes &movie) {
    const auto size = static_cast<std::uint32_t>(movie.size());
    const auto block = process.heaps().allocate(process.heaps().process_heap(), size, false);
    if (!block || !process.memory().write(*block, movie)) {
      throw std::runtime_error("no guest room for a movie");
    }
    return {.address = *block, .size = size};
  }

  std::vector<MovieEdit> edits_;
  // By the checksum of the game's own data, for as long as the game runs: an open file reads from it.
  std::map<uLong, Place> changed_;
};

} // namespace

win32guest::process::GuestOverride opened_movies_override(std::vector<MovieEdit> edits, suspend::KeptState &kept) {
  auto movies = std::make_shared<Movies>(std::move(edits));
  kept.add("movies", movies);
  return {.module = "Borderlands2.exe",
          .address = exe::MovieFile_Construct,
          .name = "MovieFile_Construct",
          .handler =
              [movies](win32guest::abi::GuestCall &call,
                                                                    win32guest::process::Process &process) {
                movies->opened(call, process);
              },
          .stdcall_arguments = 3};
}

} // namespace bl2::title
