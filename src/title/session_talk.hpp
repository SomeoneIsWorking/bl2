#pragma once

#include "session/links.hpp"
#include "title/every_frame.hpp"

#include "win32guest/process/guest_overrides.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace bl2::title {

// The talk of the copies in one session (plan 0053), as the game's own connections bring it about: whoever joins puts
// the key for it into the address, and the first copy finds it there. The first copy keeps the list of who holds which
// region.
class SessionTalk {
public:
  // Must outlive the process.
  std::vector<win32guest::process::GuestOverride> overrides();

  // A copy that joined a world of this one, and its player there.
  struct Guest {
    std::optional<std::uint32_t> member; // its number in the session; nothing when it takes no part
    std::uint32_t controller = 0;
    std::uint32_t world = 0;
  };
  // Looks who has joined `world`: whoever is new there and has yet to be taken to the station they came for.
  struct Arrived {
    std::uint32_t member = 0;
    std::string station;
  };
  std::vector<Arrived> look_at(const Frame &frame, std::uint32_t world);
  [[nodiscard]] std::optional<Guest> guest(std::uint32_t controller) const;
  [[nodiscard]] std::optional<Guest> guest_numbered(std::uint32_t member) const;

  // Whether that copy is still in the session.
  [[nodiscard]] bool knows(std::uint32_t member) const {
    return at_.contains(member) || guest_numbered(member).has_value();
  }
  // Whether there is anybody to talk to.
  [[nodiscard]] bool active() const {
    return links_ != nullptr;
  }
  // Whether this copy joined another that takes part.
  [[nodiscard]] bool is_guest() const {
    return host_.member != 0;
  }
  // Whether another copy takes part, wherever its player is.
  [[nodiscard]] bool has_others() const {
    return is_guest() || !at_.empty();
  }
  // Where this copy's player was told to go.
  struct Directions {
    session::Go go;
    bool to_first = false; // to a region of the first copy
  };
  // The next address this copy joins is that one.
  void goes_on(const Directions &where);
  // Tells the first copy which regions this one holds, when that has changed.
  void tell(const std::vector<session::Region> &holds);
  void tell_again() {
    told_.reset();
  }
  // Asks for a region for this copy's player, or for the one of another copy who is in a region here.
  void ask(session::Ask ask);

  // Guests' questions that can be answered, given the regions this copy holds itself, and the answer that was given to
  // each; a question about a region that is loading waits.
  struct Answered {
    std::uint32_t member = 0;
    session::Go go;
    bool here = false; // to a region of this copy
  };
  std::vector<Answered> answer(const std::vector<session::Region> &own);
  // Tells every other copy what was counted for a mission here, and what was counted elsewhere since this was asked
  // last.
  void tell(const session::Step &step);
  std::vector<session::Step> steps();

  // Where this copy's player was told to go, with the address of whoever holds it filled in.
  std::vector<Directions> hear();

private:
  struct Asked {
    std::uint32_t member = 0;
    session::Ask ask;
  };
  struct Host {
    std::uint32_t member = 0; // 0 for nobody
    std::uint32_t address = 0;
    session::Invitation invitation;
  };
  struct Holder {
    std::uint32_t member = 0;
    session::Region region;
  };

  void sets_out(win32guest::abi::GuestCall &call, win32guest::process::Process &process);
  void forget(std::uint32_t member);
  void asked(std::uint32_t member, session::Ask ask);
  // Whoever has joined with this address, asked for by its copy; what to do about them goes to `arrived`.
  Guest know(const Frame &frame, std::uint32_t connection, std::vector<Arrived> &arrived);
  // The first copy's: takes up the talk with whoever joins with this address, or nothing.
  std::optional<std::uint32_t> admit(const Frame &frame, std::uint32_t connection, const std::string &address);

  std::unique_ptr<session::Links> links_;
  Host host_;                                                // of a guest
  std::unordered_map<std::uint32_t, Guest> guests_;          // by their connection
  std::unordered_map<std::uint32_t, std::uint32_t> joining_; // guests who still load: the world, by their connection
  std::unordered_map<std::uint32_t, std::uint32_t> at_;      // the address of each member
  std::vector<Holder> held_;                                 // by the others
  std::vector<Asked> asks_;
  std::optional<std::vector<session::Region>> told_;
  std::vector<session::Go> own_goes_; // the first copy's answers to itself
  std::vector<session::Step> steps_;
  std::uint32_t number_ = session::kFirstCopy; // of this copy
  std::string joins_with_;                     // what it puts into the next address, one of the same session
  bool passes_ = false;                        // the function overridden is about to be run
};

} // namespace bl2::title
