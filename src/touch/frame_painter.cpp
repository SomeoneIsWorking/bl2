#include "touch/frame_painter.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <utility>
#include <vector>

namespace bl2::touch {
namespace {

// Programs of the port's own, in Direct3D 9's token form (shader model 3), as the game's are. A phone's driver (Adreno
// 722) fails to compile DXVK's fixed-function pipeline, so what was drawn with that never showed (issue 0031).
//
//   vs_3_0: dcl_position v0; dcl_color v1; dcl_texcoord v2; dcl_position o0; dcl_color o1; dcl_texcoord o2.xy
//           mad o0, v0, c0, c1; mov o1, v1; mov o2.xy, v2
constexpr auto kVertexProgram = std::to_array<DWORD>({
    0xFFFE0300,                                                 // vs_3_0
    0x0200001F, 0x80000000, 0x900F0000,                         // dcl_position v0
    0x0200001F, 0x8000000A, 0x900F0001,                         // dcl_color v1
    0x0200001F, 0x80000005, 0x900F0002,                         // dcl_texcoord v2
    0x0200001F, 0x80000000, 0xE00F0000,                         // dcl_position o0
    0x0200001F, 0x8000000A, 0xE00F0001,                         // dcl_color o1
    0x0200001F, 0x80000005, 0xE0030002,                         // dcl_texcoord o2.xy
    0x04000004, 0xE00F0000, 0x90E40000, 0xA0E40000, 0xA0E40001, // mad o0, v0, c0, c1
    0x02000001, 0xE00F0001, 0x90E40001,                         // mov o1, v1
    0x02000001, 0xE0030002, 0x90E40002,                         // mov o2.xy, v2
    0x0000FFFF,                                                 // end
});
//   ps_3_0: texld r0, v1, s0; mul oC0, r0, v0
constexpr auto kPixelProgram = std::to_array<DWORD>({
    0xFFFF0300,                                     // ps_3_0
    0x0200001F, 0x8000000A, 0x900F0000,             // dcl_color v0
    0x0200001F, 0x80000005, 0x90030001,             // dcl_texcoord v1.xy
    0x0200001F, 0x90000000, 0xA00F0800,             // dcl_2d s0
    0x03000042, 0x800F0000, 0x90E40001, 0xA0E40800, // texld r0, v1, s0
    0x03000005, 0x800F0800, 0x80E40000, 0x90E40000, // mul oC0, r0, v0
    0x0000FFFF,                                     // end
});

constexpr DWORD kVertexFormat = D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1;
struct FrameVertex {
  float x; // pixels
  float y;
  float z;
  D3DCOLOR color;
  float u;
  float v;
};

constexpr DWORD kAllButAlpha = D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE;

BYTE channel(float value) {
  constexpr float kFull = 255.0F;
  return static_cast<BYTE>(std::lround(std::clamp(value, 0.0F, 1.0F) * kFull));
}

} // namespace

FramePainter::FramePainter(IDirect3DDevice9 &device) : device_(device) {}

bool FramePainter::make_programs() {
  if (vertex_program_ && pixel_program_ && white_ != 0) {
    return true;
  }
  IDirect3DVertexShader9 *vertex = nullptr;
  IDirect3DPixelShader9 *pixel = nullptr;
  if (FAILED(device_.CreateVertexShader(kVertexProgram.data(), &vertex))) {
    return false;
  }
  vertex_program_.reset(vertex);
  if (FAILED(device_.CreatePixelShader(kPixelProgram.data(), &pixel))) {
    return false;
  }
  pixel_program_.reset(pixel);
  constexpr std::array<std::uint8_t, 4> kWhite{0xFF, 0xFF, 0xFF, 0xFF};
  white_ = upload(kWhite, 1);
  return white_ != 0;
}

bool FramePainter::begin(IDirect3DSurface9 &back_buffer) {
  D3DSURFACE_DESC size;
  if (!make_programs() || FAILED(back_buffer.GetDesc(&size))) {
    if (!std::exchange(refused_, true)) {
      lucent::warn("touch", "the device refuses the programs that draw over the frame");
    }
    return false;
  }
  if (!game_state_) {
    IDirect3DStateBlock9 *made = nullptr;
    if (FAILED(device_.CreateStateBlock(D3DSBT_ALL, &made))) {
      return false;
    }
    game_state_.reset(made);
  } else if (FAILED(game_state_->Capture())) {
    return false;
  }
  // A state block holds neither of these. The game may have no depth buffer set.
  IDirect3DSurface9 *surface = nullptr;
  if (FAILED(device_.GetRenderTarget(0, &surface))) {
    return false;
  }
  game_target_.reset(surface);
  surface = nullptr;
  if (SUCCEEDED(device_.GetDepthStencilSurface(&surface))) {
    game_depth_.reset(surface);
  }
  device_.SetDepthStencilSurface(nullptr);
  device_.SetRenderTarget(0, &back_buffer);
  device_.BeginScene();
  set_states();
  const auto width = static_cast<float>(size.Width);
  const auto height = static_cast<float>(size.Height);
  // Pixels to clip space: c0 scales, c1 moves.
  const std::array<float, 8> to_clip{2 / width, -2 / height, 0, 0, -1, 1, 0, 1};
  device_.SetVertexShaderConstantF(0, to_clip.data(), 2);
  make_opaque(width, height);
  return true;
}

// The game leaves any alpha at all in its frame. Android blends the app's picture by it as soon as something else is
// on the screen, the volume bar for one, and the frame turned black.
void FramePainter::make_opaque(float width, float height) {
  constexpr D3DCOLOR kOpaque = 0xFFFFFFFF;
  const std::array<FrameVertex, 3> corners{{
      {.x = 0, .y = 0, .z = 0, .color = kOpaque, .u = 0, .v = 0},
      {.x = 2 * width, .y = 0, .z = 0, .color = kOpaque, .u = 0, .v = 0},
      {.x = 0, .y = 2 * height, .z = 0, .color = kOpaque, .u = 0, .v = 0},
  }};
  device_.SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
  device_.SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_ALPHA);
  device_.SetTexture(0, images_.at(white_).get());
  device_.DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, corners.data(), sizeof(FrameVertex));
  device_.SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
  device_.SetRenderState(D3DRS_COLORWRITEENABLE, kAllButAlpha);
}

void FramePainter::end() {
  device_.EndScene();
  device_.SetRenderTarget(0, game_target_.get());
  device_.SetDepthStencilSurface(game_depth_.get());
  game_target_.reset();
  game_depth_.reset();
  game_state_->Apply(); // after the target, which sets the viewport
}

void FramePainter::device_resets() {
  game_state_.reset();
}

void FramePainter::set_states() {
  constexpr auto kStates = std::to_array<std::pair<D3DRENDERSTATETYPE, DWORD>>({
      {D3DRS_ZENABLE, D3DZB_FALSE},
      {D3DRS_ZWRITEENABLE, FALSE},
      {D3DRS_STENCILENABLE, FALSE},
      {D3DRS_ALPHATESTENABLE, FALSE},
      {D3DRS_ALPHABLENDENABLE, TRUE},
      {D3DRS_SEPARATEALPHABLENDENABLE, FALSE},
      {D3DRS_BLENDOP, D3DBLENDOP_ADD},
      {D3DRS_SRCBLEND, D3DBLEND_SRCALPHA},
      {D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA},
      {D3DRS_COLORWRITEENABLE, kAllButAlpha},
      {D3DRS_SRGBWRITEENABLE, FALSE},
      {D3DRS_SCISSORTESTENABLE, FALSE},
      {D3DRS_CLIPPLANEENABLE, 0},
      {D3DRS_CULLMODE, D3DCULL_NONE},
      {D3DRS_FILLMODE, D3DFILL_SOLID},
      {D3DRS_FOGENABLE, FALSE},
  });
  for (const auto &[state, value] : kStates) {
    device_.SetRenderState(state, value);
  }
  constexpr auto kSampling = std::to_array<std::pair<D3DSAMPLERSTATETYPE, DWORD>>({
      {D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP},
      {D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP},
      {D3DSAMP_MINFILTER, D3DTEXF_LINEAR},
      {D3DSAMP_MAGFILTER, D3DTEXF_LINEAR},
      {D3DSAMP_MIPFILTER, D3DTEXF_NONE},
      {D3DSAMP_SRGBTEXTURE, FALSE},
  });
  for (const auto &[state, value] : kSampling) {
    device_.SetSamplerState(0, state, value);
  }
  device_.SetVertexShader(vertex_program_.get());
  device_.SetPixelShader(pixel_program_.get());
  device_.SetStreamSourceFreq(0, 1);
  device_.SetFVF(kVertexFormat);
}

std::uintptr_t FramePainter::upload(std::span<const std::uint8_t> rgba, int side) {
  constexpr std::size_t kPixelBytes = 4;
  const auto size = static_cast<std::size_t>(side);
  IDirect3DTexture9 *made = nullptr;
  D3DLOCKED_RECT locked{};
  if (rgba.size() < size * size * kPixelBytes ||
      FAILED(device_.CreateTexture(
          static_cast<UINT>(side), static_cast<UINT>(side), 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &made, nullptr))) {
    lucent::warn("touch", "no texture for a control's picture of {} pixels", side);
    return 0;
  }
  ComRef<IDirect3DTexture9> texture(made);
  if (FAILED(texture->LockRect(0, &locked, nullptr, 0))) {
    return 0;
  }
  for (std::size_t row = 0; row < size; ++row) {
    auto *out = static_cast<std::uint8_t *>(locked.pBits) + static_cast<std::ptrdiff_t>(row) * locked.Pitch;
    const std::uint8_t *in = rgba.data() + row * size * kPixelBytes;
    for (std::size_t column = 0; column < size; ++column, in += kPixelBytes, out += kPixelBytes) {
      const std::array<std::uint8_t, kPixelBytes> bgra{in[2], in[1], in[0], in[3]};
      std::memcpy(out, bgra.data(), kPixelBytes);
    }
  }
  texture->UnlockRect(0);
  images_.emplace(next_image_, std::move(texture));
  return next_image_++;
}

void FramePainter::release(std::uintptr_t image) {
  images_.erase(image);
}

void FramePainter::draw(std::uintptr_t image,
                        std::span<const touch_ui::Vertex> vertices,
                        std::span<const int> indices) {
  const auto found = images_.find(image != 0 ? image : white_);
  if (found == images_.end()) {
    return;
  }
  constexpr float kPixelCentre = 0.5F; // Direct3D 9 counts from a pixel's centre
  constexpr UINT kCorners = 3;
  std::vector<FrameVertex> corners;
  corners.reserve(vertices.size());
  for (const touch_ui::Vertex &vertex : vertices) {
    corners.push_back({.x = vertex.position.x - kPixelCentre,
                       .y = vertex.position.y - kPixelCentre,
                       .z = 0,
                       .color = D3DCOLOR_ARGB(
                           channel(vertex.alpha), channel(vertex.red), channel(vertex.green), channel(vertex.blue)),
                       .u = vertex.uv.x,
                       .v = vertex.uv.y});
  }
  const std::vector<std::uint16_t> order(indices.begin(), indices.end());
  device_.SetTexture(0, found->second.get());
  device_.DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST,
                                 0,
                                 static_cast<UINT>(corners.size()),
                                 static_cast<UINT>(order.size()) / kCorners,
                                 order.data(),
                                 D3DFMT_INDEX16,
                                 corners.data(),
                                 sizeof(FrameVertex));
}

} // namespace bl2::touch
