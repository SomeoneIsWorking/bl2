#pragma once

#include "win32guest/process/guest_overrides.hpp"

#include <cstdint>
#include <functional>

namespace bl2::title {

// Every world numbers what runs in it by the game's behavior graphs (chests, machines, doors, enemies), from 0 on, and
// the graphs keep lists of those numbers, which a new world empties. Graphs are shared by all worlds, so a region
// loaded beside another would cut that one off its missions, and take its numbers for its own. Here such a region gets
// numbers nobody else has, and the lists stay.
class BehaviorNumbers {
public:
  // `beside` says whether the world being made is one more. This must outlive the process.
  win32guest::process::GuestOverride override(std::function<bool()> beside);

  void save(win32guest::state::Writer &out) const {
    out.value(regions_);
  }
  void load(win32guest::state::Reader &in) {
    regions_ = in.value<std::uint32_t>();
  }

private:
  std::uint32_t regions_ = 0; // made since the last world that was alone
};

} // namespace bl2::title
