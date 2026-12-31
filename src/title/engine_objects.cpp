#include "title/engine_objects.hpp"

#include <algorithm>
#include <cctype>
#include <unordered_map>
#include <utility>

namespace bl2::title {

std::optional<std::string> engine_name(const win32guest::memory::AddressSpace &memory, std::uint32_t index) {
  const std::optional<std::uint32_t> names = memory.read32(exe::g_Names);
  if (!names || *names == 0) {
    return std::nullopt;
  }
  const std::optional<std::uint32_t> entry = memory.read32(*names + index * 4);
  if (!entry || *entry == 0) {
    return std::nullopt;
  }
  return memory.read_string(*entry + exe::NameEntry_text);
}

// The table takes a name in capitals and in small letters for the same one.
std::uint32_t find_name(const win32guest::memory::AddressSpace &memory, std::string_view name) {
  const std::uint32_t count = memory.read32(exe::g_Names + 4).value_or(0);
  const auto same = [](unsigned char a, unsigned char b) {
    return std::tolower(a) == std::tolower(b);
  };
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::optional<std::string> entry = engine_name(memory, i);
    if (entry && std::ranges::equal(*entry, name, same)) {
      return i;
    }
  }
  return 0;
}

bool object_named(const win32guest::memory::AddressSpace &memory, std::uint32_t object, std::string_view name) {
  const std::optional<std::uint32_t> index = memory.read32(object + exe::UObject_name);
  if (!index) {
    return false;
  }
  const std::optional<std::string> text = engine_name(memory, *index);
  return text && *text == name;
}

std::uint32_t find_field(const win32guest::memory::AddressSpace &memory, std::uint32_t object, std::string_view name) {
  std::optional<std::uint32_t> type = memory.read32(object + exe::UObject_class);
  while (type && *type != 0) {
    std::optional<std::uint32_t> field = memory.read32(*type + exe::UStruct_children);
    while (field && *field != 0) {
      if (object_named(memory, *field, name)) {
        return *field;
      }
      field = memory.read32(*field + exe::UField_next);
    }
    type = memory.read32(*type + exe::UStruct_super);
  }
  return 0;
}

std::optional<LoadedObjects> loaded_objects(const win32guest::memory::AddressSpace &memory) {
  const std::optional<std::uint32_t> data = memory.read32(exe::g_Objects);
  const std::optional<std::uint32_t> count = memory.read32(exe::g_Objects + 4);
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
    const std::optional<std::uint32_t> type = memory.read32(*object + exe::UObject_class);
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
    const std::optional<std::uint32_t> outer = memory.read32(*object + exe::UObject_outer);
    const std::optional<std::uint32_t> name =
        outer && *outer != 0 ? memory.read32(*outer + exe::UObject_name) : std::nullopt;
    if (std::optional<std::string> package = name ? engine_name(memory, *name) : std::nullopt) {
      loaded.worlds.push_back(std::move(*package));
    }
  }
  return loaded;
}

std::uint32_t player_controller(const win32guest::memory::AddressSpace &memory, std::uint32_t player) {
  std::uint32_t object = memory.read32(exe::g_Engine).value_or(0);
  if (object == 0 || player >= memory.read32(object + exe::Engine_gamePlayers + 4).value_or(0)) {
    return 0;
  }
  for (const std::uint32_t field : {exe::Engine_gamePlayers, player * 4, exe::LocalPlayer_actor}) {
    object = object == 0 ? 0 : memory.read32(object + field).value_or(0);
  }
  return object;
}

std::uint32_t first_player_controller(const win32guest::memory::AddressSpace &memory) {
  return player_controller(memory, 0);
}

} // namespace bl2::title
