#pragma once

#include "session/messages.hpp"
#include "title/every_frame.hpp"

#include "win32guest/process/guest_overrides.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace bl2::title {

// Missions of players in different regions (plan 0053). Each region has a MissionTracker of its own; what one counts
// for a mission counts in the others too, where that mission is at the same step.
class SharedMissions {
public:
  // Something a tracker was told.
  struct Step {
    std::uint32_t tracker = 0;
    std::uint32_t function = 0; // the tracker's, by its address
    std::uint32_t about = 0;    // a mission or an objective of one
    std::uint32_t parts = 0;    // of an objective made of several, a bit for each
  };

  // Must outlive the process.
  std::vector<win32guest::process::GuestOverride> overrides();

  // What was counted since this was asked last.
  std::vector<Step> take();
  // Counts it in the region whose turn it is, too.
  void count(const Frame &frame, const Step &step);

  // The same between copies of the game, whose objects lie elsewhere in memory.
  static std::optional<session::Step> for_others(const Frame &frame, const Step &step);
  // Nothing when it is about a mission this copy has not loaded.
  static std::optional<Step> from_another(const Frame &frame, const session::Step &step);

  void save(win32guest::state::Writer &out) const {
    out.values(std::span<const Step>(steps_));
  }
  void load(win32guest::state::Reader &in) {
    steps_ = in.values<Step>();
  }

private:
  std::vector<Step> steps_;
  bool counts_ = false; // what is told now has been told elsewhere
};

} // namespace bl2::title
