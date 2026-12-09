#pragma once

#include "win32guest/process/guest_overrides.hpp"

namespace bl2::title {

// FFullScreenMovieBink::GameThreadPlayMovie (`0x005b0b30`, slot 4 of vtable `0x0167eb00`) makes a
// movie skippable only when `SkippableMovies` lists it and the play mode lacks bit 0x400. The game sets
// that bit on story movies such as New Game's MegaIntro, so a listed movie still could not be skipped.
// The port owns that decision (plan 0007): the list alone says which movies a key ends. The override
// clears the bit, does the function's `push ebp; mov ebp, esp` and goes on into its body.
// Requires the retail build (require_retail_build).
win32guest::process::GuestOverride skippable_movies_override();

} // namespace bl2::title
