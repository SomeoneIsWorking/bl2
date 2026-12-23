#include "title/frame_rates.hpp"

#include "config/player_settings.hpp"

#include <algorithm>
#include <cmath>
#include <format>

namespace bl2::title {
namespace {

constexpr int kSteady = 60;
// VSync holds the game to the display's rate. The limit stands a little above it, as the game's own 62 for 60 did: at
// the very rate it would now and then miss a refresh. It counts only where VSync does not wait.
constexpr float kRoom = 2.0F;

} // namespace

FrameRates::FrameRates(float display_rate) {
  const long shown = std::lround(display_rate);
  if (shown > kSteady) {
    rates_.push_back({.name = std::format("{} FPS", kSteady), .choice = kSteady, .limit = static_cast<float>(kSteady)});
  }
  rates_.push_back({.name = std::format("Screen ({} FPS)", shown),
                    .choice = config::kFrameRateOfScreen,
                    .limit = display_rate + kRoom});
}

std::size_t FrameRates::index_of(int choice) const {
  const auto found = std::ranges::find(rates_, choice, &Rate::choice);
  return found == rates_.end() ? rates_.size() - 1 : static_cast<std::size_t>(found - rates_.begin());
}

} // namespace bl2::title
