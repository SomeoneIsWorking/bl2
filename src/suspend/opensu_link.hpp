#pragma once

#include <memory>
#include <string>
#include <thread>

namespace bl2::suspend {

class Suspension;

// What openSU asks of a game it started: to be suspended, and to go on from there at a later start (plan 0061). Started
// any other way, and on a system openSU does not run on, it does nothing.
class OpenSuLink {
public:
  // Hears from openSU at once whether this start goes on from the suspended game.
  OpenSuLink();
  ~OpenSuLink();
  OpenSuLink(const OpenSuLink &) = delete;
  OpenSuLink &operator=(const OpenSuLink &) = delete;
  OpenSuLink(OpenSuLink &&) = delete;
  OpenSuLink &operator=(OpenSuLink &&) = delete;

  [[nodiscard]] bool resume_asked() const;
  // The suspended game cannot be gone on with; `reason` is for the player. It stays for another start.
  void resume_refused(const std::string &reason);

  // From here on openSU is answered, by the thread this gives, which ends before `suspension` and this do.
  [[nodiscard]] std::jthread serve(Suspension &suspension);
  // The game has started a frame. After a few, a resumed game counts as going on.
  void frame();

private:
  class Service;
  std::unique_ptr<Service> service_; // null without openSU
};

} // namespace bl2::suspend
