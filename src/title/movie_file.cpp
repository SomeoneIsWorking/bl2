#include "title/movie_file.hpp"

#include <zlib.h>

#include <algorithm>
#include <utility>

namespace bl2::title::movie {
namespace {

constexpr std::size_t kHeader = 8; // the signature, the version, and the length unpacked

// What follows the header, unpacked; empty when `movie` is not one.
Bytes unpacked(std::span<const std::uint8_t> movie) {
  if (movie.size() < kHeader || movie[1] == 'W' || movie[2] != 'X') {
    return {};
  }
  const std::uint32_t length = read32(movie, 4);
  const std::span<const std::uint8_t> body = movie.subspan(kHeader);
  if (movie[0] == 'G') {
    return {body.begin(), body.end()};
  }
  constexpr std::uint32_t kMost = 64U << 20U;
  if (movie[0] != 'C' || length <= kHeader || length > kMost) {
    return {};
  }
  Bytes out(length - kHeader);
  uLongf size = out.size();
  if (uncompress(out.data(), &size, body.data(), body.size()) != Z_OK) {
    return {};
  }
  out.resize(size);
  return out;
}

} // namespace

Box read_box(BitReader &in) {
  const std::uint32_t bits = in.number(5);
  Box box;
  box.left = in.signed_number(bits);
  box.right = in.signed_number(bits);
  box.top = in.signed_number(bits);
  box.bottom = in.signed_number(bits);
  static_cast<void>(in.next_byte());
  return box;
}

void write_box(BitWriter &out, const Box &box) {
  out.number(kBoxBits, 5);
  for (const std::int32_t side : {box.left, box.right, box.top, box.bottom}) {
    out.number(static_cast<std::uint32_t>(side), kBoxBits);
  }
  out.next_byte();
}

std::uint32_t read16(std::span<const std::uint8_t> bytes, std::size_t at) {
  return bytes[at] | static_cast<std::uint32_t>(bytes[at + 1]) << 8U;
}
std::uint32_t read32(std::span<const std::uint8_t> bytes, std::size_t at) {
  std::uint32_t value = 0;
  for (std::size_t i = 4; i > 0; --i) {
    value = value << 8U | bytes[at + i - 1];
  }
  return value;
}
void append(Bytes &out, std::uint32_t value, int bytes) {
  for (; bytes > 0; --bytes, value >>= 8U) {
    out.push_back(static_cast<std::uint8_t>(value));
  }
}

std::optional<Bytes> edited_tags(std::span<const std::uint8_t> tags, const TagEdit &edit) {
  Bytes out;
  bool changed = false;
  std::size_t at = 0;
  while (at + 2 <= tags.size()) {
    constexpr std::uint32_t kLongTag = 0x3F;
    const std::size_t start = at;
    const std::uint32_t head = read16(tags, at);
    at += 2;
    std::size_t length = head & kLongTag;
    if (length == kLongTag) {
      if (at + 4 > tags.size()) {
        return std::nullopt;
      }
      length = read32(tags, at);
      at += 4;
    }
    if (length > tags.size() - at) {
      return std::nullopt;
    }
    const std::optional<Bytes> data = edit({.kind = head >> 6U, .data = tags.subspan(at, length)});
    at += length;
    if (data) {
      append(out, head | kLongTag, 2);
      append(out, static_cast<std::uint32_t>(data->size()), 4);
      out.insert(out.end(), data->begin(), data->end());
      changed = true;
    } else {
      const std::span<const std::uint8_t> same = tags.subspan(start, at - start);
      out.insert(out.end(), same.begin(), same.end());
    }
  }
  return changed ? std::optional(std::move(out)) : std::nullopt;
}

std::optional<Box> stage_of(std::span<const std::uint8_t> movie) {
  const Bytes body = unpacked(movie);
  BitReader in(body, 0);
  const Box stage = read_box(in);
  return in.good() ? std::optional(stage) : std::nullopt;
}

std::optional<Bytes> edited(std::span<const std::uint8_t> movie, const TagEdit &edit, const std::optional<Box> &stage) {
  const Bytes body = unpacked(movie);
  BitReader in(body, 0);
  const Box had = read_box(in);
  const std::size_t rates = in.next_byte(); // the frame rate and count
  const std::size_t start = rates + 4;
  if (!in.good() || start > body.size()) {
    return std::nullopt;
  }
  const std::optional<Bytes> changed = edited_tags(std::span(body).subspan(start), edit);
  if (!changed) {
    return std::nullopt;
  }
  Bytes out(movie.begin(), movie.begin() + kHeader);
  out.front() = 'G'; // not packed
  BitWriter box(out);
  write_box(box, stage.value_or(had));
  out.insert(
      out.end(), body.begin() + static_cast<std::ptrdiff_t>(rates), body.begin() + static_cast<std::ptrdiff_t>(start));
  out.insert(out.end(), changed->begin(), changed->end());
  Bytes length;
  append(length, static_cast<std::uint32_t>(out.size()), 4);
  std::ranges::copy(length, out.begin() + 4);
  return out;
}

} // namespace bl2::title::movie
