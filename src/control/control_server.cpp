#include "control/control_server.hpp"

#include "control/png_image.hpp"

#include <lucent/log.h>

#include <chrono>
#include <format>
#include <stdexcept>

namespace bl2::control {
namespace {

constexpr std::chrono::seconds kFrameWait{30};

} // namespace

ControlServer::ControlServer(std::uint16_t port, win32guest::d3d9::FrameCapture &frames)
    : frames_(frames), server_(lucent::http::ServerOptions{.port = port}, [this](const lucent::http::Request &request) {
        return respond(request);
      }) {
  if (!server_.start()) {
    throw std::runtime_error(std::format("the control channel cannot listen on port {}", port));
  }
  lucent::info("control", "listening on 127.0.0.1:{}", server_.port());
}

lucent::http::Response ControlServer::respond(const lucent::http::Request &request) {
  using lucent::http::Response;
  if (request.path() == "/status") {
    return Response::json(200, "OK", std::format("{{\"frames\":{}}}\n", frames_.presented()));
  }
  if (request.path() == "/screenshot") {
    const auto frame = frames_.next(kFrameWait);
    if (!frame) {
      return Response::text(503, "Service Unavailable", "no frame presented\n");
    }
    return Response::binary(200, "OK", "image/png", png_from_bgra(frame->bgra, frame->width, frame->height));
  }
  return Response::text(404, "Not Found", "routes: /status /screenshot\n");
}

} // namespace bl2::control
