#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace bl2::title {

// How much larger the panels shown in play are where menus are `menu_scale` times as large: they share the screen with
// the game and the buttons.
float panel_scale(float menu_scale);

// One of the game's Flash movies, known by its path, with what is read and tapped in it `menu_scale` times as large
// where the game itself leaves it small for a hand-held screen (issue 0039); nullopt for a movie that stays as it is.
// Lists keep the height they take, so they show fewer rows and turn.
std::optional<std::vector<std::uint8_t>>
with_larger_menus(std::string_view path, std::span<const std::uint8_t> movie, float menu_scale);

} // namespace bl2::title
