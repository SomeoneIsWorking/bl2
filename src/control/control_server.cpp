#include "control/control_server.hpp"

#include "image/png_image.hpp"

#include <lucent/log.h>
#include <lucent/text.h>

#include <charconv>
#include <chrono>
#include <format>
#include <map>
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

// "1,0" as its numbers; none for an empty text, nullopt when it is no such list.
std::optional<std::vector<std::uint32_t>> number_list(std::string_view text) {
  std::vector<std::uint32_t> numbers;
  const char *at = text.data();
  const char *const last = at + text.size();
  while (at != last) {
    std::uint32_t number = 0;
    const auto [end, error] = std::from_chars(at, last, number);
    if (error != std::errc{} || (end != last && (*end != ',' || end + 1 == last))) {
      return std::nullopt;
    }
    numbers.push_back(number);
    at = end == last ? end : end + 1;
  }
  return numbers;
}

} // namespace

ControlServer::ControlServer(std::uint16_t port,
                             win32guest::d3d9::FrameCapture &frames,
                             report::BugReports &reports,
                             title::GameCommands &game)
    : frames_(frames), reports_(reports), game_(game),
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
  if (request.path() == "/game" || request.path().starts_with("/game/")) {
    return game(request);
  }
  if (request.path() == "/bug-report") {
    return bug_report(request);
  }
  return Response::text(
      404, "Not Found", "routes: /game /game/call /game/console /game/device /status /screenshot /bug-report\n");
}

lucent::http::Response ControlServer::game(const lucent::http::Request &request) {
  using lucent::http::Response;
  std::vector<lucent::http::FormField> given;
  if (std::string error; !lucent::http::parse_form_urlencoded(request.query(), given, error)) {
    return Response::text(400, "Bad Request", error + "\n");
  }
  std::map<std::string, std::string, std::less<>> fields;
  for (lucent::http::FormField &field : given) {
    fields[field.name] = std::move(field.value);
  }
  title::GameCommands::Answer answer;
  if (request.path() == "/game") {
    answer = game_.state();
  } else if (request.path() == "/game/call" && fields.contains("on") && fields.contains("function")) {
    const std::optional<std::vector<std::uint32_t>> numbers = number_list(fields["numbers"]);
    if (!numbers) {
      return Response::text(400, "Bad Request", "numbers are whole and parted by commas\n");
    }
    answer = game_.call({.on = fields["on"], .function = fields["function"], .numbers = *numbers});
  } else if (request.path() == "/game/console" && fields.contains("line")) {
    answer = game_.console(fields["line"]);
  } else if (const auto device = number_list(fields["device"]), player = number_list(fields["player"]);
             request.path() == "/game/device" && device && player && device->size() == 1 && player->size() == 1) {
    answer = game_.give_device(device->front(), player->front());
  } else {
    return Response::text(400,
                          "Bad Request",
                          "usage: /game, /game/call?on=<menu class|player1|player2>&function=<name>[&numbers=1,0], "
                          "/game/console?line=<command>, /game/device?device=<n>&player=<0|1|2>\n");
  }
  return answer.done ? Response::json(200, "OK", answer.text + "\n")
                     : Response::text(409, "Conflict", answer.text + "\n");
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
