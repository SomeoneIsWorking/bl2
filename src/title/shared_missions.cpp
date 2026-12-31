#include "title/shared_missions.hpp"

#include "title/engine_arrays.hpp"
#include "title/engine_objects.hpp"
#include "title/guest_frame.hpp"
#include "title/object_flags.hpp"
#include "title/script_call.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/process/threads.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <utility>

namespace bl2::title {
namespace {

using win32guest::abi::GuestCall;
using win32guest::memory::AddressSpace;
using win32guest::process::Process;
using win32guest::services::load32;

constexpr std::size_t kMostWaiting = 256; // more than any frame counts, when nobody is apart to take them

// How far a mission is.
constexpr std::uint8_t kActive = 1;
constexpr std::uint8_t kObjectivesDone = 2;
constexpr std::uint8_t kReadyToTurnIn = 3;

// The current world's tracker, or 0 while it has none.
std::uint32_t tracker_of(const Frame &frame) {
  const AddressSpace &memory = frame.process.memory();
  const std::uint32_t info =
      frame.process.threads()
          .running(frame.thread_id)
          .call_member(exe::World_GetWorldInfo, load32(memory, exe::g_World), std::array<std::uint32_t, 1>{0});
  const std::uint32_t game = info == 0 ? 0 : value_of(memory, info, "GRI");
  return game == 0 || find_field(memory, game, "MissionTracker") == 0 ? 0 : value_of(memory, game, "MissionTracker");
}

// How each step is told to another copy.
constexpr std::array<std::pair<std::uint32_t, session::Step::What>, 3> kSteps{
    {{exe::MissionTracker_UpdateObjective, session::Step::What::Updated},
     {exe::MissionTracker_DecrementObjective, session::Step::What::Decremented},
     {exe::MissionTracker_CompleteMission, session::Step::What::Completed}}};

// "package.group.mission.objective", as the engine looks objects up.
std::string path_of(const AddressSpace &memory, std::uint32_t object) {
  std::string path;
  for (; object != 0; object = load32(memory, object + exe::UObject_outer)) {
    const std::uint32_t number = load32(memory, object + exe::UObject_name + 4);
    const std::string name = engine_name(memory, load32(memory, object + exe::UObject_name)).value_or("") +
                             (number == 0 ? "" : std::format("_{}", number - 1));
    path = path.empty() ? name : std::format("{}.{}", name, path);
  }
  return path;
}

} // namespace

std::vector<win32guest::process::GuestOverride> SharedMissions::overrides() {
  const auto told = [this](std::uint32_t address, std::string name, std::uint8_t arguments) {
    return win32guest::process::GuestOverride{
        .module = "Borderlands2.exe",
        .address = address,
        .name = std::move(name),
        .handler =
            [this, address](GuestCall &call, Process &process) {
              if (!counts_ && steps_.size() < kMostWaiting) {
                steps_.push_back({.tracker = call.cpu().reg[kX86pEcx],
                                  .function = address,
                                  .about = call.arg(0),
                                  // Who completed a mission is nobody of the other region.
                                  .parts = address == exe::MissionTracker_UpdateObjective ? call.arg(1) : 0});
              }
              continue_past_frame_setup(call, process, address);
            },
        .stdcall_arguments = arguments};
  };
  return {told(exe::MissionTracker_UpdateObjective, "MissionTracker_UpdateObjective", 2),
          told(exe::MissionTracker_DecrementObjective, "MissionTracker_DecrementObjective", 1),
          told(exe::MissionTracker_CompleteMission, "MissionTracker_CompleteMission", 2)};
}

std::vector<SharedMissions::Step> SharedMissions::take() {
  return std::exchange(steps_, {});
}

std::optional<session::Step> SharedMissions::for_others(const Frame &frame, const Step &step) {
  const auto *const what = std::ranges::find(kSteps, step.function, &decltype(kSteps)::value_type::first);
  if (what == kSteps.end() || step.about == 0) {
    return std::nullopt;
  }
  return session::Step{.what = what->second, .about = path_of(frame.process.memory(), step.about), .parts = step.parts};
}

std::optional<SharedMissions::Step> SharedMissions::from_another(const Frame &frame, const session::Step &step) {
  const AddressSpace &memory = frame.process.memory();
  ParameterBlock block(frame.process);
  const std::uint32_t object = frame.process.threads()
                                   .running(frame.thread_id)
                                   .call(exe::UObject_StaticFindObject,
                                         std::array<std::uint32_t, 4>{0, 0, block.put(engine_text(step.about)), 0});
  const std::string_view kind =
      step.what == session::Step::What::Completed ? "MissionDefinition" : "MissionObjectiveDefinition";
  if (object == 0 || !object_named(memory, load32(memory, object + exe::UObject_class), kind)) {
    return std::nullopt;
  }
  const auto *const what = std::ranges::find(kSteps, step.what, &decltype(kSteps)::value_type::second);
  return Step{.function = what->first, .about = object, .parts = step.parts};
}

void SharedMissions::count(const Frame &frame, const Step &step) {
  const AddressSpace &memory = frame.process.memory();
  const std::uint32_t tracker = tracker_of(frame);
  if (tracker == 0 || tracker == step.tracker) {
    return;
  }
  win32guest::process::GuestThread &thread = frame.process.threads().running(frame.thread_id);
  // The tracker looks itself whether an objective is active. Completing a mission hands out the next one in any case.
  const bool completes = step.function == exe::MissionTracker_CompleteMission;
  const std::uint32_t mission = completes ? step.about : load32(memory, step.about + exe::UObject_outer);
  const std::uint32_t data =
      thread.call_member(exe::MissionTracker_GetMissionData, tracker, std::array<std::uint32_t, 1>{mission});
  const auto status =
      data == 0 ? std::uint8_t{0} : static_cast<std::uint8_t>(load32(memory, data + exe::MissionData_status));
  if (completes ? status != kObjectivesDone && status != kReadyToTurnIn
                : status != kActive && status != kObjectivesDone) {
    return;
  }
  lucent::info("worlds",
               "{} is told to the other region too",
               engine_name(memory, load32(memory, step.about + exe::UObject_name)).value_or("a mission's step"));
  const std::array<std::uint32_t, 2> arguments{step.about, step.parts};
  counts_ = true;
  static_cast<void>(thread.call_member(
      step.function,
      tracker,
      std::span(arguments).first(step.function == exe::MissionTracker_DecrementObjective ? 1 : arguments.size())));
  counts_ = false;
}

} // namespace bl2::title
