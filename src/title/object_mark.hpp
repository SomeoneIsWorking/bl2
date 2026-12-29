#pragma once

#include "win32guest/process/guest_overrides.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace bl2::title {

// The engine's objects as its cleanup finds them. About once a minute it marks every object nothing refers to any more,
// so that they can be freed; it follows every reference in the game for that, on one thread, while the picture stands.
struct MarkedObjects {
  std::uint8_t *memory = nullptr; // where guest address 0 lies
  std::uint32_t objects = 0;      // the table's addresses of them
  std::uint32_t first = 0;        // those before it stay for good and are not looked at
  std::uint32_t count = 0;
  std::uint32_t permanent_begin = 0; // where the ones that stay lie
  std::uint32_t permanent_end = 0;
  std::uint32_t class_class = 0; // the class of classes
  std::uint32_t keep_low = 0;    // the flags that keep an object; all ones keeps every one
  std::uint32_t keep_high = 0;
};

// The mark in two steps on several threads, with what only the game's own code can do left to the caller between them.
class ObjectMark {
public:
  explicit ObjectMark(const MarkedObjects &objects);

  // Sorts all objects into those kept whatever refers to them and those unreachable until something does.
  void sort();
  // Of the sorted ones: objects that answer for themselves whether they are being destroyed (then `settle` each), and
  // classes whose list of references is not made yet.
  [[nodiscard]] const std::vector<std::uint32_t> &unsettled() const {
    return unsettled_;
  }
  void settle(std::uint32_t object, bool being_destroyed);
  [[nodiscard]] const std::vector<std::uint32_t> &unread_classes() const {
    return unread_classes_;
  }

  // Follows the references of all that were reached and not yet followed; references to an object being destroyed are
  // emptied. Returns the objects on the way that hold references only their own code knows.
  std::vector<std::uint32_t> follow();
  // An object such code found.
  void reach(std::uint32_t object) {
    reached_.push_back(object);
  }

  // How many objects there are, how many references were emptied.
  [[nodiscard]] std::uint32_t looked_at() const {
    return looked_at_;
  }
  [[nodiscard]] std::size_t emptied() const {
    return emptied_;
  }

private:
  MarkedObjects objects_;
  std::vector<std::uint32_t> reached_;
  std::vector<std::uint32_t> unsettled_;
  std::vector<std::uint32_t> unread_classes_;
  std::uint32_t looked_at_ = 0;
  std::size_t emptied_ = 0;
};

// Puts it in place of the game's own; with `check` the game's runs after it each time, and a difference is an error in
// the log. Requires the retail build (require_retail_build).
win32guest::process::GuestOverride object_mark_override(bool check);

} // namespace bl2::title
