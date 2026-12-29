#include "title/object_mark.hpp"

#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/process.hpp"

#include "cpu.h"

#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <utility>

namespace bl2::title {
namespace {

// UObject.flags, the low word
constexpr std::uint32_t kRoot = 0x4000;        // stays whatever refers to it
constexpr std::uint32_t kClassIsRead = 0x1000; // on a class: its list of references is made
// and the high one
constexpr std::uint32_t kUnreachable = 0x2;
constexpr std::uint32_t kBeingDestroyed = 0x20000000;
// Actor.destroyFlags
constexpr std::uint8_t kActorIsDeleted = 0x10;

constexpr std::uint32_t kAll = 0xffffffff;

// More threads than this wait for each other's memory more than they help.
constexpr unsigned kMostThreads = 4;
// So many objects are worth another thread, and so many are handed over at once at least.
constexpr std::size_t kWorthSharing = 128;

unsigned threads_for(std::size_t objects) {
  const unsigned allowed = std::clamp(std::thread::hardware_concurrency() / 2, 1U, kMostThreads);
  return static_cast<unsigned>(std::min<std::size_t>(allowed, 1 + objects / kWorthSharing));
}

// `work(0)` on this thread and the others beside it.
template <typename Work> void on_threads(unsigned count, const Work &work) {
  std::vector<std::jthread> others;
  others.reserve(count - 1);
  for (unsigned i = 1; i < count; ++i) {
    others.emplace_back([&work, i] {
      work(i);
    });
  }
  work(0);
}

class Memory {
public:
  explicit Memory(std::uint8_t *base) : base_(base) {}

  [[nodiscard]] std::uint32_t &word(std::uint32_t address) const {
    return *reinterpret_cast<std::uint32_t *>(base_ + address);
  }
  [[nodiscard]] std::uint8_t byte(std::uint32_t address) const {
    return base_[address];
  }
  [[nodiscard]] std::atomic_ref<std::uint32_t> flags(std::uint32_t object) const {
    return std::atomic_ref(word(object + exe::UObject_flagsHigh));
  }
  [[nodiscard]] std::uint32_t method(std::uint32_t object, std::uint32_t slot) const {
    return word(word(object) + slot);
  }
  void prefetch(std::uint32_t address) const {
    __builtin_prefetch(base_ + address);
  }

private:
  std::uint8_t *base_;
};

// Whether the object is being destroyed, by the answers the game's classes share; nullopt for one with its own.
std::optional<bool> being_destroyed(const Memory &memory, std::uint32_t object) {
  while (true) {
    const bool flagged = (memory.flags(object).load(std::memory_order_relaxed) & kBeingDestroyed) != 0;
    switch (memory.method(object, exe::UObjectMethods_isPendingKill)) {
    case exe::UObject_IsPendingKill:
      return flagged;
    case exe::Actor_IsPendingKill:
      return flagged || (memory.byte(object + exe::Actor_destroyFlags) & kActorIsDeleted) != 0;
    case exe::Component_IsPendingKill: // goes with its owner
      object = flagged ? 0 : memory.word(object + exe::Component_owner);
      if (object == 0) {
        return flagged;
      }
      break;
    case exe::Subobject_IsPendingKill: // goes with what it is in
      if (flagged) {
        return true;
      }
      object = memory.word(object + exe::UObject_outer);
      break;
    default:
      return flagged ? std::optional(true) : std::nullopt;
    }
  }
}

// Objects to follow, handed between threads. Everything is done once every thread waits for more.
class Shared {
public:
  Shared(std::vector<std::uint32_t> first, unsigned threads) : threads_(threads) {
    const std::size_t each = first.size() / threads + 1;
    for (std::size_t at = 0; at < first.size(); at += each) {
      const auto from = first.begin() + static_cast<std::ptrdiff_t>(at);
      parts_.emplace_back(from, from + static_cast<std::ptrdiff_t>(std::min(each, first.size() - at)));
    }
  }

  // False when there is no more.
  bool take(std::vector<std::uint32_t> &into) {
    std::unique_lock lock(mutex_);
    ++waiting_;
    if (waiting_ == threads_ && parts_.empty()) {
      more_.notify_all();
      return false;
    }
    more_.wait(lock, [&] {
      return !parts_.empty() || waiting_ == threads_;
    });
    if (parts_.empty()) {
      return false;
    }
    --waiting_;
    into = std::move(parts_.back());
    parts_.pop_back();
    return true;
  }
  [[nodiscard]] bool wanted() const {
    return waiting_.load(std::memory_order_relaxed) != 0;
  }
  // The older half: what hangs on it tends to be more.
  void give_half(std::vector<std::uint32_t> &from) {
    const auto middle = from.begin() + static_cast<std::ptrdiff_t>(from.size() / 2);
    std::vector<std::uint32_t> half(from.begin(), middle);
    from.erase(from.begin(), middle);
    {
      const std::scoped_lock lock(mutex_);
      parts_.push_back(std::move(half));
    }
    more_.notify_one();
  }

private:
  std::mutex mutex_;
  std::condition_variable more_;
  std::vector<std::vector<std::uint32_t>> parts_;
  std::atomic<unsigned> waiting_{0};
  unsigned threads_;
};

// One thread that follows references. A class lists where its objects hold theirs in tokens, 32 bits each: from the low
// end the number of arrays of structures that end with it, its kind, and the field's offset.
class Follower {
public:
  Follower(const MarkedObjects &objects, Shared &shared)
      : objects_(objects), memory_(objects.memory), shared_(shared) {}

  void run() {
    while (shared_.take(reached_)) {
      while (true) {
        if (reached_.empty()) {
          for (Reference &reference : ahead_) {
            resolve(std::exchange(reference, {}));
          }
          if (reached_.empty()) {
            break;
          }
        }
        const std::uint32_t object = reached_.back();
        reached_.pop_back();
        follow(object);
        if (reached_.size() > kWorthSharing && shared_.wanted()) {
          shared_.give_half(reached_);
        }
      }
    }
  }

  [[nodiscard]] const std::vector<std::uint32_t> &with_own_code() const {
    return with_own_code_;
  }
  [[nodiscard]] std::size_t emptied() const {
    return emptied_;
  }

private:
  enum Kind : std::uint8_t {
    kObject = 1,
    kLastingObject = 2, // stays although the object is being destroyed
    kObjects = 3,       // an array
    kStructures = 4,    // an array of them: the size of one, then where the list goes on when there is none
    kFixedArray = 5,    // the size of one, then how many
    kEnd = 6,
    kScriptDelegate = 7, // an object and a function's name
  };
  struct Reference {
    std::uint32_t at = 0;
    std::uint32_t object = 0;
    bool lasting = false;
  };
  // An array of structures it is in; the first level is the object itself.
  struct Level {
    std::uint32_t structure = 0;
    std::uint32_t size = 0;
    std::int32_t left = 0;
    std::uint32_t tokens = 0; // where one structure's begin
  };
  static constexpr std::size_t kMostLevels = 128; // the game's own room

  void follow(std::uint32_t object);

  void refer(std::uint32_t at, bool lasting = false) {
    const std::uint32_t object = memory_.word(at);
    if (object == 0 || (object >= objects_.permanent_begin && object < objects_.permanent_end)) {
      return;
    }
    // The flags come from memory nothing has touched lately: a few references later they are there.
    memory_.prefetch(object + exe::UObject_flagsHigh);
    resolve(std::exchange(ahead_.at(next_), {.at = at, .object = object, .lasting = lasting}));
    next_ = (next_ + 1) % ahead_.size();
  }
  void resolve(const Reference &reference) {
    if (reference.object == 0) {
      return;
    }
    const std::atomic_ref<std::uint32_t> flags = memory_.flags(reference.object);
    const std::uint32_t now = flags.load(std::memory_order_relaxed);
    if (!reference.lasting && (now & kBeingDestroyed) != 0) {
      memory_.word(reference.at) = 0;
      ++emptied_;
    } else if ((now & kUnreachable) != 0 &&
               (flags.fetch_and(~kUnreachable, std::memory_order_relaxed) & kUnreachable) != 0) {
      reached_.push_back(reference.object);
    }
  }

  const MarkedObjects &objects_;
  Memory memory_;
  Shared &shared_;
  std::vector<std::uint32_t> reached_;
  std::vector<std::uint32_t> with_own_code_;
  std::array<Reference, 16> ahead_{};
  std::size_t next_ = 0;
  std::array<Level, kMostLevels> levels_{};
  std::size_t emptied_ = 0;
};

void Follower::follow(std::uint32_t object) {
  if (memory_.method(object, exe::UObjectMethods_addReferencedObjects) != exe::UObject_AddReferencedObjects) {
    with_own_code_.push_back(object);
  }
  const std::uint32_t list = memory_.word(object + exe::UObject_class) + exe::UClass_referenceTokens;
  const std::uint32_t tokens = memory_.word(list + exe::Array_data);
  const std::uint32_t count = memory_.word(list + exe::Array_count);
  const auto token_at = [&](std::uint32_t index) {
    return memory_.word(tokens + index * 4);
  };

  std::size_t level = 0;
  levels_[0] = {.structure = object};
  std::uint32_t structure = object;
  std::uint32_t ended = 0;
  std::uint32_t index = 0;
  while (true) {
    for (; ended > 0 && level > 0; --ended) {
      Level &here = levels_.at(level);
      if (--here.left > 0) {
        here.structure += here.size;
        structure = here.structure;
        index = here.tokens;
        break;
      }
      structure = levels_.at(--level).structure;
    }
    if (index >= count) {
      return;
    }
    const std::uint32_t token = token_at(index++);
    const std::uint32_t field = structure + (token >> 16U);
    ended = token & 0xffU;
    switch ((token >> 8U) & 0xffU) {
    case kObject:
      refer(field);
      break;
    case kLastingObject:
      refer(field, true);
      break;
    case kObjects: {
      const std::uint32_t first = memory_.word(field + exe::Array_data);
      const std::uint32_t many = memory_.word(field + exe::Array_count);
      for (std::uint32_t i = 0; i < many; ++i) {
        refer(first + i * 4);
      }
      break;
    }
    case kStructures: {
      structure = memory_.word(field + exe::Array_data);
      const auto many = static_cast<std::int32_t>(memory_.word(field + exe::Array_count));
      const std::uint32_t skip = token_at(index + 1);
      levels_.at(++level) = {.structure = structure, .size = token_at(index), .left = many, .tokens = index + 2};
      if (many == 0) {
        index += 1 + (skip >> 8U);
        ended = (token_at(index - 1) & 0xffU) - (skip & 0xffU);
      } else {
        index += 2;
        ended = 0;
      }
      break;
    }
    case kFixedArray:
      levels_.at(++level) = {.structure = structure,
                             .size = token_at(index),
                             .left = static_cast<std::int32_t>(token_at(index + 1)),
                             .tokens = index + 2};
      index += 2;
      ended = 0;
      break;
    case kScriptDelegate: {
      const std::uint32_t target = memory_.word(field);
      refer(field);
      if (target != 0 && (memory_.flags(target).load(std::memory_order_relaxed) & kBeingDestroyed) != 0 &&
          (target < objects_.permanent_begin || target >= objects_.permanent_end)) {
        memory_.word(field + 4) = 0; // the name's two words
        memory_.word(field + 8) = 0;
      }
      break;
    }
    default: // kEnd
      return;
    }
  }
}

// What one thread finds as it sorts.
struct Sorted {
  std::vector<std::uint32_t> kept;
  std::vector<std::uint32_t> unsettled;
  std::vector<std::uint32_t> unread_classes;
  std::uint32_t looked_at = 0;
};

class Sorter {
public:
  Sorter(const MarkedObjects &objects, Sorted &into) : objects_(objects), memory_(objects.memory), into_(into) {}

  void sort(std::uint32_t object) {
    ++into_.looked_at;
    if ((memory_.word(object + exe::UObject_flags) & kRoot) != 0) {
      keep(object);
    } else if (const std::optional<bool> destroyed = being_destroyed(memory_, object)) {
      settle(object, *destroyed);
    } else {
      into_.unsettled.push_back(object);
    }
  }
  void settle(std::uint32_t object, bool destroyed) {
    const std::atomic_ref<std::uint32_t> flags = memory_.flags(object);
    const std::uint32_t high = flags.load(std::memory_order_relaxed);
    const bool all = objects_.keep_low == kAll && objects_.keep_high == kAll;
    if (destroyed) {
      flags.store(high | kBeingDestroyed | kUnreachable, std::memory_order_relaxed);
    } else if ((all || (memory_.word(object + exe::UObject_flags) & objects_.keep_low) != 0 ||
                (high & objects_.keep_high) != 0) &&
               (high & kBeingDestroyed) == 0) {
      keep(object);
    } else {
      flags.store(high | kUnreachable, std::memory_order_relaxed);
    }
  }

private:
  void keep(std::uint32_t object) {
    into_.kept.push_back(object);
    if (memory_.word(object + exe::UObject_class) == objects_.class_class &&
        (memory_.word(object + exe::UObject_flags) & kClassIsRead) == 0) {
      into_.unread_classes.push_back(object);
    }
  }

  const MarkedObjects &objects_;
  Memory memory_;
  Sorted &into_;
};

void append(std::vector<std::uint32_t> &to, const std::vector<std::uint32_t> &more) {
  to.insert(to.end(), more.begin(), more.end());
}

} // namespace

ObjectMark::ObjectMark(const MarkedObjects &objects) : objects_(objects) {}

void ObjectMark::sort() {
  constexpr std::uint32_t kAhead = 10;
  const Memory memory(objects_.memory);
  const std::uint32_t many = objects_.count - std::min(objects_.first, objects_.count);
  const unsigned threads = threads_for(many);
  std::vector<Sorted> sorted(threads);
  on_threads(threads, [&](unsigned thread) {
    Sorted mine;
    Sorter sorter(objects_, mine);
    const auto part = [&](unsigned i) {
      return objects_.first + static_cast<std::uint32_t>(std::uint64_t{many} * i / threads);
    };
    for (std::uint32_t i = part(thread); i < part(thread + 1); ++i) {
      if (i + kAhead < objects_.count) {
        memory.prefetch(memory.word(objects_.objects + (i + kAhead) * 4));
      }
      if (const std::uint32_t object = memory.word(objects_.objects + i * 4); object != 0) {
        sorter.sort(object);
      }
    }
    sorted[thread] = std::move(mine);
  });
  for (const Sorted &part : sorted) {
    append(reached_, part.kept);
    append(unsettled_, part.unsettled);
    append(unread_classes_, part.unread_classes);
    looked_at_ += part.looked_at;
  }
}

void ObjectMark::settle(std::uint32_t object, bool being_destroyed) {
  Sorted one;
  Sorter(objects_, one).settle(object, being_destroyed);
  append(reached_, one.kept);
  append(unread_classes_, one.unread_classes);
}

std::vector<std::uint32_t> ObjectMark::follow() {
  std::vector<std::uint32_t> with_own_code;
  const unsigned threads = threads_for(reached_.size());
  Shared shared(std::exchange(reached_, {}), threads);
  std::mutex mutex;
  on_threads(threads, [&](unsigned /*thread*/) {
    const auto follower = std::make_unique<Follower>(objects_, shared);
    follower->run();
    const std::scoped_lock lock(mutex);
    append(with_own_code, follower->with_own_code());
    emptied_ += follower->emptied();
  });
  return with_own_code;
}

namespace {

using win32guest::abi::GuestCall;
using win32guest::process::GuestThread;
using win32guest::process::Process;

// The one the game calls with a list for its objects: (keep low, keep high), __thiscall.
class MarkCall {
public:
  MarkCall(GuestCall &call, Process &process)
      : memory_(process.memory().memory().host), thread_(process.threads().running(call.thread_id())),
        list_(call.cpu().reg[kX86pEcx]), keep_{call.arg(0), call.arg(1)} {}

  // False when the engine is not ready for it.
  [[nodiscard]] bool ready() const {
    return memory_.word(exe::g_ClassClass) != 0;
  }

  void run() const {
    const auto began = std::chrono::steady_clock::now();
    ObjectMark mark({.memory = &reinterpret_cast<std::uint8_t &>(memory_.word(0)),
                     .objects = memory_.word(exe::g_Objects + exe::Array_data),
                     .first = memory_.word(exe::g_FirstPassingObject),
                     .count = memory_.word(exe::g_Objects + exe::Array_count),
                     .permanent_begin = memory_.word(exe::g_PermanentObjects),
                     .permanent_end = memory_.word(exe::g_PermanentObjectsEnd),
                     .class_class = memory_.word(exe::g_ClassClass),
                     .keep_low = keep_[0],
                     .keep_high = keep_[1]});
    memory_.word(list_ + exe::Array_count) = 0;
    memory_.word(list_ + exe::ReferenceList_holder) = 0;
    mark.sort();
    for (const std::uint32_t object : mark.unsettled()) {
      const std::uint32_t method = memory_.method(object, exe::UObjectMethods_isPendingKill);
      mark.settle(object, thread_.call_member(method, object, {}) != 0);
    }
    for (const std::uint32_t object : mark.unread_classes()) {
      (void)thread_.call_member(exe::UClass_ReadReferenceTokens, object, {});
    }
    std::size_t asked = 0;
    for (auto holders = mark.follow(); !holders.empty(); holders = mark.follow()) {
      asked += holders.size();
      ask(holders, mark);
    }
    memory_.word(exe::g_ObjectsMarked) = mark.looked_at();
    lucent::debug("objects",
                  "{} objects marked in {:.1f} ms; {} asked for their references, {} references emptied",
                  mark.looked_at(),
                  milliseconds_since(began),
                  asked,
                  mark.emptied());
  }

  // Which objects nothing refers to, by their place in the table.
  [[nodiscard]] std::vector<bool> unreachable() const {
    const std::uint32_t objects = memory_.word(exe::g_Objects + exe::Array_data);
    std::vector<bool> result(memory_.word(exe::g_Objects + exe::Array_count));
    for (std::uint32_t i = memory_.word(exe::g_FirstPassingObject); i < result.size(); ++i) {
      const std::uint32_t object = memory_.word(objects + i * 4);
      result[i] = object != 0 && (memory_.flags(object).load() & kUnreachable) != 0;
    }
    return result;
  }
  // The game's own mark after this one, and what differs.
  void compare() const {
    const std::vector<bool> ours = unreachable();
    const auto began = std::chrono::steady_clock::now();
    (void)thread_.call_member(exe::Objects_MarkReachable, list_, keep_);
    const double took = milliseconds_since(began);
    const std::vector<bool> games = unreachable();
    std::size_t differ = ours.size() == games.size() ? 0 : 1;
    for (std::size_t i = 0; i < std::min(ours.size(), games.size()); ++i) {
      differ += ours[i] != games[i] ? 1 : 0;
    }
    const auto unreached = std::ranges::count(games, true);
    if (differ != 0) {
      lucent::error("objects", "{} objects are marked otherwise than by the game, which leaves {}", differ, unreached);
    }
    lucent::info("objects", "the game's own mark takes {:.1f} ms and leaves {} unreachable, as ours", took, unreached);
  }

private:
  static double milliseconds_since(std::chrono::steady_clock::time_point began) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
  }

  // The objects' own code adds what they hold to the game's list.
  void ask(const std::vector<std::uint32_t> &holders, ObjectMark &mark) const {
    for (const std::uint32_t object : holders) {
      memory_.word(list_ + exe::ReferenceList_holder) = object;
      const std::array<std::uint32_t, 1> arguments{list_};
      (void)thread_.call_member(memory_.method(object, exe::UObjectMethods_addReferencedObjects), object, arguments);
    }
    const std::uint32_t found = memory_.word(list_ + exe::Array_data);
    for (std::uint32_t i = 0; i < memory_.word(list_ + exe::Array_count); ++i) {
      mark.reach(memory_.word(found + i * 4));
    }
    memory_.word(list_ + exe::Array_count) = 0;
  }

  Memory memory_;
  GuestThread &thread_;
  std::uint32_t list_;
  std::array<std::uint32_t, 2> keep_;
};

} // namespace

win32guest::process::GuestOverride object_mark_override(bool check) {
  return {.module = "Borderlands2.exe",
          .address = exe::Objects_MarkReachable,
          .name = "Objects_MarkReachable",
          .handler =
              [check, comparing = false](GuestCall &call, Process &process) mutable {
                const MarkCall mark(call, process);
                if (comparing || !mark.ready()) {
                  continue_past_frame_setup(call, process, exe::Objects_MarkReachable);
                  return;
                }
                mark.run();
                if (check) {
                  comparing = true;
                  mark.compare();
                  comparing = false;
                }
                call.ret(0);
              },
          .stdcall_arguments = 2};
}

} // namespace bl2::title
