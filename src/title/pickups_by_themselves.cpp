#include "title/pickups_by_themselves.hpp"

#include "title/engine_objects.hpp"
#include "title/object_flags.hpp"
#include "title/script_call.hpp"
#include "title/worlds.hpp"

#include "win32guest/services/guest_buffers.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

namespace bl2::title {
namespace {

using win32guest::memory::AddressSpace;
using win32guest::services::load32;
using Clock = std::chrono::steady_clock;
using Words = std::vector<std::uint32_t>;

constexpr std::uint32_t kPlayers = 2;
constexpr auto kBetweenLooks = std::chrono::milliseconds(200);
constexpr auto kInView = std::chrono::milliseconds(500); // the box is seen to open and what is in it to lie there

using Place = std::array<float, 3>;

Place place_in(const AddressSpace &memory, std::uint32_t actor) {
  Place place{};
  for (std::uint32_t i = 0; i < place.size(); ++i) {
    place.at(i) = std::bit_cast<float>(load32(memory, actor + exe::AActor_location + i * 4));
  }
  return place;
}

float distance(const Place &from, const Place &to) {
  return std::hypot(to[0] - from[0], to[1] - from[1], to[2] - from[2]);
}

// Where an object holds the interface `name`, as the game's functions want it beside the object; 0 when it has none.
std::uint32_t interface_of(const AddressSpace &memory, std::uint32_t object, std::string_view name) {
  for (std::uint32_t type = load32(memory, object + exe::UObject_class); type != 0;
       type = load32(memory, type + exe::UStruct_super)) {
    const std::uint32_t entries = load32(memory, type + exe::UClass_interfaces);
    const std::uint32_t count = load32(memory, type + exe::UClass_interfaces + 4);
    for (std::uint32_t entry = entries; entry != entries + count * exe::ClassInterface_size;
         entry += exe::ClassInterface_size) {
      if (object_named(memory, load32(memory, entry + exe::ClassInterface_type), name)) {
        const std::uint32_t property = load32(memory, entry + exe::ClassInterface_property);
        return property == 0 ? 0 : object + load32(memory, property + exe::UProperty_offset);
      }
    }
  }
  return 0;
}

class Hand {
public:
  // One look around by the player with this controller, whose region is the current one.
  void look(const Frame &frame, std::uint32_t controller);
  void forget() {
    near_.clear();
  }

private:
  struct Near {
    std::uint32_t pickup = 0;
    Clock::time_point since;
    bool asked = false; // once is enough: whatever says no says it on the screen
  };
  struct Player {
    const Frame &frame;
    std::uint32_t controller;
    std::uint32_t pawn;
  };

  static std::uint32_t ask(const Player &player, std::uint32_t object, std::string_view function, Words words);
  // Whether it is what the game itself takes off the ground, and not for sale.
  static bool comes_by_itself(const AddressSpace &memory, std::uint32_t pickup);
  static bool of_use(const Player &player, std::uint32_t pickup);
  static bool sees(const Player &player, std::uint32_t pickup);

  std::vector<Near> near_;
};

// The word after the parameters `words` once the function has run, which is its answer.
std::uint32_t Hand::ask(const Player &player, std::uint32_t object, std::string_view function, Words words) {
  ParameterBlock block(player.frame.process);
  const auto answer = static_cast<std::uint32_t>(words.size() * 4);
  words.push_back(0);
  const std::uint32_t parameters = block.put(words);
  run_script(player.frame.process, player.frame.thread_id, object, function, parameters);
  return load32(player.frame.process.memory(), parameters + answer);
}

bool Hand::comes_by_itself(const AddressSpace &memory, std::uint32_t pickup) {
  const std::uint32_t item = value_of(memory, pickup, "Inventory");
  if (item == 0 || find_field(memory, item, "DefinitionData") == 0) {
    return false;
  }
  const std::uint32_t definition = value_of(memory, item, "DefinitionData"); // the first of its parts
  if (definition == 0 || find_field(memory, definition, "bPlayerUseItemOnPickup") == 0 ||
      !has_flag(memory, definition, flag_of(memory, definition, "bPlayerUseItemOnPickup")) ||
      !has_flag(memory, definition, flag_of(memory, definition, "bAutomaticallyPickup"))) {
    return false;
  }
  const std::uint32_t base = value_of(memory, pickup, "Base");
  return base == 0 || find_field(memory, base, "NotifyBasedPickupRemoved") == 0; // a vending machine has it
}

// The game's own word, but for one thing: with several players it takes ammo that nobody has room for, since each gets
// some. The conditions of such ammo are its "is filled" attribute and, instead, the number of players.
bool Hand::of_use(const Player &player, std::uint32_t pickup) {
  constexpr std::uint32_t kAny = 1; // one condition is enough
  const AddressSpace &memory = player.frame.process.memory();
  const std::uint32_t item = value_of(memory, pickup, "Inventory");
  if ((ask(player, item, "CanBeUsedBy", {player.pawn}) & 1U) == 0) {
    return false;
  }
  const std::uint32_t definition = value_of(memory, item, "DefinitionData");
  const std::uint32_t conditions = value_of(memory, definition, "OnUseConstraints");
  if ((value_of(memory, definition, "OnUseConstraintsMode") & 0xFFU) != kAny || conditions == 0) {
    return true;
  }
  const std::uint32_t filled = load32(memory, conditions); // a condition begins with its attribute
  return filled == 0 || ask(player, filled, "GetValue", {player.controller, 0, 0}) == 0;
}

// Whether nothing but the box it lies in, whose sides count as closed from every direction, is before the player's
// eyes.
bool Hand::sees(const Player &player, std::uint32_t pickup) {
  constexpr std::size_t kAnswer = 26; // the words of its parameters
  const AddressSpace &memory = player.frame.process.memory();
  Place eyes = place_in(memory, player.pawn);
  eyes[2] += std::bit_cast<float>(value_of(memory, player.pawn, "EyeHeight"));
  Words words; // where and how it hit, to, from; then: no actors but the level's, no extent, no details
  for (const Place &part : {Place{}, Place{}, place_in(memory, pickup), eyes}) {
    std::ranges::transform(part, std::back_inserter(words), [](float value) {
      return std::bit_cast<std::uint32_t>(value);
    });
  }
  words.resize(kAnswer);
  const std::uint32_t hit = ask(player, player.pawn, "Trace", std::move(words));
  return hit == 0 || hit == value_of(memory, pickup, "Base");
}

void Hand::look(const Frame &frame, std::uint32_t controller) {
  const AddressSpace &memory = frame.process.memory();
  const Player player{.frame = frame, .controller = controller, .pawn = value_of(memory, controller, "Pawn")};
  // Without a body, at the wheel or while the game is paused nothing is taken.
  if (player.pawn == 0 || value_of(memory, player.pawn, "InvManager") == 0 ||
      value_of(memory, value_of(memory, controller, "WorldInfo"), "Pauser") != 0) {
    forget();
    return;
  }
  const std::uint32_t globals = ask(player, controller, "GetWillowGlobals", {});
  const std::uint32_t definition = globals == 0 ? 0 : value_of(memory, globals, "TheGlobalsDefinition");
  if (definition == 0) {
    forget();
    return;
  }
  const auto reach = std::bit_cast<float>(value_of(memory, definition, "PlayerInteractionDistance"));
  const Place here = place_in(memory, player.pawn);
  const std::uint32_t list = place_of(memory, globals, "PickupList");
  const std::uint32_t count = load32(memory, list + 4);
  const auto now = Clock::now();
  std::vector<Near> near;
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint32_t pickup = load32(memory, load32(memory, list) + i * 4);
    if (pickup == 0 || distance(here, place_in(memory, pickup)) > reach ||
        !has_flag(memory, pickup, flag_of(memory, pickup, "bPickupable")) || !comes_by_itself(memory, pickup)) {
      continue;
    }
    const auto known = std::ranges::find(near_, pickup, &Near::pickup);
    near.push_back(known == near_.end() ? Near{.pickup = pickup, .since = now} : *known);
  }
  near_ = std::move(near);
  for (Near &item : near_) { // taking one changes the game's list, and what there is still room for
    if (item.asked || now - item.since < kInView || !of_use(player, item.pickup) || !sees(player, item.pickup)) {
      continue;
    }
    item.asked = true;
    // as the button does: the host decides, and shares it with the others
    static_cast<void>(ask(
        player, controller, "ServerPickupSpecific", {item.pickup, interface_of(memory, item.pickup, "IPickupable")}));
  }
}

} // namespace

FrameAction pickups_by_themselves(Worlds &worlds, std::function<bool()> on) {
  struct State {
    std::array<Hand, kPlayers> hands;
    Clock::time_point next;
  };
  return [&worlds, on = std::move(on), state = std::make_shared<State>()](const Frame &frame) {
    const auto now = Clock::now();
    if (now < state->next) {
      return;
    }
    state->next = now + kBetweenLooks;
    AddressSpace &memory = frame.process.memory();
    for (std::uint32_t player = 0; player < kPlayers; ++player) {
      const std::vector<std::uint32_t> controllers = worlds.beside(memory, player);
      Hand &hand = state->hands.at(player);
      if (controllers.empty() || find_field(memory, controllers.front(), "ServerPickupSpecific") == 0 || !on()) {
        hand.forget();
        continue;
      }
      worlds.as_owner(memory, controllers.front(), [&] {
        hand.look(frame, controllers.front());
      });
    }
  };
}

} // namespace bl2::title
