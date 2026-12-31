#include "title/outline_strength.hpp"
#include "suspend/kept_state.hpp"

#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include "cpu.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>

namespace bl2::title {
namespace {

using win32guest::services::load32;
using win32guest::services::store32;

using Coefficients = std::array<std::uint32_t, 4>; // floats, as stored

struct Effect {
  Coefficients own;    // the game's
  Coefficients scaled; // what we left in their place
};

class Outlines {
public:
  explicit Outlines(const config::PlayerSettings &settings) : settings_(settings) {}

  // CreateSceneProxy(world settings), __thiscall on the effect, each frame it is drawn: the renderer copies the
  // coefficients from the effect.
  void drawn(win32guest::abi::GuestCall &call, win32guest::process::Process &process) {
    win32guest::memory::AddressSpace &memory = process.memory();
    const std::uint32_t object = call.cpu().reg[kX86pEcx];
    const std::uint32_t place = object + exe::EdgeDetectionPostProcessEffect_filterCoefficients;
    const auto at = [place](std::size_t i) {
      return place + static_cast<std::uint32_t>(i * sizeof(float));
    };
    Coefficients now{};
    for (std::size_t i = 0; i < now.size(); ++i) {
      now.at(i) = load32(memory, at(i));
    }
    const auto [known, added] = effects_.try_emplace(object, Effect{.own = now, .scaled = now});
    Effect &effect = known->second;
    if (now != effect.scaled) {
      effect.own = now; // another effect at a dead one's address, or the game's own change
    }
    const float strength =
        static_cast<float>(settings_.choices().outlines) / static_cast<float>(config::kOutlinesAsInTheGame);
    for (std::size_t i = 0; i < now.size(); ++i) {
      effect.scaled.at(i) = std::bit_cast<std::uint32_t>(std::bit_cast<float>(effect.own.at(i)) * strength);
      store32(memory, at(i), effect.scaled.at(i));
    }
    continue_past_frame_setup(call, process, exe::EdgeDetectionPostProcessEffect_CreateSceneProxy);
  }

  void save(win32guest::state::Writer &out) const {
    suspend::save_map(out, effects_);
  }
  void load(win32guest::state::Reader &in) {
    suspend::load_map(in, effects_);
  }

private:
  const config::PlayerSettings &settings_;
  std::unordered_map<std::uint32_t, Effect> effects_; // by address
};

} // namespace

win32guest::process::GuestOverride outline_strength_override(const config::PlayerSettings &settings,
                                                            suspend::KeptState &kept) {
  auto outlines = std::make_shared<Outlines>(settings);
  kept.add("outlines", outlines);
  return {.module = "Borderlands2.exe",
          .address = exe::EdgeDetectionPostProcessEffect_CreateSceneProxy,
          .name = "EdgeDetectionPostProcessEffect_CreateSceneProxy",
          .handler =
              [outlines](win32guest::abi::GuestCall &call,
                                                                win32guest::process::Process &process) {
                outlines->drawn(call, process);
              },
          .stdcall_arguments = 1};
}

} // namespace bl2::title
