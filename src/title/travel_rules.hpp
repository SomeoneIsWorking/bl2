#pragma once

#include "title/every_frame.hpp"

#include <cstdint>

namespace bl2::title {

// What the original asks of everybody before anyone travels, because it takes them all along: it counts down for them,
// and refuses while one of them has a menu open, is down or chooses a character. Nobody has to wait for whoever goes
// alone.
class TravelRules {
public:
  // To be called every frame; `apart` says whether whoever travels goes alone.
  void set(const Frame &frame, bool apart);

  void save(win32guest::state::Writer &out) const {
    for (const std::uint32_t word : {world_, delay_, seconds_, others_}) {
      out.value(word);
    }
  }
  void load(win32guest::state::Reader &in) {
    for (std::uint32_t *const word : {&world_, &delay_, &seconds_, &others_}) {
      *word = in.value<std::uint32_t>();
    }
  }

private:
  std::uint32_t world_ = 0;   // whose game was looked at
  std::uint32_t delay_ = 0;   // where the count of seconds is
  std::uint32_t seconds_ = 0; // the game's own
  std::uint32_t others_ = 0;  // the instruction that leaves the traveller out of what is asked of all, 0 without one
};

} // namespace bl2::title
