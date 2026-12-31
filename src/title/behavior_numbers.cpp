#include "title/behavior_numbers.hpp"

#include "title/engine_objects.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/process/threads.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include "cpu.h"

#include <array>
#include <span>
#include <utility>

namespace bl2::title {
namespace {

using win32guest::abi::GuestCall;
using win32guest::process::Process;
using win32guest::services::store32;

constexpr std::uint32_t kInBlock = 0x248; // how many numbers one block of a kernel's list holds
// What one region can use up; a full one has some hundreds.
constexpr std::uint32_t kBlocksForRegion = 8;

} // namespace

win32guest::process::GuestOverride BehaviorNumbers::override(std::function<bool()> beside) {
  // BehaviorKernel_Start(), __thiscall, once for each new world.
  return {.module = "Borderlands2.exe",
          .address = exe::BehaviorKernel_Start,
          .name = "BehaviorKernel_Start",
          .handler =
              [this, beside = std::move(beside)](GuestCall &call, Process &process) {
                win32guest::memory::AddressSpace &memory = process.memory();
                X86pCpu &cpu = call.cpu();
                std::uint8_t generation = 0;
                static_cast<void>(memory.read(exe::g_BehaviorListGeneration, std::span(&generation, 1)));
                if (beside()) {
                  ++regions_;
                  const std::uint32_t entries = cpu.reg[kX86pEcx] + exe::BehaviorKernel_entries;
                  const std::uint32_t blocks = regions_ * kBlocksForRegion;
                  for (std::uint32_t i = 0; i < blocks; ++i) {
                    static_cast<void>(
                        process.threads()
                            .running(call.thread_id())
                            .call_member(exe::BehaviorKernelEntries_AddBlock, entries, std::array<std::uint32_t, 0>{}));
                  }
                  store32(memory, entries + exe::BehaviorKernelEntries_next, blocks * kInBlock);
                  --generation; // it counts up next
                } else {
                  regions_ = 0;
                }
                // The instruction this stands in place of.
                cpu.reg[kX86pEax] = (cpu.reg[kX86pEax] & ~0xffU) | generation;
                cpu.eip = exe::BehaviorKernel_Start + 5;
                call.transfer();
              },
          .stdcall_arguments = 0};
}

} // namespace bl2::title
