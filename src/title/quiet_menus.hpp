#pragma once

#include "title/script_events.hpp"

#include "win32guest/process/guest_overrides.hpp"

namespace bl2::title {

// The main and pause menus without what they put before the player unasked (issue 0023). Both require the retail build
// (require_retail_build).

// The "SHiFT Connection Lost" warning, which the port would earn each time a menu opens since it has no Steam ticket to
// sign in with, and the Borderlands 3 banner and advert. Each shows only when the machine has a network, so theirs are
// the questions about the network that are answered with no.
win32guest::process::GuestOverride menus_without_network_notices_override();

// The box of messages that slides in and out: news from Gearbox, content for sale, SHiFT rewards. Refuses to run the
// script function that shows the next one.
ScriptEventRefusal menus_without_messages();

} // namespace bl2::title
