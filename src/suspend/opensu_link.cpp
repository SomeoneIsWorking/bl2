#include "suspend/opensu_link.hpp"

#if defined(BL2_OPENSU)

#include "suspend/suspension.hpp"

#include <lucent/log.h>
#include <port.hpp>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <stop_token>
#include <utility>

namespace bl2::suspend {
namespace {

constexpr std::chrono::milliseconds kBetweenPolls(50);
// A game that shows this many frames after it was resumed did not fail on the way.
constexpr int kFramesUntilItGoesOn = 60;

} // namespace

class OpenSuLink::Service {
public:
  Service() {
    link_.emplace(port());
    link_->poll();
  }

  [[nodiscard]] bool resume_asked() const {
    return resuming_;
  }
  void resume_refused(const std::string &reason) {
    resuming_ = false;
    link_->resumeDone(reason);
  }
  std::jthread serve(Suspension &suspension) {
    return std::jthread([this, &suspension](const std::stop_token &over) {
      while (!over.stop_requested()) {
        std::this_thread::sleep_for(kBetweenPolls);
        link_->poll();
        tell_that_it_goes_on(suspension);
        if (std::exchange(suspend_, false)) {
          write_and_close(suspension);
        }
      }
    });
  }
  void frame() {
    if (frames_.load(std::memory_order_relaxed) < kFramesUntilItGoesOn) {
      frames_.fetch_add(1, std::memory_order_relaxed);
    }
  }

private:
  opensu::port::Port port() {
    opensu::port::Port port;
    port.name = "Borderlands 2";
    port.version = "development";
    port.saves = [this] {
      opensu::port::Saves saves;
      saves.suspend = goes_on();
      if (!saves.suspend) {
        saves.reason = "The game is still starting.";
      }
      return saves;
    };
    port.suspend = [this] {
      if (!goes_on()) {
        throw opensu::port::Refused("The game is still starting.");
      }
      suspend_ = true;
    };
    port.resume = [this] {
      resuming_ = true;
    };
    return port;
  }

  [[nodiscard]] bool goes_on() const {
    return frames_.load(std::memory_order_relaxed) >= kFramesUntilItGoesOn;
  }
  void tell_that_it_goes_on(Suspension &suspension) {
    if (told_ || !goes_on()) {
      return;
    }
    told_ = true;
    if (std::exchange(resuming_, false)) {
      suspension.forget();
      link_->resumeDone();
    }
    link_->savesChanged();
  }
  void write_and_close(Suspension &suspension) {
    const auto refused = suspension.write([this] {
      // The game would play on past what was written, and save. Nothing it holds is needed any more.
      link_->suspendDone();
      link_.reset(); // sends it
      std::fflush(nullptr);
      std::_Exit(EXIT_SUCCESS);
    });
    if (refused) {
      lucent::warn("suspend", "{}", refused->reason);
      link_->suspendDone(refused->reason);
    }
  }

  std::optional<opensu::port::Link> link_;
  bool resuming_ = false;
  bool suspend_ = false;
  bool told_ = false;
  std::atomic<int> frames_ = 0;
};

OpenSuLink::OpenSuLink() {
  if (const char *const socket = std::getenv(opensu::port::socketVariable); socket != nullptr && *socket != '\0') {
    service_ = std::make_unique<Service>();
  }
}

#else

namespace bl2::suspend {

class OpenSuLink::Service {
public:
  [[nodiscard]] static bool resume_asked() {
    return false;
  }
  static void resume_refused(const std::string & /*reason*/) {}
  static std::jthread serve(Suspension & /*suspension*/) {
    return {};
  }
  static void frame() {}
};

OpenSuLink::OpenSuLink() = default;

#endif

OpenSuLink::~OpenSuLink() = default;

bool OpenSuLink::resume_asked() const {
  return service_ != nullptr && service_->resume_asked();
}

void OpenSuLink::resume_refused(const std::string &reason) {
  if (service_ != nullptr) {
    service_->resume_refused(reason);
  }
}

std::jthread OpenSuLink::serve(Suspension &suspension) {
  return service_ == nullptr ? std::jthread() : service_->serve(suspension);
}

void OpenSuLink::frame() {
  if (service_ != nullptr) {
    service_->frame();
  }
}

} // namespace bl2::suspend
