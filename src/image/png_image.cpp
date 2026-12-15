#include "image/png_image.hpp"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_surface.h>

#include <cstddef>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string_view>

namespace bl2::image {
namespace {

constexpr int kBgraBytes = 4;

struct SurfaceDeleter {
  void operator()(SDL_Surface *surface) const {
    SDL_DestroySurface(surface);
  }
};
struct StreamCloser {
  void operator()(SDL_IOStream *stream) const {
    SDL_CloseIO(stream);
  }
};

[[noreturn]] void fail(std::string_view step) {
  throw std::runtime_error(std::string(step) + ": " + SDL_GetError());
}

} // namespace

std::string png_from_bgra(std::span<const std::uint8_t> bgra, std::uint32_t width, std::uint32_t height) {
  const auto pitch = static_cast<int>(width) * kBgraBytes;
  if (bgra.size() < static_cast<std::size_t>(pitch) * height) {
    throw std::invalid_argument("a PNG's pixels are fewer than its width and height need");
  }
  const std::unique_ptr<SDL_Surface, SurfaceDeleter> surface(
      SDL_CreateSurface(static_cast<int>(width), static_cast<int>(height), SDL_PIXELFORMAT_BGRA32));
  if (!surface) {
    fail("make an SDL surface");
  }
  for (std::uint32_t row = 0; row < height; ++row) {
    std::memcpy(static_cast<std::uint8_t *>(surface->pixels) + static_cast<std::ptrdiff_t>(row) * surface->pitch,
                bgra.data() + static_cast<std::size_t>(row) * pitch,
                static_cast<std::size_t>(pitch));
  }
  const std::unique_ptr<SDL_IOStream, StreamCloser> stream(SDL_IOFromDynamicMem());
  if (!stream || !SDL_SavePNG_IO(surface.get(), stream.get(), false)) {
    fail("encode a PNG");
  }
  const Sint64 size = SDL_TellIO(stream.get());
  const auto *bytes = static_cast<const char *>(
      SDL_GetPointerProperty(SDL_GetIOProperties(stream.get()), SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER, nullptr));
  if (size < 0 || bytes == nullptr) {
    fail("read the encoded PNG");
  }
  return {bytes, static_cast<std::size_t>(size)};
}

} // namespace bl2::image
