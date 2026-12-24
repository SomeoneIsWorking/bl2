// Runs recorded slices of the game (x86port's tools/slice/slice_replay.c, whose options these are) with this port's
// native functions in place of the game's, and checks that each ends as the game's own code ended it. `-c` before those
// options counts each function's calls, and those it declined.
#include "title/native/native_functions.hpp"

#include "slice_replay.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string_view>
#include <utility>

namespace {

struct Count {
  std::uint64_t calls;
  std::uint64_t declined;
};
constexpr std::size_t kMostFunctions = 128;
std::array<Count, kMostFunctions> counts{};

template <std::size_t kIndex> int counted(X86pCpu *cpu) {
  const int done = bl2::title::native::native_functions()[kIndex].leaf(cpu);
  ++counts[kIndex].calls;
  counts[kIndex].declined += done == 0 ? 1 : 0;
  return done;
}

template <std::size_t... kIndices>
constexpr std::array<X86pJitLeafFn, sizeof...(kIndices)> counted_leaves(std::index_sequence<kIndices...> /*all*/) {
  return {counted<kIndices>...};
}

X86pJitLeafFn leaf(std::uint32_t target, void *user) {
  static constexpr auto kCounted = counted_leaves(std::make_index_sequence<kMostFunctions>());
  const auto functions = bl2::title::native::native_functions();
  const auto found = std::ranges::find(functions, target, &bl2::title::native::Function::address);
  if (found == functions.end()) {
    return nullptr;
  }
  const bool counting = *static_cast<const bool *>(user);
  return counting ? kCounted.at(static_cast<std::size_t>(found - functions.begin())) : found->leaf;
}

void begin(std::uint8_t *memory, X86pJitLeafFn host_leaf, void * /*user*/) {
  bl2::title::native::bind_native_functions({.memory = memory, .leaf = host_leaf});
}

void patch(std::uint8_t *memory, void * /*user*/) {
  for (const bl2::title::native::Patch &patch : bl2::title::native::native_patches()) {
    std::ranges::copy(patch.bytes, memory + patch.address);
  }
}

} // namespace

int main(int argc, char **argv) {
  std::span<char *> arguments(argv, static_cast<std::size_t>(argc));
  bool counting = arguments.size() > 1 && std::string_view(arguments[1]) == "-c";
  if (counting) {
    arguments[1] = arguments[0];
    arguments = arguments.subspan(1);
  }
  const X86pSliceNatives natives{.leaf = leaf, .begin = begin, .patch = patch, .user = &counting};
  const int result = x86p_slice_replay(static_cast<int>(arguments.size()), arguments.data(), &natives, nullptr);
  if (counting) {
    const auto functions = bl2::title::native::native_functions();
    for (std::size_t i = 0; i < functions.size(); ++i) {
      std::printf("%-36s %10llu calls, %10llu declined\n",
                  functions[i].name,
                  static_cast<unsigned long long>(counts.at(i).calls),
                  static_cast<unsigned long long>(counts.at(i).declined));
    }
  }
  return result;
}
