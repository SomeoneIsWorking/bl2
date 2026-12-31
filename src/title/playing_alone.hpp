#pragma once

#include "title/every_frame.hpp"

#include <array>
#include <cstdint>

namespace bl2::title {

// What the original does only for somebody who plays alone, since it stops the game: help in a box over the whole
// screen, and the pause while the inventory is open. It counts the players of a region, and whoever is the only one in
// theirs while others play elsewhere is not alone: they get what the original gives the players of a shared game, help
// as text on their own HUD.
class PlayingAlone {
public:
  // To be called every frame; `others` says whether somebody plays in another region.
  void set(const Frame &frame, bool others);

  void save(win32guest::state::Writer &out) const {
    out.value(ones_);
    out.value(found_);
    out.value(others_);
  }
  void load(win32guest::state::Reader &in) {
    ones_ = in.value<decltype(ones_)>();
    found_ = in.value<bool>();
    others_ = in.value<bool>();
  }

private:
  std::array<std::uint32_t, 2> ones_{}; // the numbers in the game's script the count is compared with
  bool found_ = false;
  bool others_ = false;
};

} // namespace bl2::title
