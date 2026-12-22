#include "physics/nx_census.hpp"

#include "title/guest_frame.hpp"

#include "win32guest/image/image_file.hpp"
#include "win32guest/image/module_name.hpp"

#include "cpu.h"

#include <lucent/log.h>

#include <algorithm>
#include <cstring>
#include <format>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <string_view>

namespace bl2::physics {
namespace {

using win32guest::abi::GuestCall;
using win32guest::process::Process;

// The exe's scene creation ("Creating Primary PhysX Scene."), after the PhysX modules have loaded.
constexpr std::uint32_t kCreateScene = 0x00b3a0a0;
constexpr std::string_view kThunkModule = "nx-census";
constexpr std::array<std::string_view, 3> kModules = {"PhysXCore.dll", "PhysXCooking.dll", "PhysXExtensions.dll"};
// More than the slots those modules hold (about 10,400).
constexpr std::size_t kCapacity = 12000;
// `mov dword [reg+disp8], imm32` and `mov dword [reg], imm32`: how a constructor stores its vtable.
constexpr std::uint8_t kStoreImmediate = 0xc7;

struct Range {
  std::uint32_t begin = 0;
  std::uint32_t end = 0;
  [[nodiscard]] bool holds(std::uint32_t address) const {
    return address >= begin && address < end;
  }
};

Range section(const X86pPeHeaders &headers, std::uint32_t base, std::string_view name) {
  for (std::uint32_t i = 0; i < headers.section_count; ++i) {
    const X86pPeSection &found = headers.sections[i];
    if (name == found.name) {
      return {base + found.rva, base + found.rva + found.virtual_size};
    }
  }
  throw std::runtime_error(std::format("a PhysX module has no {} section", name));
}

std::uint32_t word_at(std::span<const std::uint8_t> bytes, std::size_t offset) {
  std::uint32_t word = 0;
  std::memcpy(&word, &bytes[offset], sizeof word);
  return word;
}

} // namespace

NxCensus::NxCensus(win32guest::imports::Catalog &catalog) {
  names_.reserve(kCapacity);
  std::vector<win32guest::imports::Service> services;
  for (std::size_t i = 0; i < kCapacity; ++i) {
    names_.push_back(std::format("slot{}", i));
    services.emplace_back(win32guest::imports::ImportName{kThunkModule, names_.back()}, called, std::uint8_t{0});
  }
  catalog.add(services);
}

win32guest::process::GuestOverride NxCensus::install_override() {
  return {.module = "Borderlands2.exe",
          .address = kCreateScene,
          .name = "PhysX scene creation",
          .handler =
              [](GuestCall &call, Process &process) {
                process.extension<NxCensus>().install(process);
                title::continue_past_frame_setup(call, process, kCreateScene);
              },
          .stdcall_arguments = 0};
}

void NxCensus::install(Process &process) {
  if (installed_) {
    return;
  }
  installed_ = true;
  exe_begin_ = process.executable().base();
  exe_end_ = exe_begin_ + process.executable().size();
  for (const std::string_view wanted : kModules) {
    const auto &modules = process.modules().modules();
    const auto found = std::ranges::find_if(modules, [&](const auto &module) {
      return win32guest::image::module_key(module->name()) == win32guest::image::module_key(wanted);
    });
    if (found == modules.end()) {
      throw std::runtime_error(std::format("{} is not loaded when the game creates its scene", wanted));
    }
    install_module(process, **found);
  }
  lucent::info("nx", "counting the exe's calls through {} PhysX vtable slots", slots_.size());
}

void NxCensus::install_module(Process &process, const win32guest::image::MappedImage &image) {
  const win32guest::image::ImageFile file(image.host_path());
  const Range code = section(file.headers(), image.base(), ".text");
  const Range data = section(file.headers(), image.base(), ".rdata");
  std::vector<std::uint8_t> text(code.end - code.begin);
  std::vector<std::uint8_t> tables(data.end - data.begin);
  win32guest::memory::AddressSpace &memory = process.memory();
  if (!memory.read(code.begin, text) || !memory.read(data.begin, tables)) {
    throw std::runtime_error(image.name() + " is not wholly mapped");
  }
  const auto function_at = [&](std::uint32_t address) -> std::optional<std::uint32_t> {
    if (address % 4 != 0 || !data.holds(address) || !data.holds(address + 3)) {
      return std::nullopt;
    }
    const std::uint32_t function = word_at(tables, address - data.begin);
    return code.holds(function) ? std::optional(function) : std::nullopt;
  };
  std::set<std::uint32_t> vtables;
  for (std::size_t i = 3; i + 4 <= text.size(); ++i) {
    if ((text[i - 2] == kStoreImmediate || text[i - 3] == kStoreImmediate) && function_at(word_at(text, i))) {
      vtables.insert(word_at(text, i));
    }
  }
  for (const std::uint32_t vtable : vtables) {
    for (std::uint32_t index = 0;; ++index) {
      const std::uint32_t address = vtable + index * 4;
      const std::optional<std::uint32_t> function = function_at(address);
      if (!function || (index != 0 && vtables.contains(address))) {
        break;
      }
      if (slots_.size() == names_.size()) {
        throw std::runtime_error("the PhysX modules hold more vtable slots than the census expects");
      }
      const std::uint32_t thunk = process.thunks().bind({kThunkModule, names_[slots_.size()]});
      by_thunk_.emplace(thunk, static_cast<std::uint32_t>(slots_.size()));
      slots_.push_back(
          {.module = image.name(), .vtable = vtable - image.base(), .index = index, .function = *function});
      if (!memory.write32(address, thunk)) {
        throw std::runtime_error("a PhysX vtable is unwritable");
      }
    }
  }
}

void NxCensus::called(GuestCall &call, Process &process) {
  NxCensus &census = process.extension<NxCensus>();
  X86pCpu &cpu = call.cpu();
  Slot &slot = census.slots_.at(census.by_thunk_.at(cpu.eip));
  const std::uint32_t caller = call.return_address();
  if (caller >= census.exe_begin_ && caller < census.exe_end_) {
    if (slot.calls++ == 0) {
      for (unsigned i = 0; i < slot.arguments.size(); ++i) {
        slot.arguments.at(i) = call.arg(i);
      }
    }
    ++slot.callers[caller];
  }
  cpu.eip = slot.function;
  call.transfer();
}

void NxCensus::report() const {
  for (const Slot &slot : slots_) {
    if (slot.calls == 0) {
      continue;
    }
    std::string line = std::format("{} vtable {:#x} slot +{:#x}: {} calls, function {:#x}, first arguments",
                                   slot.module,
                                   slot.vtable,
                                   slot.index * 4,
                                   slot.calls,
                                   slot.function);
    for (const std::uint32_t argument : slot.arguments) {
      line += std::format(" {:#x}", argument);
    }
    line += "; from";
    for (const auto &[caller, calls] : slot.callers) {
      line += std::format(" {:#x}:{}", caller, calls);
    }
    lucent::info("nx", "{}", line);
  }
}

} // namespace bl2::physics
