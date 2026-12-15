#include "control/control_server.hpp"

#include "image/png_image.hpp"

#include <SDL3/SDL_events.h>
#include <lucent/log.h>
#include <lucent/text.h>

#include <charconv>
#include <chrono>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace bl2::control {
namespace {

constexpr std::chrono::seconds kFrameWait{30};
// The game takes a report request at its next message pump, which a level load can hold off.
constexpr std::chrono::seconds kReportWait{120};
constexpr std::string_view kScancodeField = "scancode=";

// `scancode=<SDL scancode>` from the query, the USB HID usage of the key.
std::optional<SDL_Scancode> scancode_of(std::string_view query) {
  if (!query.starts_with(kScancodeField)) {
    return std::nullopt;
  }
  const std::string_view digits = query.substr(kScancodeField.size());
  int value = 0;
  const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
  if (error != std::errc{} || end != digits.data() + digits.size() || value <= SDL_SCANCODE_UNKNOWN ||
      value >= SDL_SCANCODE_COUNT) {
    return std::nullopt;
  }
  return static_cast<SDL_Scancode>(value);
}

// A press and release in the host's event queue, where the player's keys arrive.
bool push_key(SDL_Scancode scancode, bool down) {
  SDL_Event event{};
  event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
  event.key.scancode = scancode;
  event.key.down = down;
  return SDL_PushEvent(&event);
}

} // namespace

ControlServer::ControlServer(std::uint16_t port, win32guest::d3d9::FrameCapture &frames, report::BugReports &reports)
    : frames_(frames), reports_(reports),
      server_(lucent::http::ServerOptions{.port = port}, [this](const lucent::http::Request &request) {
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
    try {
      return Response::binary(200, "OK", "image/png", image::png_from_bgra(frame->bgra, frame->width, frame->height));
    } catch (const std::runtime_error &failure) {
      return Response::text(500, "Internal Server Error", std::string(failure.what()) + "\n");
    }
  }
  if (request.path() == "/key") {
    const std::optional<SDL_Scancode> scancode = scancode_of(request.query());
    if (!scancode) {
      return Response::text(400, "Bad Request", "usage: /key?scancode=<SDL scancode>\n");
    }
    if (!push_key(*scancode, true) || !push_key(*scancode, false)) {
      return Response::text(503, "Service Unavailable", std::format("no host event queue: {}\n", SDL_GetError()));
    }
    lucent::info("control", "key {} pressed and released", static_cast<int>(*scancode));
    return Response::text(200, "OK", "pressed\n");
  }
  if (request.path() == "/bug-report") {
    return bug_report(request);
  }
  return Response::text(404, "Not Found", "routes: /status /screenshot /key /bug-report\n");
}

lucent::http::Response ControlServer::bug_report(const lucent::http::Request &request) {
  using lucent::http::Response;
  std::vector<lucent::http::FormField> fields;
  if (std::string error; !lucent::http::parse_form_urlencoded(request.query(), fields, error)) {
    return Response::text(400, "Bad Request", error + "\n");
  }
  lucent::bug_report::PlayerText text;
  for (lucent::http::FormField &field : fields) {
    if (field.name == "summary") {
      text.summary = std::move(field.value);
    } else if (field.name == "description") {
      text.description = std::move(field.value);
    } else {
      return Response::text(400, "Bad Request", "usage: /bug-report?summary=<text>[&description=<text>]\n");
    }
  }
  const report::Outcome outcome = reports_.request(std::move(text), kReportWait);
  if (!outcome.folder) {
    return Response::text(422, "Unprocessable Content", outcome.error + "\n");
  }
  return Response::json(
      200, "OK", std::format("{{\"folder\":{}}}\n", lucent::text::json_quote(outcome.folder->string())));
}

} // namespace bl2::control
