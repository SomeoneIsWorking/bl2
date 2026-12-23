#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace bl2::title {

// The frame rate limits the game offers on one display: 60 FPS, where the display is faster, and the screen's own rate.
class FrameRates {
public:
  struct Rate {
    std::string name;
    int choice = 0;     // as config::PlayerChoices keeps it
    float limit = 0.0F; // frames a second
  };

  explicit FrameRates(float display_rate);

  [[nodiscard]] std::span<const Rate> rates() const {
    return rates_;
  }
  // The rate of a saved choice; the screen's when this display offers no such rate.
  [[nodiscard]] std::size_t index_of(int choice) const;

private:
  std::vector<Rate> rates_;
};

} // namespace bl2::title
