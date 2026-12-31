#include "title/startup_overrides.hpp"
#include "suspend/kept_state.hpp"

#include "title/engine_objects.hpp"

#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/process/threads.hpp"

#include <lucent/log.h>

#include "cpu.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <unordered_map>

namespace bl2::title {
namespace {

class PressStartSkip {
public:
  // UObject_RunFunction(function, parameters, result), __thiscall.
  void process_event(win32guest::abi::GuestCall &call, win32guest::process::Process &process) {
    win32guest::memory::AddressSpace &memory = process.memory();
    const X86pCpu &cpu = call.cpu();
    if (step_ == Step::kWaitForTitle) {
      const std::uint32_t function = call.arg(0);
      if (is_begin_wait(memory, function)) {
        movie_ = cpu.reg[kX86pEcx];
        event_stack_ = cpu.reg[kX86pEsp];
        thread_ = call.thread_id();
        step_ = Step::kWaitForReturn;
      }
    } else if (step_ == Step::kWaitForReturn && call.thread_id() == thread_ && cpu.reg[kX86pEsp] >= event_stack_) {
      // An event no deeper than extBeginWait's: the title screen's handler has returned.
      step_ = Step::kDone;
      begin_startup(process, call.thread_id());
    }
  }

  void save(win32guest::state::Writer &out) const {
    out.value(step_);
    for (const std::uint32_t word : {movie_, event_stack_, thread_}) {
      out.value(word);
    }
  }
  void load(win32guest::state::Reader &in) {
    step_ = in.value<Step>();
    for (std::uint32_t *const word : {&movie_, &event_stack_, &thread_}) {
      *word = in.value<std::uint32_t>();
    }
  }

private:
  enum class Step : std::uint8_t { kWaitForTitle, kWaitForReturn, kDone };

  // WillowGFxMoviePressStart.extBeginWait, cached by its g_Names index.
  bool is_begin_wait(const win32guest::memory::AddressSpace &memory, std::uint32_t function) {
    const std::optional<std::uint32_t> index = memory.read32(function + exe::UObject_name);
    if (!index) {
      return false;
    }
    const auto [known, added] = begin_wait_names_.try_emplace(*index, false);
    if (added) {
      known->second = object_named(memory, function, "extBeginWait");
    }
    if (!known->second) {
      return false;
    }
    const std::optional<std::uint32_t> owner = memory.read32(function + exe::UObject_outer);
    return owner && object_named(memory, *owner, "WillowGFxMoviePressStart");
  }

  void begin_startup(win32guest::process::Process &process, std::uint32_t thread_id) const {
    win32guest::memory::AddressSpace &memory = process.memory();
    const std::uint32_t function = find_field(memory, movie_, "BeginStartupProcess");
    if (function == 0) {
      throw std::runtime_error("the title screen's class declares no BeginStartupProcess");
    }
    std::array<std::uint8_t, 2> parameters_size{};
    if (!memory.read(function + exe::UFunction_parametersSize, parameters_size) ||
        parameters_size != std::array<std::uint8_t, 2>{}) {
      throw std::runtime_error("BeginStartupProcess takes parameters");
    }
    lucent::info("title", "the title screen is ready; BeginStartupProcess runs without a key press");
    const std::array<std::uint32_t, 3> arguments = {function, 0, 0};
    static_cast<void>(process.threads().running(thread_id).call_member(exe::UObject_RunFunction, movie_, arguments));
  }

  Step step_ = Step::kWaitForTitle;
  std::uint32_t movie_ = 0;
  std::uint32_t event_stack_ = 0;
  std::uint32_t thread_ = 0;
  std::unordered_map<std::uint32_t, bool> begin_wait_names_;
};

} // namespace

ScriptEventListener startup_without_press_start(suspend::KeptState &kept) {
  auto skip = std::make_shared<PressStartSkip>();
  kept.add("title screen", skip);
  return [skip = std::move(skip)](win32guest::abi::GuestCall &call,
                                                     win32guest::process::Process &process) {
    skip->process_event(call, process);
  };
}

} // namespace bl2::title
