#pragma once

#include "win32guest/process/guest_overrides.hpp"

#include <cstdint>
#include <filesystem>

namespace bl2::title {

constexpr std::uint32_t kHighestQuality = 5;

// The game's first video settings are those of quality `level`, up to kHighestQuality (issue 0027): its own rating of
// the computer gives any graphics card newer than itself the lowest. A profile that got the lowest, as
// `engine_settings` (WillowEngine.ini) says, is raised to it once; what the player changes afterwards stays. Requires
// the retail build (require_retail_build).
win32guest::process::GuestOverride first_quality_override(std::filesystem::path engine_settings,
                                                          std::uint32_t level = kHighestQuality);

} // namespace bl2::title
