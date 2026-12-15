#include "report/form_window.hpp"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_keyboard.h>
#include <lucent/log.h>

#include <utility>

namespace bl2::report {
namespace {

// The debug font is 8 pixels a character; drawn at twice that, it reads at game resolutions.
constexpr float kTextScale = 2;
constexpr float kLineHeight = SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE + 4;
constexpr float kMargin = 16;
// The frame shows through the form's backdrop at this much of its brightness.
constexpr std::uint8_t kBackdropAlpha = 176;

} // namespace

void FormWindow::WindowDeleter::operator()(SDL_Window *window) const {
  SDL_StopTextInput(window);
  SDL_DestroyWindow(window);
}

void FormWindow::RendererDeleter::operator()(SDL_Renderer *renderer) const {
  SDL_DestroyRenderer(renderer);
}

void FormWindow::TextureDeleter::operator()(SDL_Texture *texture) const {
  SDL_DestroyTexture(texture);
}

std::optional<FormWindow> FormWindow::open(SDL_Window &parent,
                                           const std::optional<win32guest::d3d9::CapturedFrame> &frame) {
  int width = 0;
  int height = 0;
  if (!SDL_GetWindowSize(&parent, &width, &height)) {
    lucent::warn("bug-report", "the game window has no size: {}", SDL_GetError());
    return std::nullopt;
  }
  FormWindow form;
  form.window_.reset(SDL_CreatePopupWindow(&parent, 0, 0, width, height, SDL_WINDOW_POPUP_MENU));
  if (!form.window_) {
    lucent::warn("bug-report", "no form window over the game: {}", SDL_GetError());
    return std::nullopt;
  }
  form.renderer_.reset(SDL_CreateRenderer(form.window_.get(), nullptr));
  if (!form.renderer_) {
    lucent::warn("bug-report", "no renderer for the form window: {}", SDL_GetError());
    return std::nullopt;
  }
  if (frame) {
    form.frame_.reset(SDL_CreateTexture(form.renderer_.get(),
                                        SDL_PIXELFORMAT_BGRA32,
                                        SDL_TEXTUREACCESS_STATIC,
                                        static_cast<int>(frame->width),
                                        static_cast<int>(frame->height)));
    if (!form.frame_ ||
        !SDL_UpdateTexture(form.frame_.get(), nullptr, frame->bgra.data(), static_cast<int>(frame->width) * 4)) {
      lucent::warn("bug-report", "the frozen frame cannot be shown under the form: {}", SDL_GetError());
      form.frame_.reset();
    }
  }
  if (!SDL_StartTextInput(form.window_.get())) {
    lucent::warn("bug-report", "no text input for the form: {}", SDL_GetError());
  }
  return form;
}

void FormWindow::draw(const std::vector<std::string> &lines) {
  SDL_Renderer *renderer = renderer_.get();
  SDL_SetRenderScale(renderer, 1, 1);
  SDL_SetRenderDrawColor(renderer, 0, 0, 0, SDL_ALPHA_OPAQUE);
  SDL_RenderClear(renderer);
  if (frame_) {
    SDL_RenderTexture(renderer, frame_.get(), nullptr, nullptr);
  }
  SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(renderer, 0, 0, 0, kBackdropAlpha);
  SDL_RenderFillRect(renderer, nullptr);
  SDL_SetRenderScale(renderer, kTextScale, kTextScale);
  SDL_SetRenderDrawColor(renderer, 255, 255, 255, SDL_ALPHA_OPAQUE);
  float y = kMargin / kTextScale;
  for (const std::string &line : lines) {
    SDL_RenderDebugText(renderer, kMargin / kTextScale, y, line.c_str());
    y += kLineHeight;
  }
  if (!SDL_RenderPresent(renderer)) {
    lucent::warn("bug-report", "the form cannot be shown: {}", SDL_GetError());
  }
}

} // namespace bl2::report
