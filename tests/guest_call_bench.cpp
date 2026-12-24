// What the guest pays to call the host: a loop of the Direct3D and critical section calls one draw of a Borderlands 2
// level makes, run through the shipping call path against a device that does nothing. It counts every call that
// arrives, so it is also a test. `guest_call_bench [frames]`; needs no game files, GPU or display.
// `guest_call_bench locks` has four guest threads count under one critical section, and checks that no count is lost.
#include "win32guest/d3d9/method_marshal.hpp"
#include "win32guest/image/image_file.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/standard_catalog.hpp"

#include <linux/perf_event.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace w32 = win32guest;

constexpr std::uint32_t kDrawsPerFrame = 856;
constexpr std::uint32_t kImageBase = 0x00400000;
constexpr std::uint32_t kCode = kImageBase + 0x1000;
constexpr std::uint32_t kCodeBytes = 0x4000;
constexpr std::uint32_t kData = kCode + kCodeBytes;
constexpr std::uint32_t kConstants = kData + 0x100;
constexpr std::uint32_t kSection = kData + 0x200;

// The smallest executable the loader maps: one section, all zero, that the bench writes its code into.
void write_executable(const fs::path &path) {
  std::vector<std::uint8_t> file(0x400, 0);
  const auto put = [&file](std::size_t at, auto value) {
    std::memcpy(file.data() + at, &value, sizeof(value));
  };
  constexpr std::size_t kPe = 0x40;
  constexpr std::size_t kOptional = kPe + 24;
  constexpr std::size_t kOptionalBytes = 96 + 16 * 8;
  constexpr std::size_t kSectionHeader = kOptional + kOptionalBytes;
  put(0, std::uint16_t{0x5a4d});
  put(0x3c, std::uint32_t{kPe});
  put(kPe, std::uint32_t{0x4550});
  put(kPe + 4, std::uint16_t{0x14c});
  put(kPe + 6, std::uint16_t{1});
  put(kPe + 20, std::uint16_t{kOptionalBytes});
  put(kPe + 22, std::uint16_t{0x103}); // no relocations, executable, 32-bit
  put(kOptional, std::uint16_t{0x10b});
  put(kOptional + 16, kCode - kImageBase);
  put(kOptional + 28, kImageBase);
  put(kOptional + 32, std::uint32_t{0x1000});
  put(kOptional + 36, std::uint32_t{0x200});
  put(kOptional + 56, std::uint32_t{0x1000 + kCodeBytes + 0x1000});
  put(kOptional + 60, std::uint32_t{0x200});
  put(kOptional + 68, std::uint16_t{3});
  put(kOptional + 92, std::uint32_t{16});
  std::memcpy(file.data() + kSectionHeader, ".text", 5);
  put(kSectionHeader + 8, std::uint32_t{kCodeBytes + 0x1000});
  put(kSectionHeader + 12, kCode - kImageBase);
  put(kSectionHeader + 16, std::uint32_t{0x200});
  put(kSectionHeader + 20, std::uint32_t{0x200});
  put(kSectionHeader + 36, std::uint32_t{0xe0000020});
  std::ofstream out(path, std::ios::binary);
  out.write(reinterpret_cast<const char *>(file.data()), static_cast<std::streamsize>(file.size()));
  if (!out) {
    throw std::runtime_error("cannot write " + path.string());
  }
}

// A host COM object whose every method counts the call and returns 0.
struct IdleObject {
  void *const *vtable;
  std::uint64_t calls = 0;
};

long idle(IdleObject *self) {
  ++self->calls;
  return 0;
}

std::array<void *, 160> idle_methods() {
  std::array<void *, 160> methods{};
  methods.fill(reinterpret_cast<void *>(&idle));
  return methods;
}

// The guest address holding the address of a KERNEL32 function.
struct Import {
  std::uint32_t slot;
};

class Assembler {
public:
  void bytes(std::initializer_list<std::uint8_t> values) {
    code_.insert(code_.end(), values);
  }
  void dword(std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) {
      code_.push_back(static_cast<std::uint8_t>(value >> shift));
    }
  }
  void push(std::uint32_t value) {
    bytes({0x68});
    dword(value);
  }
  // device->method(arguments...), as a C++ compiler calls it.
  void call_method(std::uint32_t object, std::span<const std::uint32_t> arguments, std::size_t slot) {
    for (auto argument = arguments.rbegin(); argument != arguments.rend(); ++argument) {
      push(*argument);
    }
    bytes({0xb8}); // mov eax, object
    dword(object);
    bytes({0x8b, 0x08, 0x50, 0xff, 0x91}); // mov ecx, [eax]; push eax; call [ecx + slot * 4]
    dword(static_cast<std::uint32_t>(slot * 4));
  }
  // An import called through its slot in the import table.
  void call_import(Import function, std::uint32_t argument) {
    push(argument);
    bytes({0xff, 0x15});
    dword(function.slot);
  }
  [[nodiscard]] std::uint32_t here() const {
    return kCode + static_cast<std::uint32_t>(code_.size());
  }
  [[nodiscard]] const std::vector<std::uint8_t> &code() const {
    return code_;
  }

private:
  std::vector<std::uint8_t> code_;
};

// The calling thread's user-mode instructions and cycles; -1 where the kernel does not allow counting.
class ThreadCounter {
public:
  explicit ThreadCounter(std::uint64_t event) {
    perf_event_attr attributes{};
    attributes.type = PERF_TYPE_HARDWARE;
    attributes.size = sizeof(attributes);
    attributes.config = event;
    attributes.exclude_kernel = 1;
    attributes.exclude_hv = 1;
    file_ = static_cast<int>(::syscall(SYS_perf_event_open, &attributes, 0, -1, -1, 0));
  }
  ~ThreadCounter() {
    if (file_ >= 0) {
      ::close(file_);
    }
  }
  ThreadCounter(const ThreadCounter &) = delete;
  ThreadCounter &operator=(const ThreadCounter &) = delete;
  ThreadCounter(ThreadCounter &&) = delete;
  ThreadCounter &operator=(ThreadCounter &&) = delete;
  [[nodiscard]] double read() const {
    std::uint64_t value = 0;
    return file_ >= 0 && ::read(file_, &value, sizeof(value)) == sizeof(value) ? static_cast<double>(value) : -1.0;
  }

private:
  int file_ = -1;
};

struct MethodCall {
  std::string_view method;
  std::uint32_t times;
  std::vector<std::uint32_t> arguments;
};

std::size_t slot_of(std::string_view method) {
  const auto slots = w32::d3d9::interface_slots<IDirect3DDevice9>();
  const std::string symbol = "IDirect3DDevice9::" + std::string(method);
  for (std::size_t slot = 0; slot < slots.size(); ++slot) {
    if (slots[slot].name.symbol == symbol) {
      return slot;
    }
  }
  throw std::logic_error("no slot " + symbol);
}

// The bench's guest process: the empty executable, whose section it writes, and what the port gives a process.
class Guest {
public:
  Guest() {
    fs::create_directory(folder_);
    write_executable(folder_ / "bench.exe");
    w32::d3d9::add_d3d9_services(catalog_);
    auto owned = std::make_unique<w32::d3d9::Bridge>();
    bridge_ = owned.get();
    w32::process::ProcessOptions options;
    options.mounts.push_back({"C:\\Bench", folder_});
    options.hidden_windows = true;
    options.silent_audio = true;
    options.extensions.push_back(std::move(owned));
    process_ = std::make_unique<w32::process::Process>(
        w32::image::ImageFile(folder_ / "bench.exe"), catalog_, std::move(options));
  }
  ~Guest() {
    std::error_code ignored;
    fs::remove(folder_ / "bench.exe", ignored);
    fs::remove(folder_, ignored);
  }
  Guest(const Guest &) = delete;
  Guest &operator=(const Guest &) = delete;
  Guest(Guest &&) = delete;
  Guest &operator=(Guest &&) = delete;

  [[nodiscard]] w32::process::Process &process() {
    return *process_;
  }
  [[nodiscard]] w32::d3d9::Bridge &bridge() {
    return *bridge_;
  }
  Import import(std::string_view symbol) {
    const std::uint32_t slot = next_import_;
    next_import_ += 4;
    if (!process_->memory().write32(slot, process_->thunks().bind({"kernel32.dll", symbol}))) {
      throw std::runtime_error("cannot write the import table");
    }
    return {slot};
  }
  // Runs `code` from the executable's entry point; what it returns.
  std::uint32_t run(const Assembler &code) {
    if (code.code().size() > kCodeBytes || !process_->memory().write(kCode, code.code())) {
      throw std::runtime_error("cannot write the bench's code");
    }
    return process_->run();
  }

private:
  fs::path folder_ = fs::temp_directory_path() / ("guest_call_bench-" + std::to_string(::getpid()));
  w32::imports::Catalog catalog_ = w32::services::standard_catalog();
  w32::d3d9::Bridge *bridge_ = nullptr;
  std::unique_ptr<w32::process::Process> process_;
  std::uint32_t next_import_ = kData;
};

int run_locks() {
  constexpr std::uint32_t kThreads = 4;
  constexpr std::uint32_t kRounds = 200'000;
  constexpr std::uint32_t kCounter = kData + 0x300;
  constexpr std::uint32_t kInfinite = 0xffffffff;
  Guest guest;
  const Import initialize = guest.import("InitializeCriticalSection");
  const Import enter = guest.import("EnterCriticalSection");
  const Import try_enter = guest.import("TryEnterCriticalSection");
  const Import leave = guest.import("LeaveCriticalSection");
  const Import create_thread = guest.import("CreateThread");
  const Import wait = guest.import("WaitForSingleObject");

  Assembler code;
  code.bytes({0xe9}); // jmp main
  code.dword(0x200 - 5);
  // The thread: [esp + 4] is 0 for the one that only ever tries.
  const std::uint32_t thread = code.here();
  code.bytes({0x53, 0x56, 0x8b, 0x74, 0x24, 0x0c, 0xbb}); // push ebx; push esi; mov esi, [esp + 12]; mov ebx, rounds
  code.dword(kRounds);
  const std::uint32_t round = code.here();
  code.bytes({0x85, 0xf6, 0x74, 0x0d}); // test esi, esi; jz tries
  code.call_import(enter, kSection);
  code.bytes({0xeb, 0x0f}); // jmp entered
  code.call_import(try_enter, kSection);
  code.bytes({0x85, 0xc0, 0x74, 0xf1}); // test eax, eax; jz tries
  // Entered: again, which its owner may, then a count another thread's would lose.
  code.call_import(enter, kSection);
  code.bytes({0xa1}); // mov eax, [counter]
  code.dword(kCounter);
  code.bytes({0x40, 0x50}); // inc eax; push eax
  code.call_import(leave, kSection);
  code.bytes({0x58, 0xa3}); // pop eax; mov [counter], eax
  code.dword(kCounter);
  code.call_import(leave, kSection);
  code.bytes({0x4b, 0x0f, 0x85}); // dec ebx; jnz round
  code.dword(round - (code.here() + 4));
  code.bytes({0x31, 0xc0, 0x5e, 0x5b, 0xc2, 0x04, 0x00}); // xor eax, eax; pop esi; pop ebx; ret 4
  while (code.here() < kCode + 0x200) {
    code.bytes({0xcc});
  }
  code.call_import(initialize, kSection);
  for (std::uint32_t index = 0; index < kThreads; ++index) {
    for (const std::uint32_t argument : {0U, 0U, index, thread, 0U}) {
      code.push(argument);
    }
    code.call_import(create_thread, 0);
    code.bytes({0x50}); // push eax: the handle
  }
  for (std::uint32_t index = 0; index < kThreads; ++index) {
    code.bytes({0x58}); // pop eax
    code.push(kInfinite);
    code.bytes({0x50, 0xff, 0x15}); // push eax; call [WaitForSingleObject]
    code.dword(wait.slot);
  }
  code.bytes({0xa1}); // mov eax, [counter]; ret
  code.dword(kCounter);
  code.bytes({0xc3});
  const auto start = std::chrono::steady_clock::now();
  const std::uint32_t counted = guest.run(code);
  const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
  std::printf("%s: %u of %u counted by %u threads in %.2f s\n",
              counted == kThreads * kRounds ? "ok" : "FAIL",
              counted,
              kThreads * kRounds,
              kThreads,
              elapsed.count());
  return counted == kThreads * kRounds ? 0 : 1;
}

int run_calls(std::uint32_t frames) {
  Guest guest;
  w32::process::Process &process = guest.process();
  w32::d3d9::Bridge &bridge = guest.bridge();

  const std::array<void *, 160> methods = idle_methods();
  IdleObject host_device{.vtable = methods.data()};
  std::array<IdleObject, 5> host_objects;
  host_objects.fill({.vtable = methods.data()});
  const std::uint32_t device = bridge.guest(process, &host_device, w32::d3d9::interface_slots<IDirect3DDevice9>());
  const std::uint32_t texture =
      bridge.guest(process, &host_objects[0], w32::d3d9::interface_slots<IDirect3DTexture9>());
  const std::uint32_t vertices =
      bridge.guest(process, &host_objects[1], w32::d3d9::interface_slots<IDirect3DVertexBuffer9>());
  const std::uint32_t indices =
      bridge.guest(process, &host_objects[2], w32::d3d9::interface_slots<IDirect3DIndexBuffer9>());
  const std::uint32_t vertex_shader =
      bridge.guest(process, &host_objects[3], w32::d3d9::interface_slots<IDirect3DVertexShader9>());
  const std::uint32_t pixel_shader =
      bridge.guest(process, &host_objects[4], w32::d3d9::interface_slots<IDirect3DPixelShader9>());

  // One draw's share of a frame of the Sanctuary save's level.
  const std::vector<MethodCall> draw = {
      {"SetSamplerState", 13, {0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP}},
      {"SetRenderState", 10, {D3DRS_ZENABLE, 1}},
      {"SetTexture", 3, {0, texture}},
      {"SetStreamSource", 2, {0, vertices, 0, 32}},
      {"SetStreamSourceFreq", 2, {0, 1}},
      {"SetIndices", 1, {indices}},
      {"SetVertexShader", 1, {vertex_shader}},
      {"SetPixelShader", 1, {pixel_shader}},
      {"SetVertexShaderConstantF", 1, {0, kConstants, 4}},
      {"TestCooperativeLevel", 1, {}},
      {"DrawIndexedPrimitive", 1, {D3DPT_TRIANGLELIST, 0, 0, 100, 0, 50}},
  };
  constexpr std::uint32_t kLockPairs = 2;

  const Import initialize = guest.import("InitializeCriticalSection");
  const Import try_enter = guest.import("TryEnterCriticalSection");
  const Import leave = guest.import("LeaveCriticalSection");

  Assembler code;
  code.bytes({0x53, 0x56, 0x31, 0xf6}); // push ebx; push esi; xor esi, esi
  code.call_import(initialize, kSection);
  code.bytes({0xbb}); // mov ebx, draws
  code.dword(frames * kDrawsPerFrame);
  const std::uint32_t loop = code.here();
  std::uint32_t method_calls = 0;
  for (std::uint32_t pair = 0; pair < kLockPairs; ++pair) {
    code.call_import(try_enter, kSection);
    code.bytes({0x01, 0xc6}); // add esi, eax: 1 for each entry
    code.call_import(leave, kSection);
  }
  for (const MethodCall &call : draw) {
    for (std::uint32_t time = 0; time < call.times; ++time) {
      code.call_method(device, call.arguments, slot_of(call.method));
      code.bytes({0x01, 0xc6}); // add esi, eax: 0 for each method
      ++method_calls;
    }
  }
  code.bytes({0x4b, 0x0f, 0x85}); // dec ebx; jnz loop
  code.dword(loop - (code.here() + 4));
  code.bytes({0x89, 0xf0, 0x5e, 0x5b, 0xc3}); // mov eax, esi; pop esi; pop ebx; ret

  const ThreadCounter instructions(PERF_COUNT_HW_INSTRUCTIONS);
  const ThreadCounter cycles(PERF_COUNT_HW_CPU_CYCLES);
  const double instructions_before = instructions.read();
  const double cycles_before = cycles.read();
  const auto start = std::chrono::steady_clock::now();
  const std::uint32_t entered = guest.run(code);
  const std::chrono::duration<double, std::nano> elapsed = std::chrono::steady_clock::now() - start;
  const double draws = static_cast<double>(frames) * kDrawsPerFrame;
  const double calls = draws * (method_calls + 2 * kLockPairs);
  std::printf("%u calls a draw, %u draws a frame, %u frames\n", method_calls + 2 * kLockPairs, kDrawsPerFrame, frames);
  std::printf("a call: %.1f instructions, %.1f cycles, %.1f ns\n",
              (instructions.read() - instructions_before) / calls,
              (cycles.read() - cycles_before) / calls,
              elapsed.count() / calls);
  std::printf("a frame: %.2f M instructions, %.2f M cycles, %.2f ms\n",
              (instructions.read() - instructions_before) / frames / 1e6,
              (cycles.read() - cycles_before) / frames / 1e6,
              elapsed.count() / frames / 1e6);
  const auto expected_calls = static_cast<std::uint64_t>(draws) * method_calls;
  const auto expected_entries = static_cast<std::uint32_t>(draws) * kLockPairs;
  if (host_device.calls != expected_calls || entered != expected_entries) {
    std::printf("FAIL: %llu of %llu methods called, %u of %u sections entered\n",
                static_cast<unsigned long long>(host_device.calls),
                static_cast<unsigned long long>(expected_calls),
                entered,
                expected_entries);
    return 1;
  }
  std::printf("ok: every call arrived\n");
  return 0;
}

} // namespace

int main(int argc, char **argv) {
  try {
    if (argc > 1 && std::string_view(argv[1]) == "locks") {
      return run_locks();
    }
    return run_calls(argc > 1 ? static_cast<std::uint32_t>(std::strtoul(argv[1], nullptr, 10)) : 100);
  } catch (const std::exception &failure) {
    std::fprintf(stderr, "guest_call_bench: %s\n", failure.what());
    return 1;
  }
}
