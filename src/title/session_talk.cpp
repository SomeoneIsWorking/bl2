#include "title/session_talk.hpp"

#include "title/engine_arrays.hpp"
#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"
#include "title/script_call.hpp"
#include "title/world_objects.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/threads.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include "cpu.h"

#include <lucent/ipv4.h>
#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <utility>

namespace bl2::title {
namespace {

using win32guest::abi::GuestCall;
using win32guest::memory::AddressSpace;
using win32guest::process::Process;
using win32guest::services::load32;
using win32guest::services::store32;

constexpr const char *kGameModule = "Borderlands2.exe";
// Longer than any address with the options the game and this put into it.
constexpr std::uint32_t kLongestText = 2048;

// The ASCII of an engine's string: data, count with the closing zero, room.
std::string text_at(const AddressSpace &memory, std::uint32_t string) {
  std::string text;
  const std::uint32_t data = load32(memory, string);
  const std::uint32_t count = std::min(load32(memory, string + 4), kLongestText);
  for (std::uint32_t i = 0; i + 1 < count; ++i) {
    const std::uint32_t pair = load32(memory, data + (i / 2) * 4);
    const std::uint32_t unit = i % 2 == 0 ? pair & 0xFFFFU : pair >> 16U;
    text += unit < 0x80 ? static_cast<char>(unit) : '?';
  }
  return text;
}

// Who a connection leads to.
std::optional<std::uint32_t> address_of(const Frame &frame, std::uint32_t connection) {
  const AddressSpace &memory = frame.process.memory();
  ParameterBlock block(frame.process);
  const std::uint32_t text = block.put(std::array<std::uint32_t, 3>{});
  const std::uint32_t asks = load32(memory, load32(memory, connection) + exe::NetConnectionMethods_remoteAddress);
  static_cast<void>(frame.process.threads()
                        .running(frame.thread_id)
                        .call_member(asks, connection, std::array<std::uint32_t, 2>{text, 0}));
  const std::optional<std::uint32_t> address = lucent::net::parse_ipv4(text_at(memory, text));
  EngineArrays(frame.process, frame.thread_id).set_words(text, {}, 0);
  return address;
}

} // namespace

std::vector<win32guest::process::GuestOverride> SessionTalk::overrides() {
  win32guest::process::GuestOverride join;
  join.module = kGameModule;
  join.address = exe::NetPendingLevel_Construct;
  join.name = "NetPendingLevel_Construct";
  join.handler = [this](GuestCall &call, Process &process) {
    sets_out(call, process);
  };
  join.stdcall_arguments = 1;
  return {join};
}

void SessionTalk::sets_out(GuestCall &call, Process &process) {
  AddressSpace &memory = process.memory();
  const std::uint32_t url = call.arg(0);
  const std::optional<std::uint32_t> address = lucent::net::parse_ipv4(text_at(memory, url + exe::Url_host));
  if (std::exchange(passes_, false) || !address) {
    continue_past_frame_setup(call, process, exe::NetPendingLevel_Construct);
    return;
  }
  std::string option = std::exchange(joins_with_, {});
  if (option.empty() || links_ == nullptr) { // another session
    std::string error;
    links_ = session::Links::guest(error);
    host_ = {};
    guests_.clear();
    at_.clear();
    held_.clear();
    asks_.clear();
    own_goes_.clear();
    told_.reset();
    if (links_ == nullptr) {
      lucent::error("session", "no talk with the host: {}", error);
      continue_past_frame_setup(call, process, exe::NetPendingLevel_Construct);
      return;
    }
    auto [member, invitation] = links_->join(*address);
    host_ = {.member = member, .address = *address, .invitation = std::move(invitation)};
    option = host_.invitation.option();
  }
  // The options, with one more, for as long as the engine makes its copy of them.
  const std::uint32_t options = url + exe::Url_options;
  const std::array<std::uint32_t, 3> before{
      load32(memory, options), load32(memory, options + 4), load32(memory, options + 8)};
  std::vector<std::uint32_t> words(std::size_t{before[1]} * 3);
  for (std::size_t i = 0; i < words.size(); ++i) {
    words[i] = load32(memory, before[0] + static_cast<std::uint32_t>(i * 4));
  }
  ParameterBlock block(process);
  block.add(words, option.substr(1)); // the engine puts the mark before each
  const std::uint32_t count = before[1] + 1;
  store32(memory, options, block.put(words));
  store32(memory, options + 4, count);
  store32(memory, options + 8, count);
  passes_ = true;
  const std::uint32_t made =
      process.threads()
          .running(call.thread_id())
          .call_member(exe::NetPendingLevel_Construct, call.cpu().reg[kX86pEcx], std::array<std::uint32_t, 1>{url});
  for (std::uint32_t i = 0; i < before.size(); ++i) {
    store32(memory, options + i * 4, before[i]);
  }
  call.ret(made);
}

void SessionTalk::goes_on(const Directions &where) {
  joins_with_ = where.to_first ? host_.invitation.option()
                               : session::Arrival{.copy = number_, .station = where.go.station}.option();
}

SessionTalk::Guest SessionTalk::know(const Frame &frame, std::uint32_t connection, std::vector<Arrived> &arrived) {
  const std::string address = text_at(frame.process.memory(), connection + exe::NetConnection_requestedUrl);
  if (is_guest()) {
    const std::optional<session::Arrival> arrival = session::Arrival::in(address);
    if (!arrival) {
      return {};
    }
    lucent::info("session", "copy {} is here", arrival->copy);
    arrived.push_back({.member = arrival->copy, .station = arrival->station});
    return {.member = arrival->copy};
  }
  const std::optional<std::uint32_t> member = admit(frame, connection, address);
  if (member) {
    lucent::info("session", "copy {} is here", *member);
  }
  return {.member = member};
}

std::optional<std::uint32_t>
SessionTalk::admit(const Frame &frame, std::uint32_t connection, const std::string &address) {
  const auto invitation = session::Invitation::in(address);
  const auto from = invitation ? address_of(frame, connection) : std::nullopt;
  if (!from) {
    return std::nullopt; // the original, or another version
  }
  if (links_ == nullptr) {
    std::string error;
    links_ = session::Links::first(error);
    if (links_ == nullptr) {
      lucent::error("session", "no talk with who joins: {}", error);
      return std::nullopt;
    }
  }
  const std::uint32_t member = links_->admit(*from, *invitation);
  at_[member] = *from;
  return member;
}

std::vector<SessionTalk::Arrived> SessionTalk::look_at(const Frame &frame, std::uint32_t world) {
  const AddressSpace &memory = frame.process.memory();
  std::vector<Arrived> arrived;
  const std::uint32_t network = load32(memory, world + exe::World_netDriver);
  if (network == 0) {
    return arrived;
  }
  const std::vector<std::uint32_t> connections = read_array(memory, network + exe::NetDriver_guests);
  std::erase_if(guests_, [&](const auto &guest) {
    return guest.second.world == world && std::ranges::find(connections, guest.first) == connections.end();
  });
  std::erase_if(joining_, [&](const auto &guest) {
    return guest.second == world && std::ranges::find(connections, guest.first) == connections.end();
  });
  for (const std::uint32_t connection : connections) {
    const std::uint32_t controller = load32(memory, connection + exe::NetConnection_actor);
    if (controller == 0) {
      // The guest waits for an answer from the moment it sets out, and loading may take long.
      if (!is_guest() && !joining_.contains(connection) &&
          admit(frame, connection, text_at(memory, connection + exe::NetConnection_requestedUrl))) {
        joining_[connection] = world;
      }
      continue;
    }
    if (const auto known = guests_.find(connection); known != guests_.end() && known->second.controller == controller) {
      continue;
    }
    guests_.erase(connection);
    Guest guest = know(frame, connection, arrived);
    guest.controller = controller;
    guest.world = world;
    std::erase_if(guests_, [&](const auto &other) {
      return guest.member && other.second.member == guest.member;
    });
    guests_[connection] = guest;
  }
  return arrived;
}

std::optional<SessionTalk::Guest> SessionTalk::guest(std::uint32_t controller) const {
  const auto found = std::ranges::find_if(guests_, [&](const auto &guest) {
    return guest.second.controller == controller && guest.second.member;
  });
  return found == guests_.end() ? std::nullopt : std::optional{found->second};
}

std::optional<SessionTalk::Guest> SessionTalk::guest_numbered(std::uint32_t member) const {
  const auto found = std::ranges::find_if(guests_, [&](const auto &guest) {
    return guest.second.member == member;
  });
  return found == guests_.end() ? std::nullopt : std::optional{found->second};
}

void SessionTalk::tell(const std::vector<session::Region> &holds) {
  const auto same = [](const session::Region &one, const session::Region &other) {
    return one.name == other.name && one.port == other.port;
  };
  if (is_guest() && (!told_ || !std::ranges::equal(holds, *told_, same))) {
    links_->send(host_.member, session::Holds{.regions = holds});
    told_ = holds;
  }
}

void SessionTalk::tell(const session::Step &step) {
  if (is_guest()) {
    links_->send(host_.member, step);
    return;
  }
  for (const auto &[member, address] : at_) {
    links_->send(member, step);
  }
}

std::vector<session::Step> SessionTalk::steps() {
  return std::exchange(steps_, {});
}

void SessionTalk::ask(session::Ask ask) {
  if (is_guest()) {
    links_->send(host_.member, ask);
  } else {
    const std::uint32_t traveller = ask.traveller.value_or(session::kFirstCopy);
    asked(traveller, std::move(ask));
  }
}

void SessionTalk::asked(std::uint32_t member, session::Ask ask) {
  if (member == session::kFirstCopy) { // what it set out for last is of no use any more
    std::erase_if(held_, [](const Holder &holder) {
      return holder.member == session::kFirstCopy;
    });
  }
  asks_.push_back({.member = member, .ask = std::move(ask)});
}

void SessionTalk::forget(std::uint32_t member) {
  std::erase_if(held_, [&](const Holder &holder) {
    return holder.member == member;
  });
  std::erase_if(asks_, [&](const Asked &asked) {
    return asked.member == member;
  });
  for (auto &[connection, guest] : guests_) {
    if (guest.member == member) { // their player may still be here, now as one of the original's
      guest.member.reset();
    }
  }
  at_.erase(member);
}

std::vector<SessionTalk::Directions> SessionTalk::hear() {
  std::vector<Directions> goes;
  goes.reserve(own_goes_.size());
  for (session::Go &go : own_goes_) {
    goes.push_back({.go = std::move(go)});
  }
  own_goes_.clear();
  for (session::Heard &heard : links_ == nullptr ? std::vector<session::Heard>{} : links_->take()) {
    if (std::holds_alternative<session::Gone>(heard.what)) {
      lucent::info("session", "copy {} is gone", heard.member);
      forget(heard.member);
      if (heard.member == host_.member) {
        host_ = {};
        links_.reset();
      }
      continue;
    }
    session::Message message = std::move(std::get<session::Message>(heard.what));
    if (auto *go = std::get_if<session::Go>(&message); go != nullptr && heard.member == host_.member) {
      number_ = go->copy;
      const bool to_first = go->region.port != 0 && go->region.address == 0;
      if (to_first) {
        go->region.address = host_.address;
      }
      goes.push_back({.go = std::move(*go), .to_first = to_first});
    } else if (auto *step = std::get_if<session::Step>(&message)) {
      if (!is_guest()) { // guests talk to the first copy only
        for (const auto &[member, address] : at_) {
          if (member != heard.member) {
            links_->send(member, message);
          }
        }
      }
      steps_.push_back(std::move(*step));
    } else if (is_guest()) {
      lucent::warn("session", "the host said something only a guest says");
    } else if (auto *ask = std::get_if<session::Ask>(&message)) {
      const std::uint32_t traveller = ask->traveller.value_or(heard.member);
      if (traveller == session::kFirstCopy || at_.contains(traveller)) {
        asked(traveller, std::move(*ask));
      }
    } else if (auto *holds = std::get_if<session::Holds>(&message)) {
      std::erase_if(held_, [&](const Holder &holder) {
        return holder.member == heard.member;
      });
      for (session::Region &region : holds->regions) {
        region.address = at_[heard.member];
        held_.push_back({.member = heard.member, .region = std::move(region)});
      }
    }
  }
  return goes;
}

std::vector<SessionTalk::Answered> SessionTalk::answer(const std::vector<session::Region> &own) {
  std::vector<Answered> answers;
  std::erase_if(held_, [&](const Holder &holder) { // it is there
    return holder.member == session::kFirstCopy &&
           std::ranges::find(own, holder.region.name, &session::Region::name) != own.end();
  });
  std::erase_if(asks_, [&](const Asked &asked) {
    Answered answered{.member = asked.member,
                      .go = {.station = asked.ask.station, .region = {.name = asked.ask.region}, .copy = asked.member}};
    const auto mine = std::ranges::find(own, asked.ask.region, &session::Region::name);
    const auto theirs = std::ranges::find_if(held_, [&](const Holder &holder) {
      return holder.region.name == asked.ask.region && holder.member != asked.member;
    });
    if (mine != own.end()) {
      answered.go.region = *mine;
      answered.here = true;
    } else if (theirs != held_.end()) {
      answered.go.region = theirs->region;
    }
    if ((mine != own.end() || theirs != held_.end()) && answered.go.region.port == 0) {
      return false; // still loading, or not open to others yet
    }
    if (answered.go.region.port == 0) { // theirs to open
      held_.push_back({.member = asked.member, .region = {.name = asked.ask.region}});
    }
    if (asked.member == session::kFirstCopy) {
      answered.here = false; // whoever is here already does not ask
      own_goes_.push_back(answered.go);
    } else {
      links_->send(asked.member, answered.go);
    }
    answers.push_back(std::move(answered));
    return true;
  });
  return answers;
}

} // namespace bl2::title
