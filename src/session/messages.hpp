#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

// What copies of the game in one session over a network tell each other (plan 0053).
namespace bl2::session {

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
};

// The answer, or what a station asked for in the first copy's own region leads to: `region.port` 0 is theirs to open.
struct Go {
  std::string station;
  Region region;
};

// From a guest: the regions this copy holds now.
struct Holds {
  std::vector<Region> regions;
};

using Message = std::variant<Ask, Go, Holds>;

std::string write_message(const Message &message);
// Nothing when it is not one of these, or a name in it could not be one of the game's.
std::optional<Message> read_message(std::string_view text);

} // namespace bl2::session
