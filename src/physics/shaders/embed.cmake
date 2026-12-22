# Writes OUTPUT, a C++ header with the SPIR-V of SHADERS (a comma-separated list of .spv files) as
# bl2::physics::shaders::kParticles.
string(REPLACE "," ";" SHADERS "${SHADERS}")
set(arrays "")
set(entries "")
set(count 0)
foreach(file IN LISTS SHADERS)
  get_filename_component(name "${file}" NAME_WE)
  file(READ "${file}" hex HEX)
  string(REGEX REPLACE "(..)(..)(..)(..)" "0x\\4\\3\\2\\1,\n" words "${hex}")
  string(APPEND arrays "inline constexpr std::uint32_t k_${name}[] = {\n${words}};\n")
  string(APPEND entries "    Shader{\"${name}.spv\", k_${name}},\n")
  math(EXPR count "${count} + 1")
endforeach()
file(WRITE "${OUTPUT}" "#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace bl2::physics::shaders {

struct Shader {
  std::string_view name;
  std::span<const std::uint32_t> words;
};

${arrays}
inline constexpr std::array<Shader, ${count}> kParticles{{
${entries}}};

} // namespace bl2::physics::shaders
")
