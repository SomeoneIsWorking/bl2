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

constexpr DWORD kVertexFormat = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1;
struct FrameVertex {
  float x;
  float y;
  float z;
  float rhw;
  D3DCOLOR color;
  float u;
  float v;
};

BYTE channel(float value) {
  constexpr float kFull = 255.0F;
  return static_cast<BYTE>(std::lround(std::clamp(value, 0.0F, 1.0F) * kFull));
}

} // namespace

FramePainter::FramePainter(IDirect3DDevice9 &device) : device_(device) {}

bool FramePainter::begin(IDirect3DSurface9 &back_buffer) {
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
  return true;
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
  constexpr DWORD kAllButAlpha = D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE;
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
      {D3DRS_SHADEMODE, D3DSHADE_GOURAUD},
      {D3DRS_LIGHTING, FALSE},
      {D3DRS_FOGENABLE, FALSE},
      {D3DRS_SPECULARENABLE, FALSE},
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
  constexpr auto kStage = std::to_array<std::pair<D3DTEXTURESTAGESTATETYPE, DWORD>>({
      {D3DTSS_COLORARG1, D3DTA_TEXTURE},
      {D3DTSS_COLORARG2, D3DTA_DIFFUSE},
      {D3DTSS_ALPHAARG1, D3DTA_TEXTURE},
      {D3DTSS_ALPHAARG2, D3DTA_DIFFUSE},
      {D3DTSS_TEXCOORDINDEX, 0},
      {D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE},
  });
  for (const auto &[state, value] : kStage) {
    device_.SetTextureStageState(0, state, value);
  }
  device_.SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
  device_.SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
  device_.SetVertexShader(nullptr);
  device_.SetPixelShader(nullptr);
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
  IDirect3DTexture9 *texture = nullptr;
  if (image != 0) {
    const auto found = images_.find(image);
    if (found == images_.end()) {
      return;
    }
    texture = found->second.get();
  }
  constexpr float kPixelCentre = 0.5F; // Direct3D 9 counts from a pixel's centre
  constexpr UINT kCorners = 3;
  std::vector<FrameVertex> corners;
  corners.reserve(vertices.size());
  for (const touch_ui::Vertex &vertex : vertices) {
    corners.push_back({.x = vertex.position.x - kPixelCentre,
                       .y = vertex.position.y - kPixelCentre,
                       .z = 0,
                       .rhw = 1,
                       .color = D3DCOLOR_ARGB(
                           channel(vertex.alpha), channel(vertex.red), channel(vertex.green), channel(vertex.blue)),
                       .u = vertex.uv.x,
                       .v = vertex.uv.y});
  }
  const std::vector<std::uint16_t> order(indices.begin(), indices.end());
  device_.SetTexture(0, texture);
  // An image in the corners' colour, or that colour alone.
  const DWORD operation = texture != nullptr ? D3DTOP_MODULATE : D3DTOP_SELECTARG2;
  device_.SetTextureStageState(0, D3DTSS_COLOROP, operation);
  device_.SetTextureStageState(0, D3DTSS_ALPHAOP, operation);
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
