#pragma once

#include "win32guest/process/guest_overrides.hpp"

namespace bl2::title {

// The game counts its memory by purpose and by size, for a developer's report the retail game never shows: each block
// it takes or frees carries a header and a trailer for that, and waits for a second lock. The allocator below that
// layer has the same interface and is used straight instead. Requires the retail build (require_retail_build).
win32guest::process::GuestOverride memory_without_statistics_override();

} // namespace bl2::title
