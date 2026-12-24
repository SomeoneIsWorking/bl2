#pragma once

#include <touch_ui/touch_ui.h>

#include <d3d9.h>

#include <memory>
#include <unordered_map>

namespace bl2::touch {

struct ComRelease {
  void operator()(IUnknown *object) const {
    object->Release();
  }
};
template <typename I> using ComRef = std::unique_ptr<I, ComRelease>;

// Draws over the back buffer of the game's own device and leaves the device as it was. Used from the thread that
// presents.
class FramePainter final : public touch_ui::Painter {
public:
  explicit FramePainter(IDirect3DDevice9 &device);

  [[nodiscard]] bool paints(const IDirect3DDevice9 &device) const {
    return &device == &device_;
  }
  // The back buffer the next draws go to; false when the device refuses, and then nothing is drawn. Every begin() that
  // succeeds is followed by end().
  bool begin(IDirect3DSurface9 &back_buffer);
  void end();
  // Gives up what a reset of the device does not carry over.
  void device_resets();

  std::uintptr_t upload(std::span<const std::uint8_t> rgba, int side) override;
  void release(std::uintptr_t image) override;
  void draw(std::uintptr_t image, std::span<const touch_ui::Vertex> vertices, std::span<const int> indices) override;

private:
  bool make_programs();
  void set_states();
  void make_opaque(float width, float height);

  IDirect3DDevice9 &device_;
  ComRef<IDirect3DStateBlock9> game_state_;
  ComRef<IDirect3DSurface9> game_target_;
  ComRef<IDirect3DSurface9> game_depth_;
  std::unordered_map<std::uintptr_t, ComRef<IDirect3DTexture9>> images_;
  std::uintptr_t next_image_ = 1;
  ComRef<IDirect3DVertexShader9> vertex_program_;
  ComRef<IDirect3DPixelShader9> pixel_program_;
  std::uintptr_t white_ = 0; // the image of what is drawn untextured
  bool refused_ = false;
};

} // namespace bl2::touch
