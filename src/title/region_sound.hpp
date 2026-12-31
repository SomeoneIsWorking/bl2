#pragma once

#include "title/every_frame.hpp"

#include "win32guest/process/guest_overrides.hpp"
#include "win32guest/process/process.hpp"

#include <chrono>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace bl2::title {

// The sound of several regions in one game (plan 0053). Wwise knows one space with an ear for each player; this keeps
// what sounds in a region to the ears of the players there. The music is that of the first player's region; the other's
// plays on unheard.
class RegionSound {
public:
  struct Region {
    std::uint32_t world = 0;
    std::uint32_t players = 0; // a bit for each, by their place among all; their ears have the same

    bool operator==(const Region &) const = default;
  };

  // Must outlive the process.
  std::vector<win32guest::process::GuestOverride> overrides();

  // The regions with their players; none while all are together.
  void set(win32guest::process::Process &process, std::uint32_t thread_id, std::vector<Region> regions);
  // `world` runs, is drawn or loads until the next one does; 0 for none in particular.
  void in(std::uint32_t world) {
    world_ = world;
  }

  [[nodiscard]] std::uint32_t now_in() const {
    return world_;
  }

  // What sounded in `from` belongs to `to`.
  struct Renamed {
    std::uint32_t from;
    std::uint32_t to;
  };
  void rename(const Renamed &region);
  void silence(const Frame &frame, std::uint32_t world);
  // A GearboxDialogComponent's turn, in the region it is in. A line that another region has just begun is spoken there
  // for everyone, and here without a sound.
  void speaks(const Frame &frame, std::uint32_t component);

  void save(win32guest::state::Writer &out) const;
  void load(win32guest::state::Reader &in);

private:
  using GuestCall = win32guest::abi::GuestCall;
  using Process = win32guest::process::Process;

  // What has been set in the whole sound engine, such as calm or fight for the music: by group, by Wwise's numbers.
  using States = std::unordered_map<std::uint32_t, std::uint32_t>;

  // What a speaker's voice is at.
  struct Voice {
    std::uint32_t sounds = 0;
    std::uint32_t playing = 0; // Wwise's number for this once
    bool hushed = false;
  };
  struct Line {
    std::uint32_t world = 0; // where it is heard
    std::chrono::steady_clock::time_point began;
  };

  [[nodiscard]] std::uint32_t ears_of(std::uint32_t sounds, std::uint32_t world) const;
  [[nodiscard]] std::uint32_t all_ears() const;
  // The region whose music is heard, or 0 while all are together.
  [[nodiscard]] std::uint32_t music_from() const;
  void configure_music(GuestCall &call, Process &process);
  void set_state(GuestCall &call, Process &process);

  std::vector<Region> regions_;
  std::uint32_t world_ = 0;
  std::unordered_map<std::uint32_t, std::uint32_t> world_of_; // by Wwise's number for what sounds
  // By region, with 0 for the one there is while all are together.
  std::unordered_map<std::uint32_t, std::uint32_t> music_; // what sounds
  std::unordered_map<std::uint32_t, States> states_;
  std::unordered_map<std::uint32_t, Voice> voices_; // by GearboxDialogComponent, while it has one
  std::unordered_map<std::uint32_t, Line> lines_;   // by GearboxDialogAct_Talk
  std::unordered_set<std::uint32_t> hushed_;        // what sounds, unheard
  bool passes_ = false;                             // the function overridden is about to be run
};

} // namespace bl2::title
