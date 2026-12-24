#include "title/native/material_constants.hpp"

#include "borderlands2_symbols.hpp"
#include "title/native/device_state.hpp"
#include "title/native/guest_function.hpp"
#include "title/native/shader_constants.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>

namespace bl2::title::native {
namespace {

namespace exe = symbols::borderlands2;

using Vector4 = std::array<float, 4>;

// What differs between the two shader stages.
struct Stage {
  void (*set)(const Memory &memory, std::uint32_t device, const Constants &constants);
  bool samples; // its textures have samplers of their own
};

// A constant's place in a shader: a byte offset and a size, 16 bits each.
struct Place {
  std::uint16_t offset;
  std::uint16_t bytes;
};

// The mip bias of a texture whose mips are fading in or out.
float faded_mip_bias(const Memory &memory, std::uint32_t texture) {
  const auto field = [&](std::uint32_t offset) {
    return memory.load<float>(texture + offset);
  };
  const float time = memory.load<float>(exe::g_DrawingTime) - field(exe::TextureResource_fadeStart);
  const float progress = field(exe::TextureResource_fadeRate) * time;
  const float bias = field(exe::TextureResource_mipBias) -
                     field(exe::TextureResource_fadeAmount) * (1.0F >= progress ? progress : 1.0F);
  return memory.load<float>(exe::g_MipFade) >= 0.0F ? bias : 0.0F;
}

// The rest of the game's function once the values are up to date. Its own variables: EBX its object, and above EBP the
// shader, the material's expressions, the context and the values.
int set_material(X86pCpu *cpu, const Stage &stage) {
  constexpr std::uint32_t kContext = 0x10;
  constexpr std::uint32_t kValues = 0x14;
  Call call(*cpu);
  const Memory &memory = call.memory;
  const std::uint32_t object = cpu->reg[kX86pEbx];
  const std::uint32_t frame = cpu->reg[kX86pEbp];
  const std::uint32_t context = memory.word(frame + kContext);
  const std::uint32_t values = memory.word(frame + kValues);
  const std::uint32_t view = memory.word(context + exe::MaterialContext_view);
  const std::uint32_t device = memory.word(exe::g_RenderDevice);
  const std::uint32_t texture_count = memory.word(object + exe::MaterialConstants_textures + exe::Array_count);

  const auto set = [&](const Place &place, const void *from) {
    const std::uint32_t bytes = std::min<std::uint32_t>(place.bytes, sizeof(Vector4));
    if (bytes != 0) {
      stage.set(memory, device, {.offset = place.offset, .bytes = bytes, .values = from});
    }
  };
  // Each entry names a value and its place.
  const auto set_all = [&](std::uint32_t entries, std::uint32_t from) {
    const std::uint32_t data = memory.word(object + entries + exe::Array_data);
    const std::uint32_t count = memory.word(object + entries + exe::Array_count);
    const std::uint32_t vectors = memory.word(values + from + exe::Array_data);
    for (std::uint32_t entry = data; entry != data + count * exe::MaterialConstant_size;
         entry += exe::MaterialConstant_size) {
      const std::uint32_t value = memory.word(entry + exe::MaterialConstant_value);
      set(memory.load<Place>(entry + exe::MaterialConstant_offset),
          memory.at(vectors + value * static_cast<std::uint32_t>(sizeof(Vector4))));
    }
  };
  set_all(exe::MaterialConstants_scalars, exe::MaterialValues_scalars);
  set_all(exe::MaterialConstants_vectors, exe::MaterialValues_vectors);

  const std::uint32_t entries = memory.word(object + exe::MaterialConstants_textures + exe::Array_data);
  const std::uint32_t textures = memory.word(values + exe::MaterialValues_textures + exe::Array_data);
  for (std::uint32_t i = 0; i < texture_count; ++i) {
    const std::uint32_t entry = entries + i * exe::MaterialConstant_size;
    const auto place = memory.load<Place>(entry + exe::MaterialConstant_offset); // a sampler's number and count
    if (place.bytes == 0) {
      continue;
    }
    const std::uint32_t texture = memory.word(textures + memory.word(entry + exe::MaterialConstant_value) * 4);
    const float mip_bias = faded_mip_bias(memory, texture);
    memory.store(texture + exe::TextureResource_lastUsed, memory.load<double>(exe::g_Now));
    const std::uint32_t bound = memory.word(texture + exe::TextureResource_texture);
    if (!stage.samples) {
      set_vertex_texture(call, device, {.number = 0, .texture = bound}); // whatever the place says
      continue;
    }
    set_sampler(call,
                device,
                {.sampler = place.offset,
                 .state = memory.word(texture + exe::TextureResource_samplerState),
                 .texture = bound,
                 .mip_bias = mip_bias,
                 .largest_mip = -1.0F,
                 .linear = memory.word(context + exe::MaterialContext_linear) != 0});
  }

  set(memory.load<Place>(object + exe::MaterialConstants_viewOrigin), memory.at(view + exe::SceneView_origin));
  set(memory.load<Place>(object + exe::MaterialConstants_viewVectorA), memory.at(view + exe::SceneView_vectorA));
  auto vector = memory.load<Vector4>(view + exe::SceneView_vectorB);
  const auto smallest = memory.load<float>(exe::k_SmallestViewVectorB);
  if (smallest > vector[3]) {
    vector[3] = smallest;
  }
  set(memory.load<Place>(object + exe::MaterialConstants_viewVectorB), &vector);
  return call.returns();
}

// call the native part; jmp to where the function lets its variables go
constexpr auto call_and_leave(std::uint32_t at, std::uint32_t native, std::uint32_t end) {
  return joined(transfer(kCallOpcode, {.from = at, .to = native}), transfer(kJumpOpcode, {.from = at + 5, .to = end}));
}

constexpr std::uint32_t kPixelAt = exe::MaterialPixelConstants_Set + 0x91;
constexpr std::uint32_t kVertexAt = exe::MaterialVertexConstants_Set + 0x91;
constexpr auto kPixelCode = call_and_leave(kPixelAt, kMaterialPixelConstants, exe::MaterialPixelConstants_Set + 0x4ad);
constexpr auto kVertexCode =
    call_and_leave(kVertexAt, kMaterialVertexConstants, exe::MaterialVertexConstants_Set + 0x4ad);
constexpr std::array kPatches{Patch{kPixelAt, kPixelCode}, Patch{kVertexAt, kVertexCode}};

} // namespace

int material_pixel_constants_set(X86pCpu *cpu) {
  return set_material(cpu, {.set = set_pixel_constants, .samples = true});
}

int material_vertex_constants_set(X86pCpu *cpu) {
  return set_material(cpu, {.set = set_vertex_constants, .samples = false});
}

std::span<const Patch> material_constants_patches() {
  return kPatches;
}

} // namespace bl2::title::native
