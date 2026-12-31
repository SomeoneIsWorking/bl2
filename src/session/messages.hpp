#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

// What copies of the game in one session over a network tell each other (plan 0053).
namespace bl2::session {

// The copy the session began with; the others are numbered from 1.
inline constexpr std::uint32_t kFirstCopy = 0;

// A region somebody holds, by its map's name in small letters, and where to join it.
struct Region {
  std::string name;
  std::uint32_t address = 0; // IPv4 in host byte order; 0 is the copy that says so
  std::uint16_t port = 0;    // 0 while it is still loading
};

// From a guest: a player of theirs wants to go to a station.
struct Ask {
  std::string station;
  std::string region;
  std::optional<std::uint32_t> traveller; // the copy whose player it is, when that is not the one who says so
};

// The answer, or what a station asked for in the first copy's own region leads to: `region.port` 0 is theirs to open.
struct Go {
  std::string station;
  Region region;
  std::uint32_t copy = kFirstCopy; // the number of the copy this is said to
};

// From a guest: the regions this copy holds now.
struct Holds {
  std::vector<Region> regions;
};

// Something counted for a mission in a region the copy that says so holds.
struct Step {
  enum class What : std::uint8_t { Updated, Decremented, Completed };
  What what = What::Updated;
  std::string about;       // a mission, or an objective of one, by its whole path in the game's packages
  std::uint32_t parts = 0; // of an objective made of several, a bit for each
};

using Message = std::variant<Ask, Go, Holds, Step>;

std::string write_message(const Message &message);
// Nothing when it is not one of these, or a name in it could not be one of the game's.
std::optional<Message> read_message(std::string_view text);

} // namespace bl2::session
