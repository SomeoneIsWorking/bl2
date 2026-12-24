// Runs recorded slices of the game (x86port's tools/slice/slice_replay.c, whose options these are) with this port's
// native functions in place of the game's, and checks that each ends as the game's own code ended it.
#include "title/native/native_functions.hpp"

#include "slice_replay.h"

#include <algorithm>
#include <cstdint>

namespace {

X86pJitLeafFn leaf(std::uint32_t target, void * /*user*/) {
  const auto functions = bl2::title::native::native_functions();
  const auto found = std::ranges::find(functions, target, &bl2::title::native::Function::address);
  return found == functions.end() ? nullptr : found->leaf;
}

void begin(std::uint8_t *memory, X86pJitLeafFn host_leaf, void * /*user*/) {
  bl2::title::native::bind_native_functions(memory, host_leaf);
}

void patch(std::uint8_t *memory, void * /*user*/) {
  for (const bl2::title::native::Patch &patch : bl2::title::native::native_patches()) {
    std::ranges::copy(patch.bytes, memory + patch.address);
  }
}

} // namespace

int main(int argc, char **argv) {
  const X86pSliceNatives natives{.leaf = leaf, .begin = begin, .patch = patch, .user = nullptr};
  return x86p_slice_replay(argc, argv, &natives, nullptr);
}
