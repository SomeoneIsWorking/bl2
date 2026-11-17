#pragma once

#include "win32guest/d3d9/frame_capture.hpp"

#include <lucent/http.h>

#include <cstdint>

namespace bl2::control {

// The tools' loopback channel: `GET /status` (frames presented), `GET /screenshot` (the next frame as a PNG),
// `GET /key?scancode=N` (a press and release of SDL scancode N through the host event queue).
class ControlServer {
public:
  // Throws std::runtime_error when the port cannot be bound.
  ControlServer(std::uint16_t port, win32guest::d3d9::FrameCapture &frames);

private:
  [[nodiscard]] lucent::http::Response respond(const lucent::http::Request &request);

  win32guest::d3d9::FrameCapture &frames_;
  lucent::http::Server server_;
};

} // namespace bl2::control
