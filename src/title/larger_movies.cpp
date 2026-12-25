#include "title/larger_movies.hpp"

#include "title/movie_file.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <map>
#include <utility>

namespace bl2::title {
namespace {

using movie::BitReader;
using movie::BitWriter;
using movie::Box;
using movie::Bytes;

// What becomes of a size: it is multiplied by the scale, divided by it, or stays.
enum class Size : std::int8_t { kSame, kLarger, kBack };

float factor(Size size, float scale) {
  return size == Size::kLarger ? scale : size == Size::kBack ? 1.0F / scale : 1.0F;
}

constexpr std::uint32_t kStage = 0; // what holds the clips that are in no other

// A clip placed in another, by their numbers in the file, is sized about a point that stays where it is, in the
// holder's pixels.
struct Resize {
  std::string_view movie;
  std::uint32_t holder = kStage;
  std::uint32_t clip = 0;
  float x = 0;
  float y = 0;
  Size across = Size::kLarger;
  Size down = Size::kLarger;
  float longer = 1; // than that, downward
};

constexpr std::string_view kMain = "UI_FrontEnd_TitleMenusClik"; // the pause menu too
constexpr std::string_view kOptions = "UI_Options";
constexpr std::string_view kHud = "UI_HUD";

// A menu grows about its list's upper left corner, and what is not the list or its heading is set back.
constexpr auto kResizes = std::to_array<Resize>({
    {.movie = kMain, .clip = 172, .x = 96.5F, .y = 80.75F},
    {.movie = kMain,
     .holder = 172,
     .clip = 155,
     .x = -265.1F,
     .y = -98.45F,
     .across = Size::kBack,
     .down = Size::kBack},
    {.movie = kMain,
     .holder = 172,
     .clip = 159,
     .x = -265.1F,
     .y = -98.45F,
     .across = Size::kBack,
     .down = Size::kBack},
    // its players, the message of the day, the hint for the row, twice
    {.movie = kMain,
     .holder = 171,
     .clip = 153,
     .x = -265.1F,
     .y = -104.1F,
     .across = Size::kBack,
     .down = Size::kBack},
    {.movie = kMain,
     .holder = 171,
     .clip = 164,
     .x = -265.1F,
     .y = -104.1F,
     .across = Size::kBack,
     .down = Size::kBack},
    {.movie = kMain,
     .holder = 171,
     .clip = 165,
     .x = -265.1F,
     .y = -104.1F,
     .across = Size::kBack,
     .down = Size::kBack},
    {.movie = kMain,
     .holder = 171,
     .clip = 170,
     .x = -265.1F,
     .y = -104.1F,
     .across = Size::kBack,
     .down = Size::kBack},
    {.movie = kMain,
     .holder = 171,
     .clip = 96,
     .x = -265.1F,
     .y = -104.1F,
     .across = Size::kSame,
     .down = Size::kBack,
     .longer = 1.15F},

    {.movie = kOptions, .clip = 162, .x = 96.5F, .y = 81.1F},
    {.movie = kOptions,
     .holder = 162,
     .clip = 151,
     .x = -265.1F,
     .y = -98.1F,
     .across = Size::kBack,
     .down = Size::kBack},
    // the hints, the player's name, the picture of a gamepad and the keys
    {.movie = kOptions,
     .holder = 162,
     .clip = 152,
     .x = -265.1F,
     .y = -98.1F,
     .across = Size::kBack,
     .down = Size::kBack},
    {.movie = kOptions,
     .holder = 162,
     .clip = 153,
     .x = -265.1F,
     .y = -98.1F,
     .across = Size::kBack,
     .down = Size::kBack},
    {.movie = kOptions,
     .holder = 162,
     .clip = 157,
     .x = -265.1F,
     .y = -98.1F,
     .across = Size::kBack,
     .down = Size::kBack},
    {.movie = kOptions,
     .holder = 162,
     .clip = 146,
     .x = -265.1F,
     .y = -98.1F,
     .across = Size::kBack,
     .down = Size::kBack},
    {.movie = kOptions,
     .holder = 162,
     .clip = 149,
     .x = -265.1F,
     .y = -98.1F,
     .across = Size::kSame,
     .down = Size::kBack},
    // the dark behind the list, which slides in from the left
    {.movie = kOptions, .holder = 151, .clip = 150, .x = -410, .down = Size::kSame},
});

// The task on hand stands below the map, which the game sizes itself; a size about here moves it clear.
constexpr Resize kTask{.movie = kHud, .holder = 927, .clip = 160, .x = 983, .y = -100};

// A dialog is made larger by a smaller stage, which the screen's height still shows all of: its buttons undo a size of
// their own. A stage starts at 0, so all that is on it moves there.
constexpr std::string_view kDialog = "UI_Popup_DialogBox";

bool names(std::string_view path, std::string_view movie) {
  return path.find(movie) != std::string_view::npos;
}

struct Matrix {
  float across = 1; // both in the clip's own directions
  float down = 1;
  float across_by_down = 0; // what each adds to the other
  float down_by_across = 0;
  float x = 0; // in twentieths of a pixel
  float y = 0;
};

constexpr float kOne = 65536.0F;
constexpr float kPixel = 20.0F;

Matrix read_matrix(BitReader &in) {
  Matrix found;
  if (in.number(1) != 0) {
    const std::uint32_t bits = in.number(5);
    found.across = static_cast<float>(in.signed_number(bits)) / kOne;
    found.down = static_cast<float>(in.signed_number(bits)) / kOne;
  }
  if (in.number(1) != 0) {
    const std::uint32_t bits = in.number(5);
    found.down_by_across = static_cast<float>(in.signed_number(bits)) / kOne;
    found.across_by_down = static_cast<float>(in.signed_number(bits)) / kOne;
  }
  const std::uint32_t bits = in.number(5);
  found.x = static_cast<float>(in.signed_number(bits));
  found.y = static_cast<float>(in.signed_number(bits));
  return found;
}

void write_matrix(BitWriter &out, const Matrix &matrix) {
  constexpr std::uint32_t kFactorBits = 24;
  constexpr std::uint32_t kPlaceBits = 22;
  const auto put = [&out](float first, float second, float unit, std::uint32_t bits) {
    out.number(bits, 5);
    out.number(static_cast<std::uint32_t>(std::lround(first * unit)), bits);
    out.number(static_cast<std::uint32_t>(std::lround(second * unit)), bits);
  };
  out.number(1, 1);
  put(matrix.across, matrix.down, kOne, kFactorBits);
  out.number(1, 1);
  put(matrix.down_by_across, matrix.across_by_down, kOne, kFactorBits);
  put(matrix.x, matrix.y, 1, kPlaceBits);
  out.next_byte();
}

// A record that places a clip, or moves what is at a depth.
struct Placement {
  std::uint32_t depth = 0;
  std::optional<std::uint32_t> clip; // a new one, by its number
  std::optional<Matrix> matrix;
  std::size_t matrix_at = 0; // in the record, as is the next
  std::size_t matrix_end = 0;
};

std::optional<Placement> read_placement(const movie::Tag &tag) {
  constexpr std::uint32_t kPlace2 = 26;
  constexpr std::uint32_t kPlace3 = 70;
  constexpr std::uint32_t kHasClip = 2;
  constexpr std::uint32_t kHasMatrix = 4;
  const std::size_t depth_at = tag.kind == kPlace3 ? 2 : 1;
  if ((tag.kind != kPlace2 && tag.kind != kPlace3) || tag.data.size() < depth_at + 4) {
    return std::nullopt;
  }
  const std::uint32_t flags = tag.data[0];
  if (tag.kind == kPlace3 && (tag.data[1] & 0x18U) != 0) {
    return std::nullopt; // of a class by name, or a picture: no clip named here is one
  }
  Placement found;
  found.depth = movie::read16(tag.data, depth_at);
  std::size_t at = depth_at + 2;
  if ((flags & kHasClip) != 0) {
    found.clip = movie::read16(tag.data, at);
    at += 2;
  }
  if ((flags & kHasMatrix) != 0) {
    BitReader in(tag.data, at);
    found.matrix = read_matrix(in);
    found.matrix_at = at;
    found.matrix_end = in.next_byte();
    if (!in.good() || found.matrix_end > tag.data.size()) {
      return std::nullopt;
    }
  }
  return found;
}

Bytes with_matrix(const movie::Tag &tag, const Placement &placement, const Matrix &matrix) {
  const std::span<const std::uint8_t> before = tag.data.first(placement.matrix_at);
  const std::span<const std::uint8_t> after = tag.data.subspan(placement.matrix_end);
  Bytes out(before.begin(), before.end());
  BitWriter bits(out);
  write_matrix(bits, matrix);
  out.insert(out.end(), after.begin(), after.end());
  return out;
}

Matrix resized(Matrix matrix, const Resize &resize, float scale) {
  const float across = factor(resize.across, scale);
  const float down = factor(resize.down, scale) * resize.longer;
  matrix.across *= across;
  matrix.across_by_down *= across;
  matrix.x = resize.x * kPixel + (matrix.x - resize.x * kPixel) * across;
  matrix.down *= down;
  matrix.down_by_across *= down;
  matrix.y = resize.y * kPixel + (matrix.y - resize.y * kPixel) * down;
  return matrix;
}

// The clips on a dialog's stage, on a smaller one with the same middle.
class SmallerStage {
public:
  SmallerStage(const Box &stage, float scale) {
    const auto side = [scale](std::int32_t size) {
      return static_cast<std::int32_t>(std::lround(static_cast<float>(size) / scale));
    };
    stage_ = {.left = 0, .right = side(stage.width()), .top = 0, .bottom = side(stage.height())};
    x_ = static_cast<float>(stage.width() - stage_.right) / 2;
    y_ = static_cast<float>(stage.height() - stage_.bottom) / 2;
  }
  [[nodiscard]] const Box &stage() const {
    return stage_;
  }
  [[nodiscard]] std::optional<Bytes> edit(const movie::Tag &tag) const {
    const std::optional<Placement> placement = read_placement(tag);
    if (!placement || !placement->matrix) {
      return std::nullopt;
    }
    Matrix moved = *placement->matrix;
    moved.x -= x_;
    moved.y -= y_;
    return with_matrix(tag, *placement, moved);
  }

private:
  Box stage_;
  float x_ = 0;
  float y_ = 0;
};

// The clips one holder places, record by record: a later record may move what an earlier one placed at its depth.
class Placements {
public:
  Placements(std::vector<Resize> resizes, float scale) : resizes_(std::move(resizes)), scale_(scale) {}

  std::optional<Bytes> edit(const movie::Tag &tag) {
    const std::optional<Placement> placement = read_placement(tag);
    if (!placement) {
      return std::nullopt;
    }
    if (placement->clip) {
      const auto found = std::ranges::find(resizes_, *placement->clip, &Resize::clip);
      placed_[placement->depth] = found == resizes_.end() ? nullptr : &*found;
    }
    const auto placed = placed_.find(placement->depth);
    if (!placement->matrix || placed == placed_.end() || placed->second == nullptr) {
      return std::nullopt;
    }
    return with_matrix(tag, *placement, resized(*placement->matrix, *placed->second, scale_));
  }

private:
  std::vector<Resize> resizes_;
  std::map<std::uint32_t, const Resize *> placed_; // by depth
  float scale_;
};

Placements placements(std::uint32_t holder, std::string_view path, float scale) {
  std::vector<Resize> own;
  std::ranges::copy_if(kResizes, std::back_inserter(own), [&](const Resize &resize) {
    return resize.holder == holder && names(path, resize.movie);
  });
  if (holder == kTask.holder && names(path, kTask.movie)) {
    own.push_back(kTask);
  }
  return {std::move(own), scale};
}

} // namespace

float panel_scale(float menu_scale) {
  constexpr float kShare = 0.6F;
  return 1 + (menu_scale - 1) * kShare;
}

std::optional<std::vector<std::uint8_t>>
with_larger_menus(std::string_view path, std::span<const std::uint8_t> movie, float menu_scale) {
  if (menu_scale <= 1) {
    return std::nullopt;
  }
  if (names(path, kDialog)) {
    const std::optional<Box> stage = movie::stage_of(movie);
    if (!stage) {
      return std::nullopt;
    }
    const SmallerStage smaller(*stage, menu_scale);
    return movie::edited(
        movie,
        [&smaller](const movie::Tag &tag) {
          return smaller.edit(tag);
        },
        smaller.stage());
  }
  const bool play = names(path, kHud);
  const float scale = play ? panel_scale(menu_scale) : menu_scale;
  const bool known = play || std::ranges::any_of(kResizes, [&](const Resize &resize) {
                       return names(path, resize.movie);
                     });
  if (!known) {
    return std::nullopt;
  }
  Placements on_stage = placements(kStage, path, scale);
  return movie::edited(movie, [&](const movie::Tag &tag) -> std::optional<Bytes> {
    constexpr std::uint32_t kClip = 39;
    constexpr std::size_t kClipHead = 4; // its number, its frames
    if (tag.kind != kClip || tag.data.size() < kClipHead) {
      return on_stage.edit(tag);
    }
    Placements inside = placements(movie::read16(tag.data, 0), path, scale);
    std::optional<Bytes> records = movie::edited_tags(tag.data.subspan(kClipHead), [&inside](const movie::Tag &record) {
      return inside.edit(record);
    });
    if (records) {
      records->insert(records->begin(), tag.data.begin(), tag.data.begin() + kClipHead);
    }
    return records;
  });
}

} // namespace bl2::title
