#pragma once

#include "title/behavior_numbers.hpp"
#include "title/every_frame.hpp"
#include "title/loading_half.hpp"
#include "title/playing_alone.hpp"
#include "title/region_sound.hpp"
#include "title/session_talk.hpp"
#include "title/shared_missions.hpp"
#include "title/travel_rules.hpp"
#include "title/world_objects.hpp"

#include "win32guest/process/guest_overrides.hpp"
#include "win32guest/process/process.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace bl2::title {

// The regions the players at this machine are in, in one game (plan 0053). The engine works on one world at a time;
// this holds the others beside it and has each frame run and draw every one of them, with the players who are there.
class Worlds {
public:
  // `apart` says whether whoever travels goes alone; otherwise a journey takes everyone along, as in the original.
  explicit Worlds(std::function<bool()> apart) : apart_(std::move(apart)) {}

  // Must outlive the process.
  std::vector<win32guest::process::GuestOverride> overrides();
  void before_frame(const Frame &frame);

  // Sends a player of a shared screen, 0 or 1, to a travel station by its definition's name, as the game's own fast
  // travel and level doors do. Throws std::runtime_error when there is no such player or station.
  void send(const Frame &frame, std::uint32_t player, std::string_view station);

  // Does `work` in the region of whoever `object` belongs to: a LocalPlayer, its controller, or a HUD or menu.
  void as_owner(win32guest::memory::AddressSpace &memory, std::uint32_t object, const std::function<void()> &work);
  // A GearboxDialogComponent's turn.
  void speaks(const Frame &frame, std::uint32_t component) {
    sound_.speaks(frame, component);
  }
  // The controllers of everyone in the region of a player, counted from 0, theirs first.
  [[nodiscard]] std::vector<std::uint32_t> beside(const win32guest::memory::AddressSpace &memory,
                                                  std::uint32_t player) const;
  // Whether that player is in the region whose turn it is.
  [[nodiscard]] bool has_turn(const win32guest::memory::AddressSpace &memory, std::uint32_t player) const;
  // For an override of a function of the game's window that takes input: what a key does at once, it does in the region
  // of the player with this controller. True when the function has run there.
  bool take_input(win32guest::abi::GuestCall &call, win32guest::process::Process &process, std::uint32_t function);

  // Without the talk with other copies of the game: their connections do not outlast a suspension.
  void save(win32guest::state::Writer &out) const;
  void load(win32guest::state::Reader &in);

private:
  using GuestCall = win32guest::abi::GuestCall;
  using Process = win32guest::process::Process;
  using AddressSpace = win32guest::memory::AddressSpace;

  // What of the engine belongs to a world while it is not the current one.
  struct Held {
    std::uint32_t world = 0;
    std::string region;
    std::array<std::uint32_t, 3> next_maps{};
    std::array<std::uint32_t, 2> first_map{};
    bool pause_lent = false; // it is paused because another one is
  };
  struct Journey {
    std::uint32_t player = 0;  // a LocalPlayer
    std::uint32_t station = 0; // a TravelStationDefinition
    std::string region;
  };

  // A player asks for a station; false when the original's own way is right.
  bool journey_asked(GuestCall &call, Process &process);
  void set_out(const Frame &frame, const Journey &journey);
  void load_map(GuestCall &call, Process &process);
  void join(const Frame &frame, const Journey &journey, std::size_t target);
  // The player's body and controller are gone from the region they leave.
  void take_out(const Frame &frame, std::uint32_t player);
  // A region nobody is in any more.
  void take_down(const Frame &frame, std::size_t index);
  // The current world's levels, and only those, go: the streaming of textures and the like forgets them, and the
  // engine's clean-up clears every reference to what is in them.
  void forget_levels(Process &process, std::uint32_t thread_id);
  // The world `index` is asked for another map altogether, the main menu's: it is the only one from here on.
  void keep_only(const Frame &frame, std::size_t index);
  void end_when_together(const Frame &frame);
  // What one player does for a mission counts for whoever is at the same step of it elsewhere.
  void share_missions(const Frame &frame);
  // A pause is everybody's: its menu lies over the whole screen.
  void share_pause(const Frame &frame);
  void tell_sound(const Frame &frame);
  void finish_arrivals(const Frame &frame);

  // The copies of one session, each with regions of its own; what follows is about those of other machines.
  void share_regions(const Frame &frame);
  // The regions this copy holds, each open to the network from now on.
  std::vector<session::Region> own_regions(const Frame &frame);
  void open_to_network(const Frame &frame, std::uint32_t world);
  // Has the engine send the guests of a world what is in it, whatever its map is called here.
  void keep_guests_in(const Frame &frame, std::uint32_t world);
  // A player of another machine asks for a station; false when the original's own way is right.
  bool guest_asks(const Frame &frame, std::uint32_t controller, std::uint32_t station);
  // This copy's player goes where the first copy says.
  void go_to(const Frame &frame, const SessionTalk::Directions &where);
  // Somebody who comes from another copy's region, or their own, to a station here.
  struct Expected {
    std::uint32_t member = 0;
    std::string station;
    bool left = false; // the region they were in
  };
  // True once they are there, or will not come.
  bool place(const Frame &frame, Expected &expected);

  // Runs a member function that works on the current world once for every world, each with its own players.
  void run_in_each(GuestCall &call, Process &process, std::uint32_t function, std::vector<std::uint32_t> arguments);
  // The picture: every region with its players' parts of it.
  void draw_each(GuestCall &call, Process &process);
  // The parts of it whose players are on their way.
  void draw_loading(const Frame &frame, std::uint32_t canvas);
  // Everyone who plays at this machine, whomever the engine's list holds at the moment.
  [[nodiscard]] std::vector<std::uint32_t> everyone(const AddressSpace &memory) const;
  // Does `work` while the engine's list of players holds only these.
  template <typename Work> void with_only(AddressSpace &memory, const std::vector<std::uint32_t> &players, Work work);
  // And while it holds all of them, in a region's turn too.
  template <typename Work> void with_everyone(AddressSpace &memory, Work work);
  // The LocalPlayer a HUD or menu belongs to, or 0.
  [[nodiscard]] std::uint32_t player_of_movie(const AddressSpace &memory, std::uint32_t movie) const;
  template <typename Work> void in_world(AddressSpace &memory, std::size_t index, Work work);
  void make_current(AddressSpace &memory, std::size_t index);
  // The world of the player a HUD or menu belongs to becomes the current one.
  void enter_movies_world(AddressSpace &memory, std::uint32_t movie);
  // How many players of a world come before this one.
  [[nodiscard]] std::uint32_t place_among(const AddressSpace &memory, std::uint32_t player, const Held &region) const;
  [[nodiscard]] std::size_t index_of(std::uint32_t world) const;
  [[nodiscard]] std::uint32_t world_of(const AddressSpace &memory, std::uint32_t player) const;
  [[nodiscard]] std::vector<std::uint32_t> players_of(const std::vector<std::uint32_t> &all, std::uint32_t world) const;
  // Whether somebody other than `leaves`, a LocalPlayer or 0, is in it, at this machine or as a guest.
  [[nodiscard]] bool has_anyone(const AddressSpace &memory, std::uint32_t world, std::uint32_t leaves = 0) const;
  // Whether a world's map is still on its way; the engine puts it into the current world.
  [[nodiscard]] bool arrives(const Frame &frame, std::uint32_t world) const;

  std::function<bool()> apart_;
  TravelRules rules_;
  PlayingAlone playing_alone_;
  RegionSound sound_;
  SharedMissions missions_;
  BehaviorNumbers numbers_;
  SessionTalk talk_;
  std::vector<Expected> expected_;
  std::uint32_t closed_ = 0;  // a world that could not be opened to the network
  std::uint32_t leaving_ = 0; // the world this copy lets go of, to join another copy's
  std::vector<Held> worlds_;  // empty while all are in one region
  std::size_t current_ = 0;
  std::vector<std::uint32_t> players_;                        // all of them, while the engine's list is shortened
  std::unordered_map<std::uint32_t, std::uint32_t> world_of_; // by LocalPlayer
  std::vector<Journey> asked_;
  std::optional<Journey> journey_;    // the engine is asked to load its map
  std::vector<Journey> arrivals_;     // the player waits for a body, to be taken to the station
  std::vector<Traveller> travelling_; // until they have a body in the other region
  std::uint32_t arriving_ = 0;        // a world
  std::uint32_t renamed_ = 0;         // how often a loader map was given another name
  bool nested_ = false;               // the engine's own function is running for one world
  bool keeps_picture_ = false;        // another region's part of the picture is there already
  bool more_to_draw_ = false;         // and one is still to come
  bool movies_ = false;               // the HUDs and menus are kept up to date
  bool passes_ = false;               // the function overridden is about to be run for its movie
  bool welcomes_ = false;             // the same for the engine's welcome to a guest
  bool goes_ = false;                 // a region is being freed
};

template <typename Work>
void Worlds::with_only(AddressSpace &memory, const std::vector<std::uint32_t> &players, Work work) {
  std::vector<std::uint32_t> listed = read_players(memory);
  std::vector<std::uint32_t> before = std::exchange(players_, everyone(memory));
  write_players(memory, players);
  work();
  // Whoever left the game meanwhile stays gone.
  const std::vector<std::uint32_t> still = read_players(memory);
  const auto left = [&](std::uint32_t player) {
    return std::ranges::find(players, player) != players.end() && std::ranges::find(still, player) == still.end();
  };
  std::erase_if(listed, left);
  std::erase_if(before, left);
  write_players(memory, listed);
  players_ = std::move(before);
}

template <typename Work> void Worlds::with_everyone(AddressSpace &memory, Work work) {
  std::vector<std::uint32_t> listed = read_players(memory);
  std::vector<std::uint32_t> before = std::exchange(players_, {});
  write_players(memory, before.empty() ? listed : before);
  work();
  const std::vector<std::uint32_t> still = read_players(memory);
  const auto left = [&](std::uint32_t player) {
    return std::ranges::find(still, player) == still.end();
  };
  std::erase_if(listed, left);
  std::erase_if(before, left);
  write_players(memory, listed);
  players_ = std::move(before);
}

// With nobody apart there is one world, and it is current.
template <typename Work> void Worlds::in_world(AddressSpace &memory, std::size_t index, Work work) {
  if (worlds_.empty()) {
    work();
    return;
  }
  const std::size_t before = current_;
  const std::uint32_t sounds = sound_.now_in();
  make_current(memory, index);
  sound_.in(worlds_[index].world);
  with_only(memory, players_of(everyone(memory), worlds_[index].world), work);
  sound_.in(sounds);
  make_current(memory, before);
}

} // namespace bl2::title
