#include "title/movie_backdrops.hpp"

#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include "cpu.h"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <stdexcept>
#include <utility>

namespace bl2::title {
namespace {

using Bytes = std::vector<std::uint8_t>;

constexpr std::size_t kHeader = 8; // the signature, the version, and the length unpacked
constexpr int kWidestScreen = 4;   // to its height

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

constexpr std::uint32_t kBoxBits = 20;

void write_box(BitWriter &out, const Box &box) {
  out.number(kBoxBits, 5);
  for (const std::int32_t side : {box.left, box.right, box.top, box.bottom}) {
    out.number(static_cast<std::uint32_t>(side), kBoxBits);
  }
  out.next_byte();
}

struct Corner {
  std::int32_t x = 0;
  std::int32_t y = 0;
};

// A shape of one solid colour, four straight sides and no outline.
struct Rectangle {
  std::uint32_t number = 0;
  Box bounds;
  std::span<const std::uint8_t> fill; // its fill styles, as stored
  std::uint32_t sides = 0;            // which side of its edges the fill is on, two flags as stored
  std::array<Corner, 5> corners{};    // the last is the first again
};

constexpr std::uint32_t kEdgeFlags = 5; // of a record that is no edge: new styles, line, fill, fill, a move
constexpr std::uint32_t kMoves = 1;

// A straight edge from `from`; nullopt for anything else.
std::optional<Corner> read_edge(BitReader &in, Corner from) {
  if (in.number(2) != 3) {
    return std::nullopt;
  }
  const std::uint32_t bits = in.number(4) + 2;
  if (in.number(1) != 0) {
    from.x += in.signed_number(bits);
    from.y += in.signed_number(bits);
  } else if (in.number(1) != 0) {
    from.y += in.signed_number(bits);
  } else {
    from.x += in.signed_number(bits);
  }
  return from;
}

std::optional<Rectangle> read_rectangle(std::span<const std::uint8_t> shape, std::size_t colour_bytes) {
  if (shape.size() < 2) {
    return std::nullopt;
  }
  Rectangle found;
  found.number = shape[0] | static_cast<std::uint32_t>(shape[1]) << 8U;
  BitReader in(shape, 2);
  found.bounds = read_box(in);
  const std::size_t fill = in.next_byte();
  const std::size_t fill_bytes = 2 + colour_bytes; // how many, the kind of the first, its colour
  if (!in.good() || fill + fill_bytes >= shape.size() || shape[fill] != 1 || shape[fill + 1] != 0 ||
      shape[fill + fill_bytes] != 0) {
    return std::nullopt;
  }
  found.fill = shape.subspan(fill, fill_bytes);
  BitReader edges(shape, fill + fill_bytes + 1);
  const std::uint32_t fill_bits = edges.number(4);
  const std::uint32_t line_bits = edges.number(4);
  if (fill_bits != 1 || edges.number(1) != 0) {
    return std::nullopt;
  }
  const std::uint32_t flags = edges.number(kEdgeFlags);
  if (flags == 0 || (flags & 0x10U) != 0) {
    return std::nullopt;
  }
  Corner at;
  if ((flags & kMoves) != 0) {
    const std::uint32_t bits = edges.number(5);
    at.x = edges.signed_number(bits);
    at.y = edges.signed_number(bits);
  }
  for (const std::uint32_t side : {2U, 4U}) {
    if ((flags & side) != 0 && edges.number(fill_bits) != 0) {
      found.sides |= side;
    }
  }
  if ((flags & 8U) != 0) {
    static_cast<void>(edges.number(line_bits));
  }
  found.corners.front() = at;
  for (std::size_t i = 1; i < found.corners.size(); ++i) {
    const std::optional<Corner> next = read_edge(edges, at);
    if (!next || (next->x != at.x && next->y != at.y)) {
      return std::nullopt;
    }
    at = *next;
    found.corners.at(i) = at;
  }
  const bool closed = at.x == found.corners.front().x && at.y == found.corners.front().y;
  if (found.sides == 0 || !closed || edges.number(1 + kEdgeFlags) != 0 || !edges.good()) {
    return std::nullopt;
  }
  return found;
}

// The shape's data again with `rectangle` as wide as `wide`.
Bytes write_rectangle(const Rectangle &rectangle, const Box &wide) {
  Bytes shape = {static_cast<std::uint8_t>(rectangle.number), static_cast<std::uint8_t>(rectangle.number >> 8U)};
  BitWriter out(shape);
  write_box(out, wide);
  shape.insert(shape.end(), rectangle.fill.begin(), rectangle.fill.end());
  shape.push_back(0);    // no lines
  shape.push_back(0x10); // a fill's number takes one bit, a line's none
  const std::int32_t middle = rectangle.bounds.left + rectangle.bounds.width() / 2;
  const auto moved = [&](Corner corner) {
    return Corner{.x = corner.x < middle ? wide.left : wide.right, .y = corner.y};
  };
  Corner at = moved(rectangle.corners.front());
  out.number(rectangle.sides | kMoves, 1 + kEdgeFlags);
  out.number(kBoxBits, 5);
  out.number(static_cast<std::uint32_t>(at.x), kBoxBits);
  out.number(static_cast<std::uint32_t>(at.y), kBoxBits);
  for (const std::uint32_t side : {2U, 4U}) {
    if ((rectangle.sides & side) != 0) {
      out.number(1, 1);
    }
  }
  constexpr std::uint32_t kEdgeBits = 17; // the most an edge has
  for (std::size_t i = 1; i < rectangle.corners.size(); ++i) {
    const Corner next = moved(rectangle.corners.at(i));
    out.number(3, 2);
    out.number(kEdgeBits - 2, 4);
    out.number(1, 1); // both ways
    out.number(static_cast<std::uint32_t>(next.x - at.x), kEdgeBits);
    out.number(static_cast<std::uint32_t>(next.y - at.y), kEdgeBits);
    at = next;
  }
  out.number(0, 1 + kEdgeFlags);
  return shape;
}

// The rectangle's data widened when it covers `stage`; nullopt when it does not or is wide enough.
std::optional<Bytes> widened(std::span<const std::uint8_t> shape, std::size_t colour_bytes, const Box &stage) {
  const std::optional<Rectangle> rectangle = read_rectangle(shape, colour_bytes);
  const std::int32_t width = stage.height() * kWidestScreen;
  if (!rectangle || rectangle->bounds.width() < stage.width() || rectangle->bounds.height() < stage.height() ||
      rectangle->bounds.width() >= width) {
    return std::nullopt;
  }
  Box wide = rectangle->bounds;
  wide.left += wide.width() / 2 - width / 2;
  wide.right = wide.left + width;
  return write_rectangle(*rectangle, wide);
}

std::uint32_t read16(const Bytes &bytes, std::size_t at) {
  return bytes.at(at) | static_cast<std::uint32_t>(bytes.at(at + 1)) << 8U;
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

// How many bytes a shape's colour takes; 0 for a tag that is no shape read here.
std::size_t colour_bytes(std::uint32_t tag) {
  constexpr std::uint32_t kShape = 2;
  constexpr std::uint32_t kShape2 = 22;
  constexpr std::uint32_t kShape3 = 32;
  return tag == kShape || tag == kShape2 ? 3 : tag == kShape3 ? 4 : 0;
}

class Movies {
public:
  // The movie file's constructor(its path, its data, how much), __thiscall: the file keeps the data's address.
  void opened(win32guest::abi::GuestCall &call, win32guest::process::Process &process) {
    win32guest::memory::AddressSpace &memory = process.memory();
    const std::uint32_t data = call.arg(1);
    const std::uint32_t size = call.arg(2);
    Bytes movie(size);
    if (!memory.read(data, movie)) {
      throw std::runtime_error("a movie's data is unreadable");
    }
    const auto [known, added] = wide_.try_emplace(crc32(0, movie.data(), size));
    if (added) {
      if (const std::optional<Bytes> wide = with_wide_backdrops(movie)) {
        known->second = put(process, *wide);
      }
    }
    if (known->second.address != 0) {
      const std::uint32_t arguments = call.cpu().reg[kX86pEsp] + 4;
      win32guest::services::store32(memory, arguments + 4, known->second.address);
      win32guest::services::store32(memory, arguments + 8, known->second.size);
    }
    continue_past_frame_setup(call, process, exe::MovieFile_Construct);
  }

private:
  struct Place {
    std::uint32_t address = 0;
    std::uint32_t size = 0;
  };
  static Place put(win32guest::process::Process &process, const Bytes &movie) {
    const auto size = static_cast<std::uint32_t>(movie.size());
    const auto block = process.heaps().allocate(process.heaps().process_heap(), size, false);
    if (!block || !process.memory().write(*block, movie)) {
      throw std::runtime_error("no guest room for a movie");
    }
    return {.address = *block, .size = size};
  }

  // By the checksum of the game's own data, for as long as the game runs: an open file reads from it.
  std::map<uLong, Place> wide_;
};

} // namespace

std::optional<Bytes> with_wide_backdrops(std::span<const std::uint8_t> movie) {
  const Bytes body = unpacked(movie);
  if (body.empty()) {
    return std::nullopt;
  }
  BitReader in(body, 0);
  const Box stage = read_box(in);
  std::size_t at = in.next_byte() + 4; // the frame rate and count
  Bytes out(movie.begin(), movie.begin() + kHeader);
  out.front() = 'G';
  if (!in.good() || at > body.size()) {
    return std::nullopt;
  }
  out.insert(out.end(), body.begin(), body.begin() + static_cast<std::ptrdiff_t>(at));
  bool changed = false;
  while (at + 2 <= body.size()) {
    constexpr std::uint32_t kLongTag = 0x3F;
    const std::size_t start = at;
    const std::uint32_t head = read16(body, at);
    at += 2;
    std::size_t length = head & kLongTag;
    if (length == kLongTag) {
      if (at + 4 > body.size()) {
        return std::nullopt;
      }
      length = read32(body, at);
      at += 4;
    }
    if (length > body.size() - at) {
      return std::nullopt;
    }
    const std::span<const std::uint8_t> data = std::span(body).subspan(at, length);
    at += length;
    const std::size_t colour = colour_bytes(head >> 6U);
    const std::optional<Bytes> wide = colour == 0 ? std::nullopt : widened(data, colour, stage);
    if (wide) {
      append(out, (head & ~kLongTag) | kLongTag, 2);
      append(out, static_cast<std::uint32_t>(wide->size()), 4);
      out.insert(out.end(), wide->begin(), wide->end());
      changed = true;
    } else {
      out.insert(
          out.end(), body.begin() + static_cast<std::ptrdiff_t>(start), body.begin() + static_cast<std::ptrdiff_t>(at));
    }
  }
  if (!changed) {
    return std::nullopt;
  }
  Bytes length;
  append(length, static_cast<std::uint32_t>(out.size()), 4);
  std::ranges::copy(length, out.begin() + 4);
  return out;
}

win32guest::process::GuestOverride wide_backdrops_override() {
  return {.module = "Borderlands2.exe",
          .address = exe::MovieFile_Construct,
          .name = "MovieFile_Construct",
          .handler =
              [movies = std::make_shared<Movies>()](win32guest::abi::GuestCall &call,
                                                    win32guest::process::Process &process) {
                movies->opened(call, process);
              },
          .stdcall_arguments = 3};
}

} // namespace bl2::title
