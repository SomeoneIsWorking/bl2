#pragma once

#include "title/every_frame.hpp"

#include "win32guest/process/guest_overrides.hpp"
#include "win32guest/process/process.hpp"

#include <cstdint>
#include <unordered_map>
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

  // What sounded in `from` belongs to `to`.
  struct Renamed {
    std::uint32_t from;
    std::uint32_t to;
  };
  void rename(const Renamed &region);
  void silence(const Frame &frame, std::uint32_t world);

private:
  using GuestCall = win32guest::abi::GuestCall;
  using Process = win32guest::process::Process;

  // What has been set in the whole sound engine, such as calm or fight for the music: by group, by Wwise's numbers.
  using States = std::unordered_map<std::uint32_t, std::uint32_t>;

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
  bool passes_ = false; // the function overridden is about to be run
};

} // namespace bl2::title
