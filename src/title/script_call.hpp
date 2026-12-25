#pragma once

#include "win32guest/process/process.hpp"

#include <cstdint>
#include <string_view>

namespace bl2::title {

// Runs the script function `name` of `object` on the guest thread `thread_id`, which is in a call of ours, with the
// parameter block at `parameters` (0 for a function without any). Throws std::runtime_error when the object has none.
void run_script(win32guest::process::Process &process,
                std::uint32_t thread_id,
                std::uint32_t object,
                std::string_view name,
                std::uint32_t parameters);

} // namespace bl2::title
