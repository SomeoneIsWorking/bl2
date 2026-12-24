#include "title/native/material_lookups.hpp"

#include "borderlands2_symbols.hpp"
#include "title/native/guest_function.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace bl2::title::native {
namespace {

namespace exe = symbols::borderlands2;

// The game logs a number past the last of its 98 features.
constexpr std::uint32_t kFeatures = 98;
constexpr std::uint32_t kWordBits = 64;
using Features = std::array<std::uint64_t, 2>;

// One kind of parameter: where a proxy keeps them, and which of its virtual functions finds one.
struct Kind {
  std::uint32_t array;
  std::uint32_t entry_size;
  std::uint32_t method;
  std::uint32_t function;          // a material instance's
  std::uint32_t material_function; // a plain material's, where the parents end
};

enum class Search : std::uint8_t { kFound, kMissing, kOther };

struct Result {
  Search search;
  std::uint32_t entry;
};

// The colour of selected things, which a plain material has.
constexpr std::uint64_t kSelectionColor = 0x34d;

// Whether a plain material has none of the parameters, as all do whose shaders are compiled; else the engine's default
// material answers.
bool material_has_none(const Memory &memory, std::uint32_t proxy) {
  const std::uint32_t material = memory.word(proxy + exe::MaterialProxy_material);
  if (memory.word(memory.word(material) + exe::MaterialMethods_resource) != exe::Material_GetResource) {
    return false;
  }
  const std::uint32_t resource =
      memory.word(material + exe::Material_resources + memory.word(exe::g_MaterialQuality) * 4);
  return resource != 0 && memory.word(resource + exe::MaterialResource_shaders) != 0;
}

// The entry named `name` in `proxy` or the nearest parent that has one `accepts` takes; kOther when the game must look.
template <typename Accepts>
Result find(const Memory &memory, std::uint32_t proxy, std::uint64_t name, const Kind &kind, Accepts accepts) {
  for (;;) {
    const std::uint32_t function = memory.word(memory.word(proxy) + kind.method);
    if (function == kind.material_function && name != kSelectionColor && material_has_none(memory, proxy)) {
      return {Search::kMissing, 0};
    }
    if (function != kind.function) {
      return {Search::kOther, 0};
    }
    const auto count = memory.load<std::int32_t>(proxy + kind.array + exe::Array_count);
    std::uint32_t entry = memory.word(proxy + kind.array + exe::Array_data);
    for (std::int32_t i = 0; i < count; ++i, entry += kind.entry_size) {
      if (memory.load<std::uint64_t>(entry) == name) {
        if (accepts(entry)) {
          return {Search::kFound, entry};
        }
        break;
      }
    }
    const std::uint32_t parent = memory.word(proxy + exe::MaterialInstanceProxy_parent);
    if (parent == 0) {
      return {Search::kMissing, 0};
    }
    const std::uint32_t choose = memory.word(memory.word(parent) + exe::MaterialMethods_chooseProxy);
    std::uint32_t proxies = 0;
    if (choose == exe::MaterialInstance_ChooseProxy) {
      proxies = parent + exe::MaterialInstance_proxies;
    } else if (choose == exe::Material_ChooseProxy) {
      proxies = parent + exe::Material_proxies;
    } else {
      return {Search::kOther, 0};
    }
    std::uint32_t chosen = 0;
    if (memory.word(proxy + exe::MaterialInstanceProxy_selected) != 0) {
      chosen = 1;
    } else if (memory.word(proxy + exe::MaterialInstanceProxy_hovered) != 0) {
      chosen = 2;
    }
    proxy = memory.word(proxies + chosen * 4);
  }
}

// __thiscall (name, name's number, value, context); `read` gives the value of the found entry.
template <typename Accepts, typename Read>
int find_parameter(X86pCpu *cpu, const Kind &kind, Accepts accepts, Read read) {
  Call call(*cpu);
  const std::uint64_t name = call.arg(0) | std::uint64_t{call.arg(1)} << 32U;
  const Result result = find(call.memory, call.object(), name, kind, [&](std::uint32_t entry) {
    return accepts(call.memory, entry);
  });
  if (result.search == Search::kOther) {
    return kDeclined;
  }
  if (result.search == Search::kFound) {
    call.memory.store(call.arg(2), read(call.memory, result.entry));
  }
  return call.result(result.search == Search::kFound ? 1 : 0).returns(4);
}

bool always(const Memory & /*memory*/, std::uint32_t /*entry*/) {
  return true;
}

} // namespace

// __cdecl (result, features, feature): the features, all but one cleared; returns `result`
int material_uses_only_bit(X86pCpu *cpu) {
  Call call(*cpu);
  const std::uint32_t feature = call.arg(2);
  if (feature >= kFeatures) {
    return kDeclined;
  }
  const auto features = call.memory.load<Features>(call.arg(1));
  Features only{};
  only.at(feature / kWordBits) = features.at(feature / kWordBits) & (std::uint64_t{1} << feature % kWordBits);
  call.memory.store(call.arg(0), only);
  return call.result(call.arg(0)).returns();
}

// __cdecl (result, features, features): those in both; returns `result`
int material_uses_both(X86pCpu *cpu) {
  Call call(*cpu);
  auto both = call.memory.load<Features>(call.arg(1));
  const auto others = call.memory.load<Features>(call.arg(2));
  for (std::size_t i = 0; i < both.size(); ++i) {
    both.at(i) &= others.at(i);
  }
  call.memory.store(call.arg(0), both);
  return call.result(call.arg(0)).returns();
}

// __thiscall (feature, bool); returns the features' address
int material_uses_set_bit(X86pCpu *cpu) {
  Call call(*cpu);
  const std::uint32_t feature = call.arg(0);
  if (feature >= kFeatures) {
    return kDeclined;
  }
  const std::uint32_t address = call.object() + feature / kWordBits * static_cast<std::uint32_t>(sizeof(std::uint64_t));
  const std::uint64_t bit = std::uint64_t{1} << feature % kWordBits;
  const auto word = call.memory.load<std::uint64_t>(address);
  const bool set = (call.arg(1) & 0xffU) != 0;
  call.memory.store(address, set ? word | bit : word & ~bit);
  return call.result(call.object()).returns(2);
}

int material_instance_find_vector(X86pCpu *cpu) {
  return find_parameter(cpu,
                        {.array = exe::MaterialInstanceProxy_vectors,
                         .entry_size = exe::MaterialVector_size,
                         .method = exe::MaterialProxyMethods_findVector,
                         .function = exe::MaterialInstanceProxy_FindVector,
                         .material_function = exe::MaterialProxy_FindVector},
                        always,
                        [](const Memory &memory, std::uint32_t entry) {
                          return memory.load<std::array<std::uint32_t, 4>>(entry + exe::MaterialVector_value);
                        });
}

int material_instance_find_scalar(X86pCpu *cpu) {
  return find_parameter(cpu,
                        {.array = exe::MaterialInstanceProxy_scalars,
                         .entry_size = exe::MaterialScalar_size,
                         .method = exe::MaterialProxyMethods_findScalar,
                         .function = exe::MaterialInstanceProxy_FindScalar,
                         .material_function = exe::MaterialProxy_FindScalar},
                        always,
                        [](const Memory &memory, std::uint32_t entry) {
                          return memory.word(entry + exe::MaterialScalar_value);
                        });
}

// One that names no texture leaves the choice to the parent.
int material_instance_find_texture(X86pCpu *cpu) {
  return find_parameter(
      cpu,
      {.array = exe::MaterialInstanceProxy_textures,
       .entry_size = exe::MaterialTexture_size,
       .method = exe::MaterialProxyMethods_findTexture,
       .function = exe::MaterialInstanceProxy_FindTexture,
       .material_function = exe::MaterialProxy_FindTexture},
      [](const Memory &memory, std::uint32_t entry) {
        return memory.word(entry + exe::MaterialTexture_value) != 0;
      },
      [](const Memory &memory, std::uint32_t entry) {
        const std::uint32_t texture = memory.word(entry + exe::MaterialTexture_value);
        return memory.word(texture + exe::Texture_resource);
      });
}

} // namespace bl2::title::native
