#pragma once

#include "win32guest/process/guest_overrides.hpp"

#include <filesystem>

namespace bl2::title {

// The game's first video settings are those of its highest quality level (issue 0027): its own rating of the computer
// gives any graphics card newer than itself the lowest. A profile that got the lowest, as `engine_settings`
// (WillowEngine.ini) says, is raised once; what the player changes afterwards stays. Requires the retail build
// (require_retail_build).
win32guest::process::GuestOverride top_quality_override(std::filesystem::path engine_settings);

} // namespace bl2::title
