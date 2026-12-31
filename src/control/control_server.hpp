#pragma once

#include "report/bug_reports.hpp"
#include "suspend/suspension.hpp"
#include "title/game_commands.hpp"

#include "win32guest/d3d9/frame_capture.hpp"

#include <lucent/http.h>

#include <cstdint>

namespace bl2::control {

// The tools' loopback channel: `GET /status` (frames presented), `GET /screenshot` (the next frame as a PNG),
// `GET /key?scancode=N` (a press and release of SDL scancode N through the host event queue; `&state=down` or `up`
// for one of them), `GET /mouse?dx=X&dy=Y` (motion) and `GET /mouse?button=N` (a click, or its `state`),
// `GET /pad?axis=N&value=V` and `GET /pad?button=N` (a virtual gamepad's, SDL's numbers),
// `GET /bug-report?summary=S&description=D` (a bug report with those words, the hotkey's path; when
// the form is open, its report is saved with them).
// All input stays within this process, in SDL's own queue and SDL's own pads: no other program may ever see it.
// What a check needs done it asks for by name, then waits until `GET /game` says so; input is for a check of input:
// `GET /game` (GameCommands::state), `GET /game/call?on=CLASS|player1&function=NAME[&numbers=1,0]`,
// `GET /stop?hold=N` (the whole game brought to rest for N milliseconds, and what did not come to rest),
// `GET /suspend` (the game written down as it is, for a run with BL2_RESUME),
// `GET /game/console?line=open%20Ice_P`, `GET /game/device?device=N&player=0|1|2`.
class ControlServer {
public:
  // Throws std::runtime_error when the port cannot be bound.
  ControlServer(std::uint16_t port,
                win32guest::d3d9::FrameCapture &frames,
                report::BugReports &reports,
                title::GameCommands &game,
                suspend::Suspension &suspension);

private:
  [[nodiscard]] lucent::http::Response respond(const lucent::http::Request &request);

  [[nodiscard]] static lucent::http::Response input(const lucent::http::Request &request);
  [[nodiscard]] lucent::http::Response game(const lucent::http::Request &request);
  [[nodiscard]] lucent::http::Response stop(const lucent::http::Request &request);
  [[nodiscard]] lucent::http::Response bug_report(const lucent::http::Request &request);

  win32guest::d3d9::FrameCapture &frames_;
  report::BugReports &reports_;
  title::GameCommands &game_;
  suspend::Suspension &suspension_;
  lucent::http::Server server_;
};

} // namespace bl2::control
