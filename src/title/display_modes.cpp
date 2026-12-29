#include "title/display_modes.hpp"

#include <algorithm>
#include <array>
#include <format>

namespace bl2::title {
namespace {

constexpr std::array kHeights{720, 900, 1080, 1440, 2160, 4320};
// A window's picture takes at most this much of the screen, in percent: the title bar and the desktop's panels
// have the rest.
constexpr int kWindowShare = 85;
// The game makes its own buffers with sides that are multiples of this.
constexpr int kStep = 8;

} // namespace

DisplayModes::DisplayModes(PictureSize screen, int auto_height) : screen_(screen) {
  const bool smaller = auto_height != 0 && auto_height < screen_.height;
  modes_.push_back({.name = "Auto", .height = 0, .size = smaller ? of_height(auto_height) : screen_});
  for (const int height : kHeights) {
    if (height <= screen_.height) {
      modes_.push_back({.name = std::format("{}p", height), .height = height, .size = of_height(height)});
    }
  }
}

std::size_t DisplayModes::index_of(int height) const {
  const auto found = std::ranges::find(modes_, height, &Mode::height);
  return found == modes_.end() ? 0 : static_cast<std::size_t>(found - modes_.begin());
}

PictureSize DisplayModes::fit_window(PictureSize size) const {
  const auto fits = [&](PictureSize window) {
    return window.width * 100 <= screen_.width * kWindowShare && window.height * 100 <= screen_.height * kWindowShare;
  };
  if (fits(size)) {
    return size;
  }
  for (auto height = kHeights.rbegin(); height != kHeights.rend(); ++height) {
    if (*height < size.height && fits(of_height(*height))) {
      return of_height(*height);
    }
  }
  return of_height(screen_.height * kWindowShare / 100);
}

PictureSize DisplayModes::for_window(PictureSize size) {
  return {.width = size.width / kStep * kStep, .height = size.height / kStep * kStep};
}

// The width is a multiple of kStep: then a draw over the whole picture is one over the
// whole buffer, which a phone's graphics chip draws faster (win32guest::d3d9::overwrites_target).
PictureSize DisplayModes::of_height(int height) const {
  if (height == screen_.height) {
    return screen_;
  }
  const int unit = kStep * screen_.height;
  return {.width = (height * screen_.width + unit / 2) / unit * kStep, .height = height};
}

} // namespace bl2::title
