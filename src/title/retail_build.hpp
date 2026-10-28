#pragma once

#include "pe/image_file.hpp"

#include <string_view>

namespace bl2::title {

// Steam Borderlands2.exe, changelist 2863302 (docs/prior-art.md).
inline constexpr std::string_view kExeRelativePath = "Binaries/Win32/Borderlands2.exe";
inline constexpr std::string_view kExeSha256 = "1231b384aea791bc51286664627d03e27d6a77ffd4ec3bb5001186c136504c17";

// Throws std::runtime_error naming the digest when the file is not the build this port targets.
void require_retail_build(const pe::ImageFile &file);

} // namespace bl2::title
