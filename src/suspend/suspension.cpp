#include "suspend/suspension.hpp"

#include "suspend/build_identity.hpp"

#include "win32guest/services/saved_kinds.hpp"

#include <lucent/log.h>

#include <exception>
#include <span>
#include <thread>
#include <utility>
#include <variant>

namespace bl2::suspend {
namespace {

using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

constexpr std::string_view kChannel = "suspend";
constexpr const char *kGame = "borderlands-2";
constexpr const char *kPart = "process";
constexpr std::uint32_t kPartVersion = 1;

// The state holds the addresses the port gave the game for its own functions, which another build deals out another
// way.
std::string writer() {
  return "bl2 " + build_identity();
}

// A loading region keeps the main thread busy for seconds; a frame's work is done within a few.
constexpr win32guest::process::Standstill::Patience kPatience{
    .main = milliseconds(2000), .others = milliseconds(100), .all = milliseconds(500)};

// The game at rest, its time too, for as long as this lives.
class AtRest {
public:
  explicit AtRest(win32guest::process::Process &process)
      : process_(process), moving_(process.standstill().begin(kPatience)), clock_(process.clock()) {}
  ~AtRest() {
    process_.standstill().end();
  }
  AtRest(const AtRest &) = delete;
  AtRest &operator=(const AtRest &) = delete;
  AtRest(AtRest &&) = delete;
  AtRest &operator=(AtRest &&) = delete;

  [[nodiscard]] const std::vector<std::string> &moving() const {
    return moving_;
  }

private:
  win32guest::process::Process &process_;
  std::vector<std::string> moving_;
  win32guest::time::GuestClock::Pause clock_;
};

} // namespace

Suspension::Suspension(win32guest::process::Process &process, const std::filesystem::path &folder)
    : process_(process), store_(folder, game_suspend::sameWriter(writer())) {}

Suspension::Stop Suspension::stop_for(milliseconds hold) {
  const auto asked = Clock::now();
  const AtRest rest(process_);
  const auto took = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - asked);
  std::this_thread::sleep_for(hold);
  return {.took = took, .moving = rest.moving()};
}

std::optional<game_suspend::Refusal> Suspension::write(const std::function<void()> &written) {
  const auto asked = Clock::now();
  const AtRest rest(process_);
  if (!rest.moving().empty()) {
    return game_suspend::Refusal{"The game did not come to rest: " + rest.moving().front()};
  }
  std::uint64_t size = 0;
  game_suspend::State state{.game = kGame, .writer = writer(), .facts = {}, .parts = {}};
  state.parts.push_back({.name = kPart, .version = kPartVersion, .write = [&](game_suspend::Output &file) {
                           win32guest::state::Writer out([&](std::span<const std::byte> bytes) {
                             size += bytes.size();
                             file.put(bytes);
                           });
                           process_.save(out);
                         }});
  try {
    if (auto refused = store_.write(state)) {
      return refused;
    }
  } catch (const win32guest::state::Refused &refused) {
    return game_suspend::Refusal{refused.what()};
  }
  lucent::info(kChannel,
               "the game is written down, {} MB, in {} ms",
               size >> 20U,
               std::chrono::duration_cast<milliseconds>(Clock::now() - asked).count());
  if (written) {
    written();
  }
  return std::nullopt;
}

std::optional<Suspension::NotRead> Suspension::read() {
  const auto asked = Clock::now();
  std::variant<game_suspend::Reading, game_suspend::Refusal> found = store_.read(kGame);
  if (auto *const refused = std::get_if<game_suspend::Refusal>(&found)) {
    return NotRead{.reason = std::move(refused->reason), .spent = false};
  }
  auto &reading = std::get<game_suspend::Reading>(found);
  if (reading.version(kPart) != kPartVersion || !reading.open(kPart)) {
    return NotRead{.reason = "Another version of the port wrote the suspended game.", .spent = false};
  }
  win32guest::state::Reader in([&](std::span<std::byte> bytes) {
    return reading.get(bytes);
  });
  try {
    process_.load(in, win32guest::services::saved_kinds());
  } catch (const std::exception &refused) {
    return NotRead{.reason = refused.what(), .spent = true};
  }
  lucent::info(kChannel,
               "the game goes on from where it was left, after {} ms",
               std::chrono::duration_cast<milliseconds>(Clock::now() - asked).count());
  return std::nullopt;
}

void Suspension::forget() {
  store_.clear(kGame);
}

} // namespace bl2::suspend
