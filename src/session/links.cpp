#include "session/links.hpp"

#include <lucent/log.h>
#include <lucent/p2p/crypto.h>
#include <lucent/p2p/path.h>
#include <lucent/p2p/reliable_link.h>
#include <lucent/udp_socket.h>
#include <lucent/worker.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <deque>
#include <format>
#include <mutex>
#include <span>

namespace bl2::session {
namespace {

using namespace std::chrono_literals;
namespace p2p = lucent::p2p;
using lucent::net::Endpoint;
using lucent::net::UdpSocket;

// Beside the game's own 7777 and those after it, one for each region a copy holds.
constexpr std::uint16_t kFirstCopysPort = 7790;
constexpr std::string_view kOption = "?bl2port=1.";
constexpr std::string_view kArrivalOption = "?bl2copy=1.";
constexpr std::size_t kKeyDigits = p2p::crypto::kKeyBytes * 2;
constexpr std::uint8_t kMessage = 1;
constexpr std::size_t kLongestMessage = 4096;
constexpr std::size_t kMostWaiting = 256;
constexpr auto kTurn = 10ms;
// The first copy answers once the game has the guest's address, which its own loading may hold up.
constexpr auto kFirstWord = 60s;

p2p::LinkCaps caps() {
  p2p::LinkCaps caps{};
  caps[kMessage] = kLongestMessage;
  return caps;
}

std::string hexadecimal(std::span<const std::uint8_t> bytes) {
  std::string text;
  for (const std::uint8_t byte : bytes) {
    text += std::format("{:02x}", byte);
  }
  return text;
}

p2p::crypto::Bytes bytes_in(std::string_view hexadecimal) {
  p2p::crypto::Bytes bytes(hexadecimal.size() / 2);
  for (std::size_t i = 0; i < bytes.size(); ++i) {
    std::from_chars(hexadecimal.data() + i * 2, hexadecimal.data() + i * 2 + 2, bytes[i], 16);
  }
  return bytes;
}

// One copy's part of the socket that all of them talk through.
class Lane final : public p2p::Path {
public:
  Lane(const UdpSocket &socket, Endpoint other) : socket_(socket), other_(other) {}

  p2p::Backend backend() const noexcept override {
    return p2p::Backend::Direct;
  }
  std::uint16_t port() const noexcept override {
    return socket_.port();
  }
  bool send(const p2p::PathAddress &to, std::string_view bytes) override {
    const std::optional<Endpoint> endpoint = to.endpoint();
    return endpoint && socket_.send(*endpoint, bytes);
  }
  std::optional<std::size_t>
  receive(std::span<char> buffer, p2p::PathAddress &from, std::chrono::milliseconds /*wait*/) override {
    if (waiting_.empty() || waiting_.front().size() > buffer.size()) {
      return std::nullopt;
    }
    const std::string datagram = std::move(waiting_.front());
    waiting_.pop_front();
    std::ranges::copy(datagram, buffer.begin());
    from = p2p::PathAddress::from(other_);
    return datagram.size();
  }

  [[nodiscard]] const Endpoint &other() const {
    return other_;
  }
  void came(std::string_view datagram) {
    if (waiting_.size() < kMostWaiting) {
      waiting_.emplace_back(datagram);
    }
  }

private:
  const UdpSocket &socket_;
  Endpoint other_;
  std::deque<std::string> waiting_;
};

struct Member {
  std::uint32_t number;
  std::string key;
  p2p::crypto::Bytes sends;
  p2p::crypto::Bytes receives;
  Lane lane;
  p2p::ReliableLink link;
  std::chrono::steady_clock::time_point since = std::chrono::steady_clock::now();

  Member(std::uint32_t number, const UdpSocket &socket, Endpoint other, const std::string &key, bool first)
      : number(number), key(key), sends(side(key, first ? "first" : "guest")),
        receives(side(key, first ? "guest" : "first")), lane(socket, other),
        link(lane, p2p::PathAddress::from(other), {.send = sends, .receive = receives}, caps()) {}

  static p2p::crypto::Bytes side(const std::string &key, std::string_view who) {
    return p2p::crypto::hkdf_sha256(bytes_in(key), p2p::crypto::bytes_of("bl2 session 1"), who, p2p::crypto::kKeyBytes);
  }
};

} // namespace

std::string Invitation::option() const {
  return std::format("{}{}.{}", kOption, port, key);
}

std::optional<Invitation> Invitation::in(std::string_view address) {
  const std::size_t at = address.find(kOption);
  if (at == std::string_view::npos) {
    return std::nullopt;
  }
  const std::string_view text = address.substr(at + kOption.size());
  Invitation invitation;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), invitation.port);
  const auto digits = static_cast<std::size_t>(end - text.data());
  if (error != std::errc{} || invitation.port == 0 || text.size() < digits + 1 + kKeyDigits || text[digits] != '.') {
    return std::nullopt;
  }
  invitation.key = text.substr(digits + 1, kKeyDigits);
  const auto is_digit = [](char letter) {
    return (letter >= '0' && letter <= '9') || (letter >= 'a' && letter <= 'f');
  };
  return std::ranges::all_of(invitation.key, is_digit) ? std::optional{invitation} : std::nullopt;
}

std::string Arrival::option() const {
  return std::format("{}{}.{}", kArrivalOption, copy, station);
}

std::optional<Arrival> Arrival::in(std::string_view address) {
  const std::size_t at = address.find(kArrivalOption);
  if (at == std::string_view::npos) {
    return std::nullopt;
  }
  const std::string_view text = address.substr(at + kArrivalOption.size());
  Arrival arrival;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), arrival.copy);
  const auto digits = static_cast<std::size_t>(end - text.data());
  if (error != std::errc{} || digits == text.size() || text[digits] != '.') {
    return std::nullopt;
  }
  const std::string_view rest = text.substr(digits + 1);
  arrival.station = rest.substr(0, rest.find('?'));
  return arrival.station.empty() ? std::nullopt : std::optional{arrival};
}

struct Links::State {
  State(UdpSocket socket, bool first) : socket(std::move(socket)), first(first) {}

  void run(const lucent::StopToken &stop) {
    std::vector<char> buffer(lucent::net::kLargestDatagram);
    while (!stop.stop_requested()) {
      Endpoint from;
      std::optional<std::size_t> length = socket.receive(buffer, from, kTurn);
      const std::scoped_lock lock(mutex);
      while (length) {
        for (const std::unique_ptr<Member> &member : members) {
          if (member->lane.other() == from) {
            member->lane.came({buffer.data(), *length});
          }
        }
        length = socket.receive(buffer, from, 0ms);
      }
      std::erase_if(members, [&](const std::unique_ptr<Member> &member) {
        return !pump(*member);
      });
    }
  }

  // False once the copy is gone.
  bool pump(Member &member) {
    member.link.pump(0ms);
    while (std::optional<p2p::LinkMessage> message = member.link.take()) {
      std::optional<Message> read = read_message(message->body);
      if (!read) {
        lucent::warn("session", "copy {} said something this version does not know", member.number);
      } else if (heard.size() < kMostWaiting) {
        heard.push_back({.member = member.number, .what = std::move(*read)});
      }
    }
    const bool starts =
        !first && !member.link.round_trip() && std::chrono::steady_clock::now() - member.since < kFirstWord;
    if ((starts || !member.link.silent()) && !member.link.broken()) {
      return true;
    }
    heard.push_back({.member = member.number, .what = Gone{}});
    return false;
  }

  std::uint32_t add(Endpoint other, const std::string &key) {
    members.push_back(std::make_unique<Member>(++last, socket, other, key, first));
    return last;
  }

  UdpSocket socket;
  bool first;
  std::mutex mutex; // guards what follows
  std::vector<std::unique_ptr<Member>> members;
  std::vector<Heard> heard;
  std::uint32_t last = 0;
  lucent::Worker worker; // last, so it ends before the rest goes
};

Links::Links(std::unique_ptr<State> state) : state_(std::move(state)) {
  state_->worker = lucent::Worker([state = state_.get()](const lucent::StopToken &stop) {
    state->run(stop);
  });
}
Links::~Links() = default;

std::unique_ptr<Links> Links::first(std::string &error) {
  std::optional<UdpSocket> socket = UdpSocket::bind(kFirstCopysPort, error);
  return socket ? std::unique_ptr<Links>(new Links(std::make_unique<State>(std::move(*socket), true))) : nullptr;
}

std::unique_ptr<Links> Links::guest(std::string &error) {
  std::optional<UdpSocket> socket = UdpSocket::bind(0, error);
  return socket ? std::unique_ptr<Links>(new Links(std::make_unique<State>(std::move(*socket), false))) : nullptr;
}

std::pair<std::uint32_t, Invitation> Links::join(std::uint32_t address) {
  const Invitation invitation{.port = state_->socket.port(),
                              .key = hexadecimal(p2p::crypto::random_bytes(p2p::crypto::kKeyBytes))};
  const std::scoped_lock lock(state_->mutex);
  return {state_->add({.address = address, .port = kFirstCopysPort}, invitation.key), invitation};
}

std::uint32_t Links::admit(std::uint32_t address, const Invitation &invitation) {
  const std::scoped_lock lock(state_->mutex);
  for (const std::unique_ptr<Member> &member : state_->members) {
    if (member->key == invitation.key) {
      return member->number;
    }
  }
  return state_->add({.address = address, .port = invitation.port}, invitation.key);
}

void Links::send(std::uint32_t member, const Message &message) {
  const std::scoped_lock lock(state_->mutex);
  for (const std::unique_ptr<Member> &each : state_->members) {
    if (each->number == member) {
      each->link.send(kMessage, write_message(message));
    }
  }
}

std::vector<Heard> Links::take() {
  const std::scoped_lock lock(state_->mutex);
  return std::exchange(state_->heard, {});
}

} // namespace bl2::session
