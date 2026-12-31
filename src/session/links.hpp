#pragma once

#include "session/messages.hpp"

#include <lucent/ipv4.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace bl2::session {

// What a guest puts into the address it joins the first copy at, where the game carries it and the original passes over
// it: the key their talk is sealed with, and the port the guest talks from.
struct Invitation {
  std::uint16_t port = 0;
  std::string key; // 64 hexadecimal digits

  // "?name=value", or nothing without a key of this version in it.
  [[nodiscard]] std::string option() const;
  static std::optional<Invitation> in(std::string_view address);
};

// What a copy of the session puts there when it joins another than the first: its number, and the station its player
// goes to.
struct Arrival {
  std::uint32_t copy = 0;
  std::string station;

  [[nodiscard]] std::string option() const;
  static std::optional<Arrival> in(std::string_view address);
};

struct Gone {};
struct Heard {
  std::uint32_t member = 0;
  std::variant<Message, Gone> what;
};

// This copy's talk with the others of its session, beside the game's own connection: on a thread of its own, since a
// copy that loads a region has no frames for a while. Copies are numbered from 1, never twice.
class Links {
public:
  // The first copy's: the guests know its port.
  static std::unique_ptr<Links> first(std::string &error);
  // A guest's, from any port.
  static std::unique_ptr<Links> guest(std::string &error);
  ~Links();
  Links(const Links &) = delete;
  Links &operator=(const Links &) = delete;
  Links(Links &&) = delete;
  Links &operator=(Links &&) = delete;

  // A guest's: talks to the first copy at `address`, and what to join its game with.
  std::pair<std::uint32_t, Invitation> join(std::uint32_t address);
  // The first copy's: a guest has come from `address` with this. The same one again keeps its number.
  std::uint32_t admit(std::uint32_t address, const Invitation &invitation);

  void send(std::uint32_t member, const Message &message);
  // What has been said since, and who is gone.
  std::vector<Heard> take();

private:
  struct State;
  explicit Links(std::unique_ptr<State> state);
  std::unique_ptr<State> state_;
};

} // namespace bl2::session
