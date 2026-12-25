#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

// The game's Flash movies as files (bl2-decomp docs/notes/flash-movies.md).
namespace bl2::title::movie {

using Bytes = std::vector<std::uint8_t>;

// The file format's bit fields: the first bit is a byte's highest. Reading past the end gives zeros and ends `good`.
class BitReader {
public:
  BitReader(std::span<const std::uint8_t> bytes, std::size_t at) : bytes_(bytes), bit_(at * 8) {}

  std::uint32_t number(std::uint32_t bits) {
    std::uint32_t value = 0;
    for (; bits > 0; --bits, ++bit_) {
      const std::size_t byte = bit_ / 8;
      good_ = good_ && byte < bytes_.size();
      value = value << 1U | (good_ ? std::uint32_t{bytes_[byte]} >> (7 - bit_ % 8) & 1U : 0U);
    }
    return value;
  }
  std::int32_t signed_number(std::uint32_t bits) {
    const std::uint32_t value = number(bits);
    const bool negative = bits > 0 && (value >> (bits - 1) & 1U) != 0;
    return static_cast<std::int32_t>(negative ? value | ~0U << bits : value);
  }
  // The byte the next field that starts on one starts at.
  std::size_t next_byte() {
    bit_ = (bit_ + 7) / 8 * 8;
    return bit_ / 8;
  }
  [[nodiscard]] bool good() const {
    return good_;
  }

private:
  std::span<const std::uint8_t> bytes_;
  std::size_t bit_;
  bool good_ = true;
};

class BitWriter {
public:
  explicit BitWriter(Bytes &out) : out_(out) {}

  void number(std::uint32_t value, std::uint32_t bits) {
    for (; bits > 0; --bits) {
      if (free_ == 0) {
        out_.push_back(0);
        free_ = 8;
      }
      --free_;
      out_.back() |= static_cast<std::uint8_t>((value >> (bits - 1) & 1U) << free_);
    }
  }
  void next_byte() {
    free_ = 0;
  }

private:
  Bytes &out_;
  std::uint32_t free_ = 0;
};

// In twentieths of a pixel.
struct Box {
  std::int32_t left = 0;
  std::int32_t right = 0;
  std::int32_t top = 0;
  std::int32_t bottom = 0;

  [[nodiscard]] std::int32_t width() const {
    return right - left;
  }
  [[nodiscard]] std::int32_t height() const {
    return bottom - top;
  }
};

Box read_box(BitReader &in);

inline constexpr std::uint32_t kBoxBits = 20;
void write_box(BitWriter &out, const Box &box);

// Little-endian; the caller has checked that they are there.
std::uint32_t read16(std::span<const std::uint8_t> bytes, std::size_t at);
std::uint32_t read32(std::span<const std::uint8_t> bytes, std::size_t at);
void append(Bytes &out, std::uint32_t value, int bytes);

// One record of a movie, or of a clip within it.
struct Tag {
  std::uint32_t kind = 0;
  std::span<const std::uint8_t> data;
};
// A record's new data; nullopt leaves it as it is.
using TagEdit = std::function<std::optional<Bytes>(const Tag &)>;

// The records in `tags` with `edit` made to each; nullopt when it changed none or they are damaged.
std::optional<Bytes> edited_tags(std::span<const std::uint8_t> tags, const TagEdit &edit);

// A movie's stage; nullopt when `movie` is not one.
std::optional<Box> stage_of(std::span<const std::uint8_t> movie);

// The movie with `edit` made to its records, and on another stage if given; nullopt when that changes no record, or it
// is no movie.
std::optional<Bytes>
edited(std::span<const std::uint8_t> movie, const TagEdit &edit, const std::optional<Box> &stage = {});

} // namespace bl2::title::movie
