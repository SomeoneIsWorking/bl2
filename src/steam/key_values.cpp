#include "steam/key_values.hpp"

namespace bl2::steam {

std::vector<std::string_view> quoted_tokens(std::string_view line) {
  std::vector<std::string_view> tokens;
  std::size_t at = line.find('"');
  while (at != std::string_view::npos) {
    const std::size_t end = line.find('"', at + 1);
    if (end == std::string_view::npos) {
      break;
    }
    tokens.push_back(line.substr(at + 1, end - at - 1));
    at = line.find('"', end + 1);
  }
  return tokens;
}

} // namespace bl2::steam
