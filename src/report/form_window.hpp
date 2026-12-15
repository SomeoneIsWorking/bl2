#pragma once

#include "win32guest/d3d9/frame_capture.hpp"

#include <SDL3/SDL_render.h>
#include <SDL3/SDL_video.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace bl2::report {

// The bug report form over the game: a popup the size of the game window's client area, which
// shows the frozen frame dimmed with the form's lines in SDL's debug font on top. The game's own
// window is DXVK's Vulkan surface, so the form draws through an SDL renderer of its own window. A
// popup menu takes the keyboard from its parent while it is shown.
class FormWindow {
public:
  // A popup over `parent` showing `frame`; empty, with the reason logged, when the host cannot make one.
  static std::optional<FormWindow> open(SDL_Window &parent,
                                        const std::optional<win32guest::d3d9::CapturedFrame> &frame);

  // Draws `lines` over the frame and shows it.
  void draw(const std::vector<std::string> &lines);

private:
  struct WindowDeleter {
    void operator()(SDL_Window *window) const;
  };
  struct RendererDeleter {
    void operator()(SDL_Renderer *renderer) const;
  };
  struct TextureDeleter {
    void operator()(SDL_Texture *texture) const;
  };

  FormWindow() = default;

  // Destroyed in reverse order: the texture and the renderer before their window.
  std::unique_ptr<SDL_Window, WindowDeleter> window_;
  std::unique_ptr<SDL_Renderer, RendererDeleter> renderer_;
  std::unique_ptr<SDL_Texture, TextureDeleter> frame_;
};

} // namespace bl2::report
