#pragma once

#include "report/bug_reports.hpp"
#include "title/game_commands.hpp"

#include "win32guest/d3d9/frame_capture.hpp"

#include <lucent/http.h>

#include <cstdint>

namespace bl2::control {

// The tools' loopback channel: `GET /status` (frames presented), `GET /screenshot` (the next frame as a PNG),
// `GET /bug-report?summary=S&description=D` (a bug report with those words, the hotkey's path; when
// the form is open, its report is saved with them).
// What a check needs done it asks for by name, then waits until `GET /game` says so. Nothing here stands in for a
// press, a touch or a pointer, and no tool may: `GET /game` (GameCommands::state), `GET
// /game/call?on=CLASS|player1&function=NAME[&numbers=1,0]`, `GET /game/console?line=open%20Ice_P`, `GET
// /game/device?device=N&player=0|1|2`.
class ControlServer {
public:
  // Throws std::runtime_error when the port cannot be bound.
  ControlServer(std::uint16_t port,
                win32guest::d3d9::FrameCapture &frames,
                report::BugReports &reports,
                title::GameCommands &game);

private:
  [[nodiscard]] lucent::http::Response respond(const lucent::http::Request &request);

  [[nodiscard]] lucent::http::Response game(const lucent::http::Request &request);
  [[nodiscard]] lucent::http::Response bug_report(const lucent::http::Request &request);

  win32guest::d3d9::FrameCapture &frames_;
  report::BugReports &reports_;
  title::GameCommands &game_;
  lucent::http::Server server_;
};

} // namespace bl2::control
