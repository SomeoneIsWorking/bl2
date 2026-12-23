#include "title/engine_objects.hpp"

#include <unordered_map>
#include <utility>

namespace bl2::title {
namespace {

// GNames, the TArray<FNameEntry*> (bl2-decomp docs/notes/engine-anchors.md); its data pointer comes first.
constexpr std::uint32_t kNames = 0x01a407f4;
// GObjects, the TArray<UObject*> (bl2-decomp docs/notes/engine-anchors.md): data pointer, then count.
constexpr std::uint32_t kObjects = 0x01a82bd0;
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

std::optional<LoadedObjects> loaded_objects(const win32guest::memory::AddressSpace &memory) {
  const std::optional<std::uint32_t> data = memory.read32(kObjects);
  const std::optional<std::uint32_t> count = memory.read32(kObjects + 4);
  if (!data || !count || *data == 0) {
    return std::nullopt;
  }
  LoadedObjects loaded{.count = *count, .worlds = {}};
  std::unordered_map<std::uint32_t, bool> class_is_world; // one name lookup per class
  for (std::uint32_t i = 0; i < *count; ++i) {
    const std::optional<std::uint32_t> object = memory.read32(*data + i * 4);
    if (!object || *object == 0) {
      continue;
    }
    const std::optional<std::uint32_t> type = memory.read32(*object + ue3::kObjectClass);
    if (!type || *type == 0) {
      continue;
    }
    const auto [known, added] = class_is_world.try_emplace(*type, false);
    if (added) {
      known->second = object_named(memory, *type, "World");
    }
    if (!known->second) {
      continue;
    }
    const std::optional<std::uint32_t> outer = memory.read32(*object + ue3::kObjectOuter);
    const std::optional<std::uint32_t> name =
        outer && *outer != 0 ? memory.read32(*outer + ue3::kObjectName) : std::nullopt;
    if (std::optional<std::string> package = name ? engine_name(memory, *name) : std::nullopt) {
      loaded.worlds.push_back(std::move(*package));
    }
  }
  return loaded;
}

} // namespace bl2::title
