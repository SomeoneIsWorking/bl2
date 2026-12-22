#pragma once

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <utility>
#include <vector>

namespace bl2::physics {

// Changes to the solver's slots, waiting for its next step. The GPU runs a step's commands in no order, so each slot
// has one: the last.
template <class Command> class SlotCommands {
public:
  void put(const Command &command) {
    if (command.slot >= place_.size()) {
      place_.resize(command.slot + std::size_t{1});
    }
    std::uint32_t &place = place_[command.slot];
    if (place == 0) {
      commands_.emplace_back();
      place = static_cast<std::uint32_t>(commands_.size());
    }
    commands_[place - 1] = command;
  }
  [[nodiscard]] bool empty() const {
    return commands_.empty();
  }
  [[nodiscard]] std::vector<Command> take() {
    for (const Command &command : commands_) {
      place_[command.slot] = 0;
    }
    return std::exchange(commands_, {});
  }

private:
  std::vector<Command> commands_;
  std::vector<std::uint32_t> place_; // by slot: in commands_, plus 1
};

// Where `wanted` slots fit between those of `owners`, each of which has `limit` from `first_slot` on.
template <class Owner> std::uint32_t first_gap(const std::vector<Owner *> &owners, std::uint32_t wanted) {
  std::vector<const Owner *> placed;
  std::ranges::copy_if(owners, std::back_inserter(placed), [](const Owner *owner) {
    return owner != nullptr;
  });
  std::ranges::sort(placed, {}, &Owner::first_slot);
  std::uint32_t first = 0;
  for (const Owner *other : placed) {
    if (other->first_slot - first >= wanted) {
      break;
    }
    first = other->first_slot + other->limit;
  }
  return first;
}

} // namespace bl2::physics
