#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace bl2::title {

struct PictureSize {
  int width = 0;
  int height = 0;

  bool operator==(const PictureSize &) const = default;
};

// The picture sizes the game offers on one screen: "Auto", the screen's own size or a height given for it, then the
// usual heights up to the screen's (720p, 1080p, ...), each as wide as the screen's shape makes it.
class DisplayModes {
public:
  struct Mode {
    std::string name;
    int height = 0; // 0 for Auto, as config::PlayerChoices keeps it
    PictureSize size;
  };

  // `auto_height` 0: Auto is the screen's own size.
  explicit DisplayModes(PictureSize screen, int auto_height = 0);

  [[nodiscard]] PictureSize screen() const {
    return screen_;
  }
  [[nodiscard]] std::span<const Mode> modes() const {
    return modes_;
  }
  // The mode of a saved height; Auto's when this screen offers no such height.
  [[nodiscard]] std::size_t index_of(int height) const;
  // `size`, or the largest offered size that leaves room for the desktop around the window.
  [[nodiscard]] PictureSize fit_window(PictureSize size) const;
  // The largest size within `size` that the game draws in a window pixel for pixel: its sides are multiples of 8.
  [[nodiscard]] static PictureSize for_window(PictureSize size);

private:
  [[nodiscard]] PictureSize of_height(int height) const;

  PictureSize screen_;
  std::vector<Mode> modes_;
};

} // namespace bl2::title
