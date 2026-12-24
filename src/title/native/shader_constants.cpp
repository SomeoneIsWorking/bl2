#include "title/native/shader_constants.hpp"

#include "borderlands2_symbols.hpp"
#include "title/native/guest_function.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace bl2::title::native {
namespace {

namespace exe = symbols::borderlands2;

constexpr std::uint32_t kRegisterBytes = 16;

using Vector4 = std::array<float, 4>;
using Matrix = std::array<Vector4, 4>;

// One stage's constants in the device, and the range of registers the next draw sends.
struct Stage {
  std::uint32_t registers;
  std::uint32_t first_dirty;
  std::uint32_t last_dirty;
};

constexpr Stage kVertex{.registers = exe::D3D9Device_vertexConstants,
                        .first_dirty = exe::D3D9Device_firstDirtyVertexConstant,
                        .last_dirty = exe::D3D9Device_lastDirtyVertexConstant};
constexpr Stage kPixel{.registers = exe::D3D9Device_pixelConstants,
                       .first_dirty = exe::D3D9Device_firstDirtyPixelConstant,
                       .last_dirty = exe::D3D9Device_lastDirtyPixelConstant};

// The rest of the last register is cleared.
void set_constants(const Memory &memory, const Stage &stage, std::uint32_t device, const Constants &constants) {
  const auto [offset, bytes, values] = constants;
  const std::uint32_t first = offset / kRegisterBytes;
  std::uint8_t *const target = memory.at(device + stage.registers + first * kRegisterBytes);
  std::memcpy(target, values, bytes);
  if (const std::uint32_t rest = bytes % kRegisterBytes; rest != 0) {
    std::memset(target + bytes, 0, kRegisterBytes - rest);
  }
  const auto from = static_cast<std::int32_t>(first);
  // As the game counts them, which leaves out a last register that is not full.
  const std::int32_t to = from + std::max(static_cast<std::int32_t>(bytes / kRegisterBytes), 1) - 1;
  memory.store(device + stage.first_dirty, std::min(memory.load<std::int32_t>(device + stage.first_dirty), from));
  memory.store(device + stage.last_dirty, std::max(memory.load<std::int32_t>(device + stage.last_dirty), to));
}

// __thiscall (shader, buffer, offset, bytes, values, index)
int set_stage(X86pCpu *cpu, const Stage &stage) {
  Call call(*cpu);
  set_constants(call.memory,
                stage,
                call.object(),
                {.offset = call.arg(2), .bytes = call.arg(3), .values = call.memory.at(call.arg(4))});
  return call.returns(6);
}

// The constants of one mesh's draw, where its shader has them.
class MeshConstants {
public:
  explicit MeshConstants(const Call &call)
      : memory_(call.memory), places_(call.object()), device_(call.memory.word(exe::g_RenderDevice)) {}

  template <typename T> void set(std::uint32_t place, const T &value) const {
    const std::uint32_t bytes =
        std::min<std::uint32_t>(memory_.load<std::uint16_t>(places_ + place + sizeof(std::uint16_t)), sizeof value);
    if (bytes != 0) {
      set_constants(memory_,
                    kVertex,
                    device_,
                    {.offset = memory_.load<std::uint16_t>(places_ + place), .bytes = bytes, .values = &value});
    }
  }

private:
  const Memory &memory_;
  std::uint32_t places_;
  std::uint32_t device_;
};

bool turns_inside_out(const Matrix &m) {
  const float determinant = (m[1][1] * m[2][2] - m[1][2] * m[2][1]) * m[0][0] -
                            (m[0][1] * m[2][2] - m[0][2] * m[2][1]) * m[1][0] +
                            (m[0][1] * m[1][2] - m[0][2] * m[1][1]) * m[2][0];
  // As the game compares them: not a number counts as negative.
  return !(determinant >= 0.0F);
}

Matrix transposed(const Matrix &m) {
  Matrix result;
  for (std::size_t row = 0; row < m.size(); ++row) {
    for (std::size_t column = 0; column < m.size(); ++column) {
      result[column][row] = m[row][column];
    }
  }
  return result;
}

} // namespace

void set_vertex_constants(const Memory &memory, std::uint32_t device, const Constants &constants) {
  set_constants(memory, kVertex, device, constants);
}

void set_pixel_constants(const Memory &memory, std::uint32_t device, const Constants &constants) {
  set_constants(memory, kPixel, device, constants);
}

int d3d9_set_vertex_constants(X86pCpu *cpu) {
  return set_stage(cpu, kVertex);
}

int d3d9_set_pixel_constants(X86pCpu *cpu) {
  return set_stage(cpu, kPixel);
}

// __thiscall (shader, mesh element, view)
int local_vertex_factory_set_mesh(X86pCpu *cpu) {
  Call call(*cpu);
  const Memory &memory = call.memory;
  const std::uint32_t mesh = call.arg(1);
  const std::uint32_t device = memory.word(exe::g_RenderDevice);
  const bool shader_ready = (memory.load<std::uint8_t>(call.arg(0) + exe::Shader_flags) & 1U) != 0;
  if (!shader_ready || memory.word(memory.word(device) + exe::RenderDeviceMethods_setVertexConstants) !=
                           exe::D3D9Device_SetVertexConstants) {
    return kDeclined;
  }
  const MeshConstants constants(call);
  const auto to_world = memory.load<Matrix>(memory.word(mesh + exe::MeshElement_localToWorld));
  const auto to_local = memory.load<Matrix>(memory.word(mesh + exe::MeshElement_worldToLocal));

  const auto shift = memory.load<std::array<float, 3>>(call.arg(2) + exe::SceneView_shift);
  Matrix shifted = to_world;
  for (std::size_t i = 0; i < shift.size(); ++i) {
    shifted[3][i] = shift[i] + to_world[3][i];
  }
  shifted[3][3] = 0.0F + to_world[3][3];
  constants.set(exe::LocalVertexFactoryConstants_localToShiftedWorld, shifted);
  constants.set(exe::LocalVertexFactoryConstants_windingSign, turns_inside_out(to_world) ? -1.0F : 1.0F);
  constants.set(exe::LocalVertexFactoryConstants_worldToLocal, to_local);

  Vector4 scale{1.0F, 1.0F, 1.0F, 1.0F};
  Vector4 inverse = scale;
  constexpr std::uint8_t kHasDecalScale = 4;
  if ((memory.load<std::uint8_t>(mesh + exe::MeshElement_flags) & kHasDecalScale) != 0) {
    const auto decal = memory.load<std::array<float, 3>>(memory.word(mesh + exe::MeshElement_decalScale));
    for (std::size_t i = 0; i < decal.size(); ++i) {
      scale[i] = std::fabs(decal[i]);
      inverse[i] = 1.0F / scale[i];
    }
    constants.set(exe::LocalVertexFactoryConstants_decalScale, scale);
    constants.set(exe::LocalVertexFactoryConstants_inverseDecalScale, inverse);
    constants.set(exe::LocalVertexFactoryConstants_decalInverse, transposed(to_local));
    constants.set(exe::LocalVertexFactoryConstants_decalTransform, transposed(to_world));
  } else {
    constants.set(exe::LocalVertexFactoryConstants_decalScale, scale);
    constants.set(exe::LocalVertexFactoryConstants_inverseDecalScale, inverse);
    constants.set(exe::LocalVertexFactoryConstants_decalInverse, to_world);
    constants.set(exe::LocalVertexFactoryConstants_decalTransform, to_local);
  }
  return call.returns(3);
}

} // namespace bl2::title::native
