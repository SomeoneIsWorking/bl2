#pragma once

#include "win32guest/d3d9/frame_overlay.hpp"

#include <functional>
#include <memory>

namespace bl2::app {

// Tells when the game has drawn the first frame that is not black, and draws `next`, when there is one, over every
// frame. The game presents black frames for a while as it starts.
class FirstPicture final : public win32guest::d3d9::FrameOverlay {
public:
  FirstPicture(std::function<void()> seen, std::shared_ptr<win32guest::d3d9::FrameOverlay> next);

  void draw(IDirect3DDevice9 &device) override;
  void device_resets() override;

private:
  std::function<void()> seen_; // empty once it was called
  std::shared_ptr<win32guest::d3d9::FrameOverlay> next_;
  unsigned frame_ = 0;
};

} // namespace bl2::app
