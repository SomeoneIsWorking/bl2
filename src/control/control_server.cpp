#include "control/control_server.hpp"

#include "control/virtual_pad.hpp"

#include "image/png_image.hpp"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>
#include <lucent/log.h>
#include <lucent/text.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <format>
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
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

// The query's `name`s as whole numbers, `state` as down (1) or up (0); empty when any other field is there.
using Fields = std::map<std::string, int, std::less<>>;
std::optional<Fields> number_fields(std::string_view query, std::initializer_list<std::string_view> names) {
  std::vector<lucent::http::FormField> given;
  if (std::string error; !lucent::http::parse_form_urlencoded(query, given, error)) {
    return std::nullopt;
  }
  Fields fields;
  for (const lucent::http::FormField &field : given) {
    if (field.name == "state" && (field.value == "down" || field.value == "up")) {
      fields["state"] = field.value == "down" ? 1 : 0;
      continue;
    }
    int value = 0;
    const char *last = field.value.data() + field.value.size();
    const auto [end, error] = std::from_chars(field.value.data(), last, value);
    if (error != std::errc{} || end != last || std::ranges::find(names, field.name) == names.end()) {
      return std::nullopt;
    }
    fields[field.name] = value;
  }
  return fields;
}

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

// The host's event queue, where the player's input arrives.
bool push_key(SDL_Scancode scancode, bool down) {
  SDL_Event event{};
  event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
  event.key.scancode = scancode;
  event.key.down = down;
  return SDL_PushEvent(&event);
}
// The button over the game's window, as SDL reports a click; only SDL's main thread can name the window.
bool push_button(int button, bool down) {
  auto click = std::make_unique<SDL_Event>();
  click->type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
  click->button.button = static_cast<Uint8>(button);
  click->button.down = down;
  const auto push = [](void *data) {
    const std::unique_ptr<SDL_Event> event(static_cast<SDL_Event *>(data));
    int count = 0;
    const std::unique_ptr<SDL_Window *, decltype(&SDL_free)> windows(SDL_GetWindows(&count), &SDL_free);
    event->button.windowID = count > 0 ? SDL_GetWindowID(*windows) : 0;
    if (!SDL_PushEvent(event.get())) {
      lucent::warn("control", "mouse button: {}", SDL_GetError());
    }
  };
  SDL_Event *const queued = click.release(); // `push` owns it once it is queued
  if (!SDL_RunOnMainThread(push, queued, false)) {
    click.reset(queued);
    return false;
  }
  return true;
}
bool push_motion(int dx, int dy) {
  SDL_Event event{};
  event.type = SDL_EVENT_MOUSE_MOTION;
  event.motion.xrel = static_cast<float>(dx);
  event.motion.yrel = static_cast<float>(dy);
  return SDL_PushEvent(&event);
}

// What `push` is asked for: a press, a release, or both in turn when no state is given.
template <class Push> bool press(const Fields &fields, Push push) {
  const auto state = fields.find("state");
  if (state != fields.end()) {
    return push(state->second != 0);
  }
  return push(true) && push(false);
}

} // namespace

ControlServer::ControlServer(std::uint16_t port,
                             win32guest::d3d9::FrameCapture &frames,
                             report::BugReports &reports,
                             title::GameCommands &game,
                             suspend::Suspension &suspension)
    : frames_(frames), reports_(reports), game_(game), suspension_(suspension),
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
  if (request.path() == "/key" || request.path() == "/mouse" || request.path() == "/pad") {
    return input(request);
  }
  if (request.path() == "/game" || request.path().starts_with("/game/")) {
    return game(request);
  }
  if (request.path() == "/stop") {
    return stop(request);
  }
  if (request.path() == "/suspend") {
    const auto refused = suspension_.write();
    return refused ? Response::text(409, "Conflict", refused->reason + "\n") : Response::json(200, "OK", "{}\n");
  }
  if (request.path() == "/bug-report") {
    return bug_report(request);
  }
  return Response::text(404,
                        "Not Found",
                        "routes: /game /game/call /game/console /game/device /game/travel /status /screenshot /key "
                        "/mouse /pad /stop /suspend /bug-report\n");
}

lucent::http::Response ControlServer::input(const lucent::http::Request &request) {
  using lucent::http::Response;
  bool pushed = false;
  if (request.path() == "/key") {
    const std::optional<Fields> fields = number_fields(request.query(), {"scancode"});
    if (!fields || !fields->contains("scancode") || fields->at("scancode") <= SDL_SCANCODE_UNKNOWN ||
        fields->at("scancode") >= SDL_SCANCODE_COUNT) {
      return Response::text(400, "Bad Request", "usage: /key?scancode=<SDL scancode>[&state=down|up]\n");
    }
    const auto scancode = static_cast<SDL_Scancode>(fields->at("scancode"));
    pushed = press(*fields, [&](bool down) {
      return push_key(scancode, down);
    });
  } else if (request.path() == "/pad") {
    const std::optional<Fields> fields = number_fields(request.query(), {"axis", "value", "button", "pad", "unplug"});
    if (!fields || fields->count("axis") + fields->count("button") + fields->count("unplug") != 1 ||
        fields->contains("axis") != fields->contains("value") ||
        (fields->contains("pad") && (fields->at("pad") < 0 || fields->at("pad") >= kPads))) {
      return Response::text(
          400,
          "Bad Request",
          "usage: /pad?axis=<n>&value=<v>, /pad?button=<n>[&state=down|up] or /pad?unplug=1, [&pad=1] "
          "the second\n");
    }
    const int pad = fields->contains("pad") ? fields->at("pad") : 0;
    refuse_other_pads();
    pushed = fields->contains("unplug") ? pull_pad(pad)
             : fields->contains("axis")
                 ? move_pad_axis({.axis = fields->at("axis"), .value = fields->at("value"), .pad = pad})
                 : press(*fields, [&](bool down) {
                     return press_pad_button(fields->at("button"), down, pad);
                   });
  } else {
    std::optional<Fields> fields = number_fields(request.query(), {"dx", "dy", "button"});
    if (!fields || (!fields->contains("dx") && !fields->contains("dy") && !fields->contains("button"))) {
      return Response::text(400, "Bad Request", "usage: /mouse?dx=<px>&dy=<px> or /mouse?button=<n>[&state=down|up]\n");
    }
    pushed = fields->contains("button") ? press(*fields,
                                                [&](bool down) {
                                                  return push_button(fields->at("button"), down);
                                                })
                                        : push_motion((*fields)["dx"], (*fields)["dy"]);
  }
  if (!pushed) {
    return Response::text(503, "Service Unavailable", std::format("no host event queue: {}\n", SDL_GetError()));
  }
  lucent::info("control", "input {}?{}", request.path(), request.query());
  return Response::text(200, "OK", "pressed\n");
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
    answer = game_.console(fields["player"] == "2" ? 2 : 1, fields["line"]);
  } else if (const auto device = number_list(fields["device"]), player = number_list(fields["player"]);
             request.path() == "/game/device" && device && player && device->size() == 1 && player->size() == 1) {
    answer = game_.give_device(device->front(), player->front());
  } else if (request.path() == "/game/travel" && player && player->size() == 1 && fields.contains("station")) {
    answer = game_.travel(player->front(), fields["station"]);
  } else {
    return Response::text(
        400,
        "Bad Request",
        "usage: /game, /game/call?on=<menu class|player1|player2>[.<field>...]&function=<name>[&numbers=1,0], "
        "/game/console?line=<command>[&player=2], /game/device?device=<n>&player=<0|1|2>, "
        "/game/travel?player=<1|2>&station=<name>\n");
  }
  return answer.done ? Response::json(200, "OK", answer.text + "\n")
                     : Response::text(409, "Conflict", answer.text + "\n");
}

lucent::http::Response ControlServer::stop(const lucent::http::Request &request) {
  using lucent::http::Response;
  const std::optional<Fields> fields = number_fields(request.query(), {"hold"});
  if (!fields) {
    return Response::text(400, "Bad Request", "usage: /stop[?hold=<milliseconds>]\n");
  }
  const int hold = fields->contains("hold") ? fields->at("hold") : 0;
  const suspend::Suspension::Stop stop = suspension_.stop_for(std::chrono::milliseconds(hold));
  std::string moving;
  for (const std::string &thread : stop.moving) {
    moving += (moving.empty() ? "" : ",") + lucent::text::json_quote(thread);
  }
  return Response::json(200, "OK", std::format("{{\"microseconds\":{},\"moving\":[{}]}}\n", stop.took.count(), moving));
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
