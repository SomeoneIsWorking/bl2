#pragma once

#include "win32guest/d3d9/frame_overlay.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>

namespace bl2::app {

// Covers all the game shows before its main menu, the title screen and black frames included (plan 0006), and draws
// `next`, when there is one, over every frame.
class StartPicture final : public win32guest::d3d9::FrameOverlay {
public:
  struct Parts {
    std::function<bool()> menu_opens; // whether the game's menu, or a question it asks first, is open
    std::filesystem::path picture; // a BMP to draw over the frames until then; empty where the app covers them itself
    std::function<void()> gone;    // called once the menu can be seen; may be empty
    std::shared_ptr<win32guest::d3d9::FrameOverlay> next;
  };
  explicit StartPicture(Parts parts);
  ~StartPicture() override;

  void draw(IDirect3DDevice9 &device) override;
  void device_resets() override;

private:
  struct Drawn;
  void cover(IDirect3DDevice9 &device);

  Parts parts_;
  bool covers_ = true;
  std::uint32_t frame_ = 0;
  std::uint64_t since_; // SDL_GetTicks()
  std::unique_ptr<Drawn> drawn_;
};

} // namespace bl2::app
