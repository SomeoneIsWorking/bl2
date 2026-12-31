#include "title/region_sound.hpp"
#include "suspend/kept_state.hpp"

#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/threads.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include "cpu.h"

#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <numeric>
#include <span>
#include <utility>

namespace bl2::title {
namespace {

using win32guest::memory::AddressSpace;
using win32guest::process::GuestOverride;
using win32guest::services::load32;
using win32guest::services::store32;

// Two regions that begin a line within this time begin it for the same reason.
constexpr std::chrono::seconds kSameLine{10};
constexpr std::uint32_t kEverything = 0xffffffff;
// 0 stands for the region there is while all are together, 1 for one that is loading.
constexpr std::uint32_t kNoRegionYet = 1;
// Ears from here on are the gamepads' rumble.
constexpr std::uint32_t kFirstRumble = 0x10;

void sound_call(win32guest::process::Process &process,
                std::uint32_t thread_id,
                std::uint32_t function,
                std::span<const std::uint32_t> arguments) {
  // The low byte: whether Wwise runs.
  if ((load32(process.memory(), exe::g_WwiseRuns) & 0xffU) != 0) {
    static_cast<void>(process.threads().running(thread_id).call_member(function, 0, arguments));
  }
}

} // namespace

std::vector<GuestOverride> RegionSound::overrides() {
  std::vector<GuestOverride> all;
  // (what sounds): it is new
  all.push_back({.module = "Borderlands2.exe",
                 .address = exe::AkAudioDevice_Register,
                 .name = "AkAudioDevice_Register",
                 .handler =
                     [this](GuestCall &call, Process &process) {
                       world_of_[call.arg(0)] = world_;
                       continue_past_frame_setup(call, process, exe::AkAudioDevice_Register);
                     },
                 .stdcall_arguments = 1});
  // (what sounds, a bit for each ear that hears it), __cdecl
  all.push_back({.module = "Borderlands2.exe",
                 .address = exe::Wwise_SetActiveListeners,
                 .name = "Wwise_SetActiveListeners",
                 .handler =
                     [this](GuestCall &call, Process &process) {
                       const std::uint32_t mask = call.arg(1);
                       const auto sounds = world_of_.find(call.arg(0));
                       if (!regions_.empty() && mask != 0 && mask < kFirstRumble && sounds != world_of_.end()) {
                         store32(
                             process.memory(), call.cpu().reg[kX86pEsp] + 8, ears_of(sounds->first, sounds->second));
                       }
                       continue_past_frame_setup(call, process, exe::Wwise_SetActiveListeners);
                     },
                 .stdcall_arguments = 0});
  // (unused): the engine loads a map, and everything goes silent. Those who stay go on hearing their region.
  all.push_back({.module = "Borderlands2.exe",
                 .address = exe::AkAudioDevice_StopAll,
                 .name = "AkAudioDevice_StopAll",
                 .handler =
                     [this](GuestCall &call, Process &process) {
                       if (regions_.empty()) {
                         sound_call(process, call.thread_id(), exe::Wwise_StopAll, std::array{kEverything});
                       } else {
                         silence({.process = process, .thread_id = call.thread_id()}, world_);
                       }
                       call.ret(0);
                     },
                 .stdcall_arguments = 1});
  // (a scene, or none for everything): every sound's component goes back to where new sounds take theirs from. The
  // engine does it as it loads a map; those who stay go on using theirs.
  all.push_back({.module = "Borderlands2.exe",
                 .address = exe::AkAudioDevice_Flush,
                 .name = "AkAudioDevice_Flush",
                 .handler =
                     [this](GuestCall &call, Process &process) {
                       if (regions_.empty() || call.arg(0) != 0) {
                         continue_past_frame_setup(call, process, exe::AkAudioDevice_Flush);
                         return;
                       }
                       silence({.process = process, .thread_id = call.thread_id()}, world_);
                       call.ret(0);
                     },
                 .stdcall_arguments = 1});
  all.push_back({.module = "Borderlands2.exe",
                 .address = exe::WillowWorldSoundManager_ConfigureLevelMusic,
                 .name = "WillowWorldSoundManager_ConfigureLevelMusic",
                 .handler =
                     [this](GuestCall &call, Process &process) {
                       configure_music(call, process);
                     },
                 .stdcall_arguments = 0});
  all.push_back({.module = "Borderlands2.exe",
                 .address = exe::AkAudioDevice_SetState,
                 .name = "AkAudioDevice_SetState",
                 .handler =
                     [this](GuestCall &call, Process &process) {
                       set_state(call, process);
                     },
                 .stdcall_arguments = 0});
  return all;
}

// (event to start, to stop, state when calm, in a fight), __cdecl
void RegionSound::configure_music(GuestCall &call, Process &process) {
  if (std::exchange(passes_, false)) {
    continue_past_frame_setup(call, process, exe::WillowWorldSoundManager_ConfigureLevelMusic);
    return;
  }
  win32guest::process::GuestThread &thread = process.threads().running(call.thread_id());
  passes_ = true;
  static_cast<void>(thread.call(exe::WillowWorldSoundManager_ConfigureLevelMusic,
                                std::array{call.arg(0), call.arg(1), call.arg(2), call.arg(3)}));
  const std::uint32_t manager =
      thread.call(exe::WillowWorldSoundManager_Cast,
                  std::array{thread.call(exe::WorldSoundManager_Get, std::array<std::uint32_t, 1>{1})});
  const std::uint32_t music = manager == 0 ? 0 : load32(process.memory(), manager + exe::WillowWorldSoundManager_music);
  if (music != 0) {
    music_[world_] = music;
    if (!regions_.empty()) {
      sound_call(process, call.thread_id(), exe::Wwise_SetActiveListeners, std::array{music, ears_of(music, world_)});
    }
  }
  call.ret(0);
}

// (an AkState), __cdecl
void RegionSound::set_state(GuestCall &call, Process &process) {
  const AddressSpace &memory = process.memory();
  const std::uint32_t state = call.arg(0);
  const std::uint32_t group = state == 0 ? 0 : load32(memory, state + exe::AkState_group);
  if (group != 0) {
    states_[world_][load32(memory, group + exe::AkState_id)] = load32(memory, state + exe::AkState_id);
    if (world_ != 0 && !regions_.empty() && world_ != music_from()) {
      call.ret(0);
      return;
    }
  }
  continue_past_frame_setup(call, process, exe::AkAudioDevice_SetState);
}

std::uint32_t RegionSound::music_from() const {
  const auto first = std::ranges::find_if(regions_, [](const Region &region) {
    return (region.players & 1U) != 0;
  });
  return first == regions_.end() ? 0 : first->world;
}

std::uint32_t RegionSound::ears_of(std::uint32_t sounds, std::uint32_t world) const {
  if (hushed_.contains(sounds)) {
    return 0;
  }
  const auto music = music_.find(world);
  if (music != music_.end() && music->second == sounds && world != music_from()) {
    return 0;
  }
  const auto region = std::ranges::find(regions_, world, &Region::world);
  return region == regions_.end() ? all_ears() : region->players; // menus and the like belong to nobody's region
}

std::uint32_t RegionSound::all_ears() const {
  return std::accumulate(regions_.begin(), regions_.end(), 0U, [](std::uint32_t ears, const Region &region) {
    return ears | region.players;
  });
}

void RegionSound::rename(const Renamed &region) {
  const auto [from, to] = region;
  for (auto &[sounds, world] : world_of_) {
    if (world == from) {
      world = to;
    }
  }
  if (auto music = music_.extract(from); !music.empty()) {
    music_[to] = music.mapped();
  }
  if (auto states = states_.extract(from); !states.empty()) {
    states_[to] = std::move(states.mapped());
  }
}

void RegionSound::silence(const Frame &frame, std::uint32_t world) {
  for (const auto &[sounds, its_world] : world_of_) {
    if (its_world == world) {
      sound_call(frame.process, frame.thread_id, exe::Wwise_StopAll, std::array{sounds});
    }
  }
}

void RegionSound::speaks(const Frame &frame, std::uint32_t component) {
  if (regions_.empty() && voices_.empty()) {
    return;
  }
  const AddressSpace &memory = frame.process.memory();
  const std::uint32_t speech = load32(memory, component + exe::GearboxDialogComponent_eventData);
  const std::uint32_t line = speech == 0 ? 0 : load32(memory, speech + exe::GearboxDialogEventData_talk);
  const std::uint32_t sounds = line == 0 ? 0 : load32(memory, speech + exe::GearboxDialogEventData_voice);
  const std::uint32_t playing = line == 0 ? 0 : load32(memory, speech + exe::GearboxDialogEventData_voice + 4);
  const auto before = voices_.find(component);
  if (before != voices_.end()) {
    if (before->second.playing == playing) {
      return;
    }
    if (before->second.hushed) {
      hushed_.erase(before->second.sounds);
    }
    voices_.erase(before);
  }
  const std::uint32_t world = load32(memory, exe::g_World);
  if (playing == 0 || sounds == 0 || regions_.empty()) {
    return;
  }
  const auto now = std::chrono::steady_clock::now();
  const auto spoken = lines_.find(line);
  const bool twice = spoken != lines_.end() && spoken->second.world != world && now - spoken->second.began < kSameLine;
  if (twice) {
    hushed_.insert(sounds);
    lucent::info("worlds", "a line is heard once, from the region where it began");
  } else {
    lines_[line] = {.world = world, .began = now};
  }
  voices_[component] = {.sounds = sounds, .playing = playing, .hushed = twice};
  sound_call(frame.process, frame.thread_id, exe::Wwise_SetActiveListeners, std::array{sounds, ears_of(sounds, world)});
}

void RegionSound::set(Process &process, std::uint32_t thread_id, std::vector<Region> regions) {
  if (regions == regions_) {
    return;
  }
  const std::uint32_t together = all_ears();
  const std::uint32_t last = regions_.empty() ? 0 : regions_.front().world;
  const std::uint32_t music_before = music_from();
  if (regions_.empty()) { // so far everything was in the one region there was
    for (auto &[sounds, world] : world_of_) {
      world = regions.front().world;
    }
    rename({.from = 0, .to = regions.front().world});
  }
  regions_ = std::move(regions);
  for (const auto &[sounds, world] : world_of_) {
    const std::uint32_t mask = regions_.empty() ? together : ears_of(sounds, world);
    sound_call(process, thread_id, exe::Wwise_SetActiveListeners, std::array{sounds, mask});
  }
  const std::uint32_t music = regions_.empty() ? last : music_from();
  if (music != music_before) {
    for (const auto &[group, state] : states_[music]) {
      sound_call(process, thread_id, exe::Wwise_SetState, std::array{group, state});
    }
  }
  if (regions_.empty()) {
    rename({.from = last, .to = 0});
  }
  const auto gone = [&](const auto &entry) {
    return entry.first > kNoRegionYet && std::ranges::find(regions_, entry.first, &Region::world) == regions_.end();
  };
  std::erase_if(music_, gone);
  std::erase_if(states_, gone);
}

void RegionSound::save(win32guest::state::Writer &out) const {
  out.values(std::span<const Region>(regions_));
  out.value(world_);
  suspend::save_map(out, world_of_);
  suspend::save_map(out, music_);
  out.value(static_cast<std::uint32_t>(states_.size()));
  for (const auto &[region, states] : states_) {
    out.value(region);
    suspend::save_map(out, states);
  }
  suspend::save_map(out, voices_);
  out.value(static_cast<std::uint32_t>(lines_.size()));
  for (const auto &[line, spoken] : lines_) {
    out.value(line);
    out.value(spoken.world);
    out.value(std::chrono::nanoseconds(std::chrono::steady_clock::now() - spoken.began).count());
  }
  out.values(std::span<const std::uint32_t>(std::vector(hushed_.begin(), hushed_.end())));
}

void RegionSound::load(win32guest::state::Reader &in) {
  regions_ = in.values<Region>();
  world_ = in.value<std::uint32_t>();
  suspend::load_map(in, world_of_);
  suspend::load_map(in, music_);
  states_.clear();
  for (auto left = in.value<std::uint32_t>(); left != 0; --left) {
    const auto region = in.value<std::uint32_t>();
    suspend::load_map(in, states_[region]);
  }
  suspend::load_map(in, voices_);
  lines_.clear();
  for (auto left = in.value<std::uint32_t>(); left != 0; --left) {
    const auto line = in.value<std::uint32_t>();
    const auto world = in.value<std::uint32_t>();
    const std::chrono::nanoseconds ago(in.value<std::chrono::nanoseconds::rep>());
    lines_[line] = {.world = world, .began = std::chrono::steady_clock::now() - ago};
  }
  const std::vector<std::uint32_t> hushed = in.values<std::uint32_t>();
  hushed_ = {hushed.begin(), hushed.end()};
}

} // namespace bl2::title
