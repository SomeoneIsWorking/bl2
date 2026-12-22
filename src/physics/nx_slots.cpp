#include "physics/nx_slots.hpp"

#include <array>
#include <cstring>

namespace bl2::physics {
namespace {

// Moves a service's EAX to ST(0): call thunk; push eax; fld dword [esp]; add esp, 4; ret. It serves methods without
// arguments, which the thunk's own return address would otherwise displace.
constexpr std::uint32_t kStubBytes = 16;
constexpr std::uint32_t kCallBytes = 5;

std::array<std::uint8_t, kStubBytes> real_stub(std::uint32_t at, std::uint32_t thunk) {
  std::array<std::uint8_t, kStubBytes> code{
      0xe8, 0, 0, 0, 0, 0x50, 0xd9, 0x04, 0x24, 0x83, 0xc4, 0x04, 0xc3, 0xcc, 0xcc, 0xcc};
  const std::uint32_t distance = thunk - (at + kCallBytes);
  std::memcpy(&code[1], &distance, sizeof distance);
  return code;
}

} // namespace

NxInterface::NxInterface(std::string name, std::uint32_t slots, std::initializer_list<std::vector<NxSlot>> implemented)
    : name_("nx-" + std::move(name)), entries_(slots) {
  for (const std::vector<NxSlot> &part : implemented) {
    implemented_.insert(implemented_.end(), part.begin(), part.end());
  }
  for (std::uint32_t i = 0; i < slots; ++i) {
    entries_[i].name = std::format("+{:#x}", i * 4);
  }
  for (const NxSlot &slot : implemented_) {
    Entry &entry = entries_.at(slot.offset / 4);
    if (entry.slot != nullptr || (slot.real && slot.arguments != 0)) {
      throw std::logic_error(
          std::format("{} {} at {:#x} is given twice or returns a real with arguments", name_, slot.name, slot.offset));
    }
    entry.name = slot.name;
    entry.slot = &slot;
  }
}

void NxInterface::add_to(win32guest::imports::Catalog &catalog) const {
  std::vector<win32guest::imports::Service> services;
  services.reserve(implemented_.size());
  for (const NxSlot &slot : implemented_) {
    services.emplace_back(win32guest::imports::ImportName{name_, slot.name}, slot.handler, slot.arguments);
  }
  catalog.add(services);
}

std::uint32_t NxInterface::vtable(win32guest::process::Process &process) {
  if (vtable_ != 0) {
    return vtable_;
  }
  const auto words = static_cast<std::uint32_t>(entries_.size() * 4);
  const auto block = process.memory().commit_top_down(words + static_cast<std::uint32_t>(entries_.size()) * kStubBytes);
  if (!block) {
    throw std::runtime_error("no guest room for the vtable of " + name_);
  }
  const GuestValues guest(process.memory());
  for (std::uint32_t i = 0; i < entries_.size(); ++i) {
    const Entry &entry = entries_[i];
    std::uint32_t function = process.thunks().bind({name_, entry.name});
    if (entry.slot != nullptr && entry.slot->real) {
      const std::uint32_t stub = *block + words + i * kStubBytes;
      if (!process.memory().write(stub, real_stub(stub, function))) {
        throw std::runtime_error("the vtable of " + name_ + " is unwritable");
      }
      function = stub;
    }
    guest.put_word(*block + i * 4, function);
  }
  vtable_ = *block;
  return vtable_;
}

} // namespace bl2::physics
