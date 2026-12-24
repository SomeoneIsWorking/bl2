#include "app/first_picture.hpp"

#include <d3d9.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <utility>

namespace bl2::app {
namespace {

struct ComRelease {
  void operator()(IUnknown *object) const {
    object->Release();
  }
};
template <typename I> using ComRef = std::unique_ptr<I, ComRelease>;

constexpr unsigned kLookEvery = 8; // frames; a look waits for the GPU
constexpr UINT kAcross = 64;
constexpr UINT kDown = 32;
constexpr std::size_t kPixelBytes = 4;
constexpr std::uint8_t kLit = 40;      // of 255 in one colour
constexpr std::size_t kLitPixels = 40; // of the 2048: a fiftieth of the frame

// Whether the back buffer shows something, told from a small copy. True when the device refuses to say.
bool shows_something(IDirect3DDevice9 &device) {
  IDirect3DSurface9 *made = nullptr;
  if (FAILED(device.GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &made))) {
    return true;
  }
  const ComRef<IDirect3DSurface9> frame(made);
  made = nullptr;
  if (FAILED(
          device.CreateRenderTarget(kAcross, kDown, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &made, nullptr))) {
    return true;
  }
  const ComRef<IDirect3DSurface9> small(made);
  made = nullptr;
  if (FAILED(device.CreateOffscreenPlainSurface(kAcross, kDown, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &made, nullptr))) {
    return true;
  }
  const ComRef<IDirect3DSurface9> copy(made);
  D3DLOCKED_RECT locked{};
  if (FAILED(device.StretchRect(frame.get(), nullptr, small.get(), nullptr, D3DTEXF_LINEAR)) ||
      FAILED(device.GetRenderTargetData(small.get(), copy.get())) ||
      FAILED(copy->LockRect(&locked, nullptr, D3DLOCK_READONLY))) {
    return true;
  }
  std::size_t lit = 0;
  for (UINT row = 0; row < kDown; ++row) {
    std::array<std::array<std::uint8_t, kPixelBytes>, kAcross> pixels{};
    std::memcpy(pixels.data(),
                static_cast<const std::uint8_t *>(locked.pBits) + static_cast<std::ptrdiff_t>(row) * locked.Pitch,
                sizeof(pixels));
    lit += static_cast<std::size_t>(std::ranges::count_if(pixels, [](const auto &bgra) {
      return std::max({bgra[0], bgra[1], bgra[2]}) > kLit;
    }));
  }
  copy->UnlockRect();
  return lit >= kLitPixels;
}

} // namespace

FirstPicture::FirstPicture(std::function<void()> seen, std::shared_ptr<win32guest::d3d9::FrameOverlay> next)
    : seen_(std::move(seen)), next_(std::move(next)) {}

void FirstPicture::draw(IDirect3DDevice9 &device) {
  if (seen_ && ++frame_ % kLookEvery == 0 && shows_something(device)) {
    std::exchange(seen_, nullptr)();
  }
  if (next_) {
    next_->draw(device);
  }
}

void FirstPicture::device_resets() {
  if (next_) {
    next_->device_resets();
  }
}

} // namespace bl2::app
