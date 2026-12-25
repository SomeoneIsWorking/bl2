#pragma once

#include <string_view>
#include <vector>

namespace bl2::steam {

// The quoted tokens of one line of Steam's KeyValues text.
[[nodiscard]] std::vector<std::string_view> quoted_tokens(std::string_view line);

} // namespace bl2::steam
