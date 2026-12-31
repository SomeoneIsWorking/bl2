#pragma once

#include <string>

namespace bl2::suspend {

// Names this very build: the build ID its linker wrote into it. Empty where it has none.
std::string build_identity();

} // namespace bl2::suspend
