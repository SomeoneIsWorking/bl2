#include "app/start_picture.hpp"

#include <SDL3/SDL.h>
#include <d3d9.h>
#include <lucent/log.h>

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

constexpr unsigned kLookEvery = 4;          // frames; a look waits for the GPU
constexpr std::uint64_t kLongest = 180'000; // milliseconds: the game is never hidden for longer
constexpr UINT kAcross = 64;
constexpr UINT kDown = 32;
constexpr std::size_t kPixelBytes = 4;
constexpr std::uint8_t kLit = 40;      // of 255 in one colour
constexpr std::size_t kLitPixels = 40; // of the 2048: a fiftieth of the frame

// The bar under the picture, in parts of the picture's height on the screen.
constexpr float kPictureShare = 0.6F; // of the screen's height, at the most
constexpr float kBarWidth = 0.5F;     // of the picture's width
constexpr float kBarHeight = 0.012F;
constexpr float kBarGap = 0.08F;
constexpr float kBarPart = 0.25F;      // what moves along it
constexpr std::uint64_t kSweep = 1600; // milliseconds from end to end
constexpr D3DCOLOR kBarBack = 0xFF202428;
constexpr D3DCOLOR kBarFront = 0xFF3AB9E8;

struct Extent {
  float across;
  float down;
};
Extent extent_of(IDirect3DSurface9 &surface) {
  D3DSURFACE_DESC size;
  surface.GetDesc(&size);
  return {.across = static_cast<float>(size.Width), .down = static_cast<float>(size.Height)};
}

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

// The BMP as a surface of the device's; null when there is none.
ComRef<IDirect3DSurface9> load_picture(IDirect3DDevice9 &device, const std::filesystem::path &file) {
  using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
  const Surface loaded(SDL_LoadBMP(file.string().c_str()), SDL_DestroySurface);
  const Surface pixels(loaded == nullptr ? nullptr : SDL_ConvertSurface(loaded.get(), SDL_PIXELFORMAT_XRGB8888),
                       SDL_DestroySurface);
  if (pixels == nullptr) {
    lucent::warn("start", "no start picture: {}", SDL_GetError());
    return nullptr;
  }
  const auto width = static_cast<UINT>(pixels->w);
  const auto height = static_cast<UINT>(pixels->h);
  IDirect3DSurface9 *made = nullptr;
  if (FAILED(device.CreateOffscreenPlainSurface(width, height, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &made, nullptr))) {
    return nullptr;
  }
  const ComRef<IDirect3DSurface9> from(made);
  D3DLOCKED_RECT locked{};
  if (FAILED(from->LockRect(&locked, nullptr, 0))) {
    return nullptr;
  }
  for (UINT row = 0; row < height; ++row) {
    std::memcpy(static_cast<std::uint8_t *>(locked.pBits) + static_cast<std::ptrdiff_t>(row) * locked.Pitch,
                static_cast<const std::uint8_t *>(pixels->pixels) + static_cast<std::ptrdiff_t>(row) * pixels->pitch,
                width * kPixelBytes);
  }
  from->UnlockRect();
  made = nullptr;
  if (FAILED(
          device.CreateRenderTarget(width, height, D3DFMT_X8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &made, nullptr))) {
    return nullptr;
  }
  ComRef<IDirect3DSurface9> picture(made);
  return FAILED(device.UpdateSurface(from.get(), nullptr, picture.get(), nullptr)) ? nullptr : std::move(picture);
}

} // namespace

struct StartPicture::Drawn {
  ComRef<IDirect3DSurface9> picture;
};

StartPicture::StartPicture(Parts parts) : parts_(std::move(parts)), since_(SDL_GetTicks()) {}
StartPicture::~StartPicture() = default;

void StartPicture::draw(IDirect3DDevice9 &device) {
  if (covers_) {
    const bool menu = ++frame_ % kLookEvery == 0 && parts_.menu_opens() && shows_something(device);
    if (menu || SDL_GetTicks() - since_ > kLongest) {
      covers_ = false;
      drawn_.reset();
      lucent::info("start", "the menu shows after {} ms", SDL_GetTicks() - since_);
      if (parts_.gone) {
        parts_.gone();
      }
    } else if (!parts_.picture.empty()) {
      cover(device);
    }
  }
  if (parts_.next) {
    parts_.next->draw(device);
  }
}

// Copies and fills alone, which leave the game's drawing state as it is.
void StartPicture::cover(IDirect3DDevice9 &device) {
  if (!drawn_) {
    drawn_ = std::make_unique<Drawn>(load_picture(device, parts_.picture));
  }
  IDirect3DSurface9 *made = nullptr;
  if (FAILED(device.GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &made))) {
    return;
  }
  const ComRef<IDirect3DSurface9> frame(made);
  const Extent screen = extent_of(*frame);
  device.ColorFill(frame.get(), nullptr, D3DCOLOR_XRGB(0, 0, 0));
  const Extent image = drawn_->picture ? extent_of(*drawn_->picture) : Extent{.across = 2, .down = 1};
  const float across = screen.across;
  const float down = screen.down;
  const float shape = image.across / image.down;
  const float height = std::min(down * kPictureShare, across / shape);
  const float width = height * shape;
  const auto box = [](float left, float top, float wide, float high) {
    return RECT{.left = static_cast<LONG>(left),
                .top = static_cast<LONG>(top),
                .right = static_cast<LONG>(left + wide),
                .bottom = static_cast<LONG>(top + high)};
  };
  if (drawn_->picture) {
    const RECT place = box((across - width) / 2, (down - height) / 2, width, height);
    device.StretchRect(drawn_->picture.get(), nullptr, frame.get(), &place, D3DTEXF_LINEAR);
  }
  const float bar = width * kBarWidth;
  const float left = (across - bar) / 2;
  const float top = (down + height) / 2 + height * kBarGap;
  const RECT back = box(left, top, bar, height * kBarHeight);
  device.ColorFill(frame.get(), &back, kBarBack);
  const auto sweep = static_cast<float>(SDL_GetTicks() % kSweep) / static_cast<float>(kSweep);
  const RECT front = box(left + sweep * (1 - kBarPart) * bar, top, kBarPart * bar, height * kBarHeight);
  device.ColorFill(frame.get(), &front, kBarFront);
}

void StartPicture::device_resets() {
  drawn_.reset();
  if (parts_.next) {
    parts_.next->device_resets();
  }
}

} // namespace bl2::app
