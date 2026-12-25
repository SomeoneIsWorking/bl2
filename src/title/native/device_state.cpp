#include "title/native/device_state.hpp"

#include "borderlands2_symbols.hpp"
#include "title/native/guest_function.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>

namespace bl2::title::native {
namespace {

namespace exe = symbols::borderlands2;

// IDirect3DDevice9's methods as offsets in its table of functions.
enum Method : std::uint16_t {
  kTestCooperativeLevel = 0x0c,
  kSetRenderState = 0xe4,
  kSetTexture = 0x104,
  kSetSamplerState = 0x114,
  kSetScissorRect = 0x12c,
  kDrawIndexedPrimitive = 0x148,
  kSetVertexShaderConstantF = 0x178,
  kSetVertexShaderConstantI = 0x180,
  kSetVertexShaderConstantB = 0x188,
  kSetStreamSource = 0x190,
  kSetStreamSourceFreq = 0x198,
  kSetIndices = 0x1a0,
  kSetPixelShaderConstantF = 0x1b4,
  kSetPixelShaderConstantI = 0x1bc,
  kSetPixelShaderConstantB = 0x1c4,
};

// D3DSAMPLERSTATETYPE
enum SamplerState : std::uint8_t {
  kAddressU = 1,
  kAddressV = 2,
  kAddressW = 3,
  kBorderColor = 4,
  kMagFilter = 5,
  kMinFilter = 6,
  kMipFilter = 7,
  kMipMapLodBias = 8,
  kMaxMipLevel = 9,
  kSrgbTexture = 11,
};
constexpr std::uint32_t kLinearFilter = 2;
constexpr std::uint32_t kFirstVertexSampler = 0x101; // D3DVERTEXTEXTURESAMPLER0

// D3DRENDERSTATETYPE
enum RenderState : std::uint8_t {
  kFillMode = 8,
  kCullMode = 22,
  kScissorTestEnable = 174,
  kSlopeScaleDepthBias = 175,
  kDepthBias = 195,
};

struct VertexStream {
  std::uint32_t number;
  std::uint32_t buffer;
  std::uint32_t stride;
  bool by_instance;
  std::uint32_t instances;
};

// The game's device object and the Direct3D one behind it.
class Device {
public:
  explicit Device(Call &call) : Device(call, call.object()) {}
  Device(Call &call, std::uint32_t address)
      : call_(call), memory_(call.memory), address_(address),
        direct3d_(call.memory.word(address_ + exe::D3D9Device_direct3d)) {}

  // Nothing is drawn or set until the game has made a lost device anew.
  [[nodiscard]] bool lost() const {
    return field(exe::D3D9Device_isLost) != 0;
  }
  [[nodiscard]] std::uint32_t field(std::uint32_t offset) const {
    return memory_.word(address_ + offset);
  }
  // The states most draws set to what they are already.
  void set_render_state(std::uint32_t state, std::uint32_t value) const {
    if (device_states == nullptr || !device_states->render_is(direct3d_, state, value)) {
      (*this)(kSetRenderState, state, value);
    }
  }
  void set_sampler_state(std::uint32_t sampler, std::uint32_t state, std::uint32_t value) const {
    if (device_states == nullptr ||
        !device_states->sampler_is(direct3d_, {.sampler = sampler, .state = state}, value)) {
      (*this)(kSetSamplerState, sampler, state, value);
    }
  }
  void set_texture(std::uint32_t sampler, std::uint32_t texture) const {
    if (device_states == nullptr || !device_states->texture_is(direct3d_, {.sampler = sampler, .object = texture})) {
      (*this)(kSetTexture, sampler, texture);
    }
  }
  void clear_pixel_textures() const {
    constexpr std::uint32_t kPixelSamplers = 16;
    for (std::uint32_t sampler = 0; sampler < kPixelSamplers; ++sampler) {
      set_texture(sampler, 0);
    }
  }
  void clear_vertex_textures() const {
    constexpr std::uint32_t kVertexSamplers = 4;
    for (std::uint32_t sampler = 0; sampler < kVertexSamplers; ++sampler) {
      set_texture(kFirstVertexSampler + sampler, 0);
    }
  }
  void set_stream_frequency(std::uint32_t stream, std::uint32_t value) const {
    if (device_states == nullptr || !device_states->frequency_is(direct3d_, stream, value)) {
      (*this)(kSetStreamSourceFreq, stream, value);
    }
  }
  void set_field(std::uint32_t offset, std::uint32_t value) const {
    memory_.store(address_ + offset, value);
  }
  template <typename... Arguments> std::uint32_t operator()(Method method, Arguments... arguments) const {
    return call_.method(direct3d_, method, arguments...);
  }

  // One kind of a stage's constants, if some changed since the last draw.
  struct Constants {
    std::uint32_t first_dirty; // the last one's field follows it
    std::uint32_t registers;
    std::uint32_t register_bytes;
    std::uint32_t none; // first_dirty when there are none
    Method method;
  };
  void send(const Constants &constants) const {
    constexpr std::uint32_t kLast = sizeof(std::uint32_t);
    const auto first = std::bit_cast<std::int32_t>(field(constants.first_dirty));
    const auto last = std::bit_cast<std::int32_t>(field(constants.first_dirty + kLast));
    if (first > last) {
      return;
    }
    const auto from = static_cast<std::uint32_t>(first);
    (*this)(constants.method,
            from,
            address_ + constants.registers + from * constants.register_bytes,
            static_cast<std::uint32_t>(last - first) + 1);
    set_field(constants.first_dirty, constants.none);
    set_field(constants.first_dirty + kLast, std::numeric_limits<std::uint32_t>::max());
  }
  void send_vertex_constants() const {
    send({.first_dirty = exe::D3D9Device_firstDirtyVertexConstant,
          .registers = exe::D3D9Device_vertexConstants,
          .register_bytes = 16,
          .none = 256,
          .method = kSetVertexShaderConstantF});
    send({.first_dirty = exe::D3D9Device_firstDirtyVertexBool,
          .registers = exe::D3D9Device_vertexBools,
          .register_bytes = 4,
          .none = 16,
          .method = kSetVertexShaderConstantB});
    send({.first_dirty = exe::D3D9Device_firstDirtyVertexInteger,
          .registers = exe::D3D9Device_vertexIntegers,
          .register_bytes = 16,
          .none = 16,
          .method = kSetVertexShaderConstantI});
  }
  void send_pixel_constants() const {
    send({.first_dirty = exe::D3D9Device_firstDirtyPixelConstant,
          .registers = exe::D3D9Device_pixelConstants,
          .register_bytes = 16,
          .none = 224,
          .method = kSetPixelShaderConstantF});
    send({.first_dirty = exe::D3D9Device_firstDirtyPixelBool,
          .registers = exe::D3D9Device_pixelBools,
          .register_bytes = 4,
          .none = 16,
          .method = kSetPixelShaderConstantB});
    send({.first_dirty = exe::D3D9Device_firstDirtyPixelInteger,
          .registers = exe::D3D9Device_pixelIntegers,
          .register_bytes = 16,
          .none = 16,
          .method = kSetPixelShaderConstantI});
  }

private:
  Call &call_;
  const Memory &memory_;
  std::uint32_t address_;
  std::uint32_t direct3d_;
};

// The game passes its resources by an interface inside them, this far in.
constexpr std::uint32_t kSamplerStateInterface = 8;
constexpr std::uint32_t kTextureInterface = 12;
constexpr std::uint32_t kBufferInterface = 4;

std::uint32_t resource(std::uint32_t interface, std::uint32_t offset) {
  return interface == 0 ? 0 : interface - offset;
}

// CVTTSS2SI: what does not fit is the lowest number.
std::int32_t truncated(float value) {
  constexpr float kLimit = 2147483648.0F;
  return std::fabs(value) < kLimit ? static_cast<std::int32_t>(value) : std::numeric_limits<std::int32_t>::min();
}

// Drawing instances one by one is for a device without them, which this one never is: the game's own code does it.
bool sets_vertex_stream(const Memory &memory, const VertexStream &stream) {
  return memory.word(exe::g_HasInstancing) != 0 || !stream.by_instance;
}

void set_vertex_stream(Call &call, std::uint32_t device_address, const VertexStream &stream) {
  const Device device(call, device_address);
  if (device.lost()) {
    return;
  }
  constexpr std::uint32_t kIndexedData = 0x40000000; // D3DSTREAMSOURCE_INDEXEDDATA
  constexpr std::uint32_t kInstanceData = 0x80000000;
  std::uint32_t frequency = 1;
  if (call.memory.word(exe::g_HasInstancing) == 0) {
    device.set_field(exe::D3D9Device_instances, stream.instances);
  } else {
    device.set_field(exe::D3D9Device_instances, 1);
    if (stream.by_instance) {
      frequency = kInstanceData | 1U;
    } else if (stream.instances > 1) {
      frequency = kIndexedData | stream.instances;
    }
  }
  device(kSetStreamSource, stream.number, resource(stream.buffer, kBufferInterface), 0U, stream.stride);
  device.set_stream_frequency(stream.number, frequency);
}

} // namespace

void set_sampler(Call &call, std::uint32_t device_address, const Sampler &binding) {
  const Device device(call, device_address);
  if (device.lost()) {
    return;
  }
  const Memory &memory = call.memory;
  const std::uint32_t sampler = binding.sampler;
  const std::uint32_t state = resource(binding.state, kSamplerStateInterface);
  const std::uint32_t texture = resource(binding.texture, kTextureInterface);
  const float bias = binding.mip_bias;
  const auto set = [&](SamplerState which, std::uint32_t value) {
    device.set_sampler_state(sampler, which, value);
  };

  std::uint32_t min_filter = memory.word(state + exe::D3D9SamplerState_minFilter);
  std::uint32_t mip_filter = memory.word(state + exe::D3D9SamplerState_mipFilter);
  const std::uint32_t own_bias = memory.word(state + exe::D3D9SamplerState_mipBias);
  // A bias between two mips blends them.
  if (own_bias == 0 &&
      !(memory.load<float>(exe::g_MipBiasTolerance) > std::fabs(static_cast<float>(truncated(bias)) - bias))) {
    min_filter = kLinearFilter;
    mip_filter = kLinearFilter;
  }
  const bool srgb = (memory.word(exe::g_SrgbTextures) == 0 || memory.word(exe::g_SrgbTexturesToo) != 0) &&
                    (memory.load<std::uint8_t>(texture + exe::D3D9Texture_flags) & 1U) != 0;

  device.set_texture(sampler, memory.word(texture + exe::D3D9Texture_direct3d));
  set(kSrgbTexture, srgb ? 1 : 0);
  set(kMagFilter, memory.word(state + exe::D3D9SamplerState_magFilter));
  set(kMinFilter, binding.linear ? kLinearFilter : min_filter);
  set(kMipFilter, mip_filter);
  set(kAddressU, memory.word(state + exe::D3D9SamplerState_addressU));
  set(kAddressV, memory.word(state + exe::D3D9SamplerState_addressV));
  set(kAddressW, memory.word(state + exe::D3D9SamplerState_addressW));
  set(kMipMapLodBias, own_bias != 0 ? own_bias : std::bit_cast<std::uint32_t>(bias));
  set(kMaxMipLevel, 0.0F > binding.largest_mip ? 0 : std::bit_cast<std::uint32_t>(truncated(binding.largest_mip)));
  set(kBorderColor, memory.word(state + exe::D3D9SamplerState_borderColor));
}

void set_vertex_texture(Call &call, std::uint32_t device_address, const VertexTexture &binding) {
  constexpr std::uint32_t kPointFilter = 1;
  const Device device(call, device_address);
  const std::uint32_t sampler = kFirstVertexSampler + binding.number;
  device.set_texture(sampler,
                     call.memory.word(resource(binding.texture, kTextureInterface) + exe::D3D9Texture_direct3d));
  for (const SamplerState filter : {kMinFilter, kMagFilter, kMipFilter}) {
    device.set_sampler_state(sampler, filter, kPointFilter);
  }
}

// __thiscall (shader, sampler, uniform, state, texture, mip bias, largest mip, smallest mip, linear minification)
int d3d9_set_sampler(X86pCpu *cpu) {
  Call call(*cpu);
  set_sampler(call,
              call.object(),
              {.sampler = call.arg(1),
               .state = call.arg(3),
               .texture = call.arg(4),
               .mip_bias = call.float_arg(5),
               .largest_mip = call.float_arg(6),
               .linear = call.arg(8) != 0});
  return call.returns(9);
}

// __thiscall (stream, vertex buffer, stride, by instance, vertices an instance, instances)
int d3d9_set_vertex_stream(X86pCpu *cpu) {
  Call call(*cpu);
  const VertexStream stream{.number = call.arg(0),
                            .buffer = call.arg(1),
                            .stride = call.arg(2),
                            .by_instance = call.arg(3) != 0,
                            .instances = call.arg(5)};
  if (!sets_vertex_stream(call.memory, stream)) {
    return kDeclined;
  }
  set_vertex_stream(call, call.object(), stream);
  return call.returns(6);
}

// __thiscall ()
int vertex_factory_set_streams(X86pCpu *cpu) {
  Call call(*cpu);
  const Memory &memory = call.memory;
  const std::uint32_t factory = call.object();
  const std::uint32_t device = memory.word(exe::g_RenderDevice);
  if (memory.word(memory.word(device) + exe::RenderDeviceMethods_setVertexStream) != exe::D3D9Device_SetVertexStream) {
    return kDeclined;
  }
  const std::uint32_t count = memory.word(factory + exe::VertexFactory_streamCount);
  const auto stream = [&](std::uint32_t number) {
    const std::uint32_t entry = factory + exe::VertexFactory_streams + number * exe::VertexFactoryStream_size;
    return VertexStream{
        .number = number,
        .buffer = memory.word(memory.word(entry + exe::VertexFactoryStream_buffer) + exe::VertexBuffer_resource),
        .stride = memory.word(entry + exe::VertexFactoryStream_stride),
        .by_instance = memory.word(entry + exe::VertexFactoryStream_byInstance) != 0,
        .instances = memory.word(factory + exe::VertexFactory_instances)};
  };
  for (std::uint32_t i = 0; i < count; ++i) {
    if (!sets_vertex_stream(memory, stream(i))) {
      return kDeclined;
    }
  }
  for (std::uint32_t i = 0; i < count; ++i) {
    set_vertex_stream(call, device, stream(i));
  }
  return call.returns();
}

// __thiscall (enable, left, top, right, bottom)
int d3d9_set_scissor(X86pCpu *cpu) {
  constexpr std::uint32_t kArguments = 5;
  Call call(*cpu);
  const Device device(call);
  if (device.lost()) {
    return call.returns(kArguments);
  }
  const std::uint32_t enable = call.memory.word(exe::g_NoScissor) != 0 ? 0 : call.arg(0);
  if (enable != 0) {
    // The four arguments are a RECT as they stand.
    device(kSetScissorRect, call.arg_address(1));
  }
  device.set_render_state(kScissorTestEnable, enable);
  return call.returns(kArguments);
}

// __thiscall (fill mode, cull mode, depth bias, depth bias by slope)
int d3d9_set_raster_state(X86pCpu *cpu) {
  Call call(*cpu);
  const Device device(call);
  const Memory &memory = call.memory;
  const std::uint32_t state = call.arg(0);
  const auto set = [&](RenderState which, std::uint32_t value) {
    device.set_render_state(which, value);
  };
  const std::uint32_t fill = memory.word(state + exe::RasterState_fillMode);
  const std::uint32_t cull = memory.word(state + exe::RasterState_cullMode);
  const auto bias = [&](std::uint32_t offset, std::uint32_t added) {
    return std::bit_cast<std::uint32_t>(memory.load<float>(state + offset) + memory.load<float>(added));
  };
  set(kFillMode, fill < 2 ? fill + 1 : 3);
  set(kCullMode, cull == 1 || cull == 2 ? cull + 1 : 1);
  set(kDepthBias, bias(exe::RasterState_depthBias, exe::g_AddedDepthBias));
  set(kSlopeScaleDepthBias, bias(exe::RasterState_slopeDepthBias, exe::g_AddedSlopeDepthBias));
  return call.returns(1);
}

namespace {

// A render state and the word of the game's state object it is set to.
struct StateWord {
  std::uint8_t state; // D3DRENDERSTATETYPE
  std::uint8_t word;
};

// __thiscall (state object)
template <std::size_t kCount> int set_states(X86pCpu *cpu, const std::array<StateWord, kCount> &states) {
  Call call(*cpu);
  const Device device(call);
  if (device.lost()) {
    return call.returns(1);
  }
  const std::uint32_t object = call.arg(0);
  if (object == 0) {
    return kDeclined;
  }
  for (const StateWord &state : states) {
    device.set_render_state(state.state, call.memory.word(object + state.word * std::uint32_t{4}));
  }
  return call.returns(1);
}

} // namespace

// __thiscall ()
int d3d9_clear_pixel_textures(X86pCpu *cpu) {
  Call call(*cpu);
  Device(call).clear_pixel_textures();
  return call.returns();
}

// __thiscall ()
int d3d9_clear_vertex_textures(X86pCpu *cpu) {
  Call call(*cpu);
  Device(call).clear_vertex_textures();
  return call.returns();
}

int d3d9_set_targets_clears_textures(X86pCpu *cpu) {
  Call call(*cpu);
  const Device device(call, cpu->reg[kX86pEsi]);
  device.clear_pixel_textures();
  device.clear_vertex_textures();
  return call.returns();
}

std::vector<Patch> device_state_patches() {
  constexpr std::uint32_t kLoops = exe::D3D9Device_SetTargets + 0x47;
  constexpr std::uint32_t kAfterLoops = exe::D3D9Device_SetTargets + 0x89;
  // The loops themselves stay as they are: call; jmp short
  static constexpr auto kCode =
      joined(transfer(kCallOpcode, {.from = kLoops, .to = kSetTargetsClearsTextures}),
             std::array<std::uint8_t, 2>{0xeb, static_cast<std::uint8_t>(kAfterLoops - (kLoops + 7))});
  return {{kLoops, kCode}};
}

int d3d9_set_depth_state(X86pCpu *cpu) {
  // enable, write enable, comparison
  return set_states(cpu, std::to_array<StateWord>({{7, 0}, {14, 1}, {23, 2}}));
}

int d3d9_set_stencil_state(X86pCpu *cpu) {
  // enable, one side's comparison, fail, depth fail and pass; two-sided and the other side's; the masks and reference
  return set_states(cpu,
                    std::to_array<StateWord>({{52, 0},
                                              {56, 2},
                                              {53, 3},
                                              {54, 4},
                                              {55, 5},
                                              {185, 1},
                                              {189, 6},
                                              {186, 7},
                                              {187, 8},
                                              {188, 9},
                                              {58, 10},
                                              {59, 11},
                                              {57, 12}}));
}

int d3d9_set_blend_state(X86pCpu *cpu) {
  // blending, its operation and factors; the same for alpha; the alpha test; the blend factor
  return set_states(cpu,
                    std::to_array<StateWord>({{27, 0},
                                              {171, 1},
                                              {19, 2},
                                              {20, 3},
                                              {206, 4},
                                              {209, 5},
                                              {207, 6},
                                              {208, 7},
                                              {15, 8},
                                              {25, 9},
                                              {24, 10},
                                              {193, 11}}));
}

// __thiscall ()
int d3d9_send_vertex_constants(X86pCpu *cpu) {
  Call call(*cpu);
  Device(call).send_vertex_constants();
  return call.returns();
}

// __thiscall ()
int d3d9_send_pixel_constants(X86pCpu *cpu) {
  Call call(*cpu);
  Device(call).send_pixel_constants();
  return call.returns();
}

// __thiscall (index buffer, primitive type, base vertex, first vertex, vertices, first index, primitives)
int d3d9_draw_indexed(X86pCpu *cpu) {
  constexpr std::uint32_t kArguments = 7;
  constexpr std::array<std::uint32_t, 3> kPrimitives{4, 5, 2}; // D3DPT_TRIANGLELIST, _TRIANGLESTRIP, _LINELIST
  Call call(*cpu);
  const Device device(call);
  if (device.lost()) {
    return call.returns(kArguments);
  }
  const std::uint32_t type = call.arg(1);
  const bool repeats =
      device.field(exe::D3D9Device_instances) > 1 && device.field(exe::D3D9Device_instanceStreams) != 0;
  if (type >= kPrimitives.size() || repeats) {
    return kDeclined;
  }
  if (call.memory.word(exe::g_ChecksForLostDevice) != 0 && device(kTestCooperativeLevel) != 0) {
    device.set_field(exe::D3D9Device_isLost, 1);
    return call.returns(kArguments);
  }
  device(kSetIndices, resource(call.arg(0), kBufferInterface));
  if (call.arg(6) != 0) {
    device.send_vertex_constants();
    device.send_pixel_constants();
    device(
        kDrawIndexedPrimitive, kPrimitives.at(type), call.arg(2), call.arg(3), call.arg(4), call.arg(5), call.arg(6));
  }
  return call.returns(kArguments);
}

// __thiscall (primitive type, first vertex, vertices, primitives, indices, bytes of an index, vertex data, stride)
int d3d9_draw_indexed_from_memory(X86pCpu *cpu) {
  constexpr std::uint32_t kTriangleList = 0;
  constexpr std::uint32_t kIndices = 6;
  Call call(*cpu);
  const Device device(call);
  const bool rectangle =
      call.arg(0) == kTriangleList && call.arg(1) == 0 && call.arg(3) == 2 && call.arg(5) == sizeof(std::uint16_t);
  if (before_rectangle && rectangle && !device.lost()) {
    device.send_vertex_constants(); // they place the rectangle; the game then has none left to send
    const std::uint32_t stride = call.arg(7);
    before_rectangle({.direct3d = device.field(exe::D3D9Device_direct3d),
                      .vertices = {call.memory.at(call.arg(6)), std::size_t{call.arg(2)} * stride},
                      .stride = stride,
                      .indices = {call.memory.at(call.arg(4)), kIndices * sizeof(std::uint16_t)}});
  }
  return kDeclined;
}

} // namespace bl2::title::native
