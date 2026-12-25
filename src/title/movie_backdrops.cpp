#include "title/movie_backdrops.hpp"

#include "title/movie_file.hpp"

#include <array>
#include <cstddef>

namespace bl2::title {
namespace {

using movie::BitReader;
using movie::BitWriter;
using movie::Box;
using movie::Bytes;
using movie::kBoxBits;
using movie::read_box;
using movie::write_box;

constexpr int kWidestScreen = 4; // to its height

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

// How many bytes a shape's colour takes; 0 for a tag that is no shape read here.
std::size_t colour_bytes(std::uint32_t tag) {
  constexpr std::uint32_t kShape = 2;
  constexpr std::uint32_t kShape2 = 22;
  constexpr std::uint32_t kShape3 = 32;
  return tag == kShape || tag == kShape2 ? 3 : tag == kShape3 ? 4 : 0;
}

} // namespace

std::optional<std::vector<std::uint8_t>> with_wide_backdrops(std::span<const std::uint8_t> movie) {
  const std::optional<Box> stage = movie::stage_of(movie);
  if (!stage) {
    return std::nullopt;
  }
  return movie::edited(movie, [&stage](const movie::Tag &tag) -> std::optional<Bytes> {
    const std::size_t colour = colour_bytes(tag.kind);
    return colour == 0 ? std::nullopt : widened(tag.data, colour, *stage);
  });
}

} // namespace bl2::title
