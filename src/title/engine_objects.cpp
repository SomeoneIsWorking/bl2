#include "title/engine_objects.hpp"

namespace bl2::title {
namespace {

// GNames, the TArray<FNameEntry*> (docs/RE/engine-anchors.md); its data pointer comes first.
constexpr std::uint32_t kNames = 0x01a407f4;
// FNameEntry's ANSI text follows its flags, index and hash link.
constexpr std::uint32_t kNameEntryText = 0x10;

} // namespace

std::optional<std::string> engine_name(const win32guest::memory::AddressSpace &memory, std::uint32_t index) {
  const std::optional<std::uint32_t> names = memory.read32(kNames);
  if (!names || *names == 0) {
    return std::nullopt;
  }
  const std::optional<std::uint32_t> entry = memory.read32(*names + index * 4);
  if (!entry || *entry == 0) {
    return std::nullopt;
  }
  return memory.read_string(*entry + kNameEntryText);
}

bool object_named(const win32guest::memory::AddressSpace &memory, std::uint32_t object, std::string_view name) {
  const std::optional<std::uint32_t> index = memory.read32(object + ue3::kObjectName);
  if (!index) {
    return false;
  }
  const std::optional<std::string> text = engine_name(memory, *index);
  return text && *text == name;
}

std::uint32_t
find_function(const win32guest::memory::AddressSpace &memory, std::uint32_t object, std::string_view name) {
  std::optional<std::uint32_t> type = memory.read32(object + ue3::kObjectClass);
  while (type && *type != 0) {
    std::optional<std::uint32_t> field = memory.read32(*type + ue3::kStructChildren);
    while (field && *field != 0) {
      if (object_named(memory, *field, name)) {
        return *field;
      }
      field = memory.read32(*field + ue3::kFieldNext);
    }
    type = memory.read32(*type + ue3::kStructSuper);
  }
  return 0;
}

} // namespace bl2::title
