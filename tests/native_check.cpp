// Runs functions of the game that call nothing and their native versions on the same random inputs, and compares the
// results and the memory: for those that no recording holds (native_replay). `native_check Borderlands2.exe [rounds]`,
// with the player's own file.
#include "borderlands2_symbols.hpp"
#include "title/native/native_functions.hpp"

#include "cpu.h"
#include "jit_engine.h"
#include "pe_image.h"

#include <sys/mman.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace exe = bl2::symbols::borderlands2;

constexpr std::uint32_t kStop = 0x00100000; // where the function returns to
constexpr std::uint32_t kStack = 0x20010000;
constexpr std::uint32_t kInputs = 0x30000000;
constexpr std::uint32_t kInputBytes = 0x10000;
constexpr std::uint16_t kWindowsX87Control = 0x027f;

class Guest {
public:
  explicit Guest(const char *executable) {
    constexpr std::size_t kSpan = std::size_t{1} << 32U;
    constexpr std::uint32_t kGuard = 0x10000;
    void *const whole =
        ::mmap(nullptr, kSpan + kGuard, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (whole == MAP_FAILED) {
      throw std::runtime_error("cannot map the guest's 4 GiB");
    }
    memory_ = static_cast<std::uint8_t *>(whole);
    mem_.host = memory_;
    mem_.size = UINT32_MAX;

    std::ifstream stream(executable, std::ios::binary);
    const std::vector<char> file((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    const auto *const bytes = reinterpret_cast<const std::uint8_t *>(file.data());
    X86pPeHeaders headers{};
    if (x86p_pe_parse(bytes, file.size(), &headers) != kX86pPeOk ||
        x86p_pe_map(&mem_, bytes, file.size(), &headers, headers.image_base) != kX86pPeOk) {
      throw std::runtime_error("no executable to map");
    }

    std::array<char, 256> reason{};
    constexpr std::uint32_t kCodeBytes = 1U << 22U;
    engine_ = x86p_jit_engine_create(&mem_, kCodeBytes, 1U << 12U, reason.data(), reason.size());
    if (engine_ == nullptr ||
        x86p_jit_engine_set_host_state(engine_, kWindowsX87Control, reason.data(), reason.size()) == 0) {
      throw std::runtime_error(reason.data());
    }
    x86p_jit_engine_set_intercept(
        engine_,
        [](const X86pCpu *cpu, void * /*user*/, void * /*run_user*/) {
          return cpu->eip == kStop ? 1 : 0;
        },
        nullptr);
  }
  Guest(const Guest &) = delete;
  Guest &operator=(const Guest &) = delete;
  Guest(Guest &&) = delete;
  Guest &operator=(Guest &&) = delete;
  ~Guest() {
    x86p_jit_engine_destroy(engine_);
  }

  [[nodiscard]] std::uint8_t *memory() const {
    return memory_;
  }
  template <typename T> void put(std::uint32_t address, T value) const {
    std::memcpy(memory_ + address, &value, sizeof value);
  }
  void run(X86pCpu &cpu) const {
    std::array<char, 256> reason{};
    const X86pJitRunStatus status =
        x86p_jit_engine_run(engine_, &cpu, nullptr, 1U << 16U, reason.data(), reason.size());
    if (status != kX86pRunIntercept) {
      throw std::runtime_error(std::string("the game's function stopped: ") + reason.data());
    }
  }

private:
  std::uint8_t *memory_ = nullptr;
  X86pMem mem_{};
  X86pJitEngine *engine_ = nullptr;
};

struct Arguments {
  std::uint32_t object = 0;
  std::vector<std::uint32_t> stack;
};

// Fills the inputs of one call at random.
class Inputs {
public:
  explicit Inputs(const Guest &guest) : guest_(guest) {}

  void start() {
    next_ = kInputs;
    std::fill_n(guest_.memory() + kInputs, kInputBytes, std::uint8_t{0});
  }
  std::uint32_t block(std::uint32_t bytes) {
    constexpr std::uint32_t kAlignment = 16;
    const std::uint32_t at = next_;
    next_ += (bytes + kAlignment - 1) / kAlignment * kAlignment;
    if (next_ > kInputs + kInputBytes) {
      throw std::runtime_error("the inputs are too large");
    }
    return at;
  }
  std::uint32_t number(std::uint32_t below) {
    return std::uniform_int_distribution<std::uint32_t>(0, below - 1)(random_);
  }
  std::uint32_t bits() {
    return std::uniform_int_distribution<std::uint32_t>()(random_);
  }
  float real(float limit) {
    return std::uniform_real_distribution<float>(-limit, limit)(random_);
  }
  template <typename T> void put(std::uint32_t address, T value) {
    guest_.put(address, value);
  }
  void vector(std::uint32_t address, float limit) {
    for (std::uint32_t i = 0; i < 3; ++i) {
      put(address + i * 4, real(limit));
    }
  }
  std::uint32_t array(std::uint32_t address, std::uint32_t count, std::uint32_t entry_bytes) {
    const std::uint32_t data = block(std::max(count, 1U) * entry_bytes);
    put(address + exe::Array_data, data);
    put(address + exe::Array_count, count);
    put(address + exe::Array_capacity, count);
    return data;
  }

private:
  const Guest &guest_;
  std::uint32_t next_ = kInputs;
  std::mt19937 random_{1}; // NOLINT(bugprone-random-generator-seed): a difference must come back in the next run
};

std::uint32_t frustum(Inputs &inputs) {
  constexpr std::uint32_t kPlaneGroup = 64;
  const std::uint32_t object = inputs.block(0x120);
  const std::uint32_t count = inputs.number(11);
  std::uint32_t planes = object + exe::Frustum_inlinePlanes;
  if (count > 8 || inputs.number(2) == 0) {
    planes = inputs.block(3 * kPlaneGroup);
    inputs.put(object + exe::Frustum_planes, planes);
  }
  inputs.put(object + exe::Frustum_planeCount, count);
  for (std::uint32_t group = 0; group < 2 || (group < 3 && count > 8); ++group) {
    for (std::uint32_t lane = 0; lane < 4; ++lane) {
      const std::uint32_t at = planes + group * kPlaneGroup + lane * 4;
      for (std::uint32_t part = 0; part < 3; ++part) {
        inputs.put(at + part * 16, inputs.real(1.0F));
      }
      inputs.put(at + 48, inputs.real(900.0F) + 700.0F);
    }
  }
  return object;
}

Arguments touches_box(Inputs &inputs) {
  const std::uint32_t object = frustum(inputs);
  const std::uint32_t center = inputs.block(12);
  const std::uint32_t extent = inputs.block(12);
  inputs.vector(center, 1000.0F);
  inputs.vector(extent, 600.0F);
  return {.object = object, .stack = {center, extent}};
}

Arguments classify_box(Inputs &inputs) {
  Arguments arguments = touches_box(inputs);
  arguments.stack.push_back(inputs.block(4));
  return arguments;
}

std::uint32_t view(Inputs &inputs) {
  const std::uint32_t object = inputs.block(0x800);
  inputs.put(object + exe::SceneView_viewer, inputs.number(4));
  inputs.vector(object + exe::SceneView_origin, 1000.0F);
  inputs.put(object + exe::SceneView_projection, static_cast<float>(inputs.number(2)));
  inputs.put(object + exe::SceneView_levelDistanceScale, inputs.real(0.5F) + 1.0F);
  inputs.put(object + exe::SceneView_squaredDistanceScale, inputs.real(0.5F) + 1.0F);
  return object;
}

Arguments proxy_in_view(Inputs &inputs) {
  const std::uint32_t object = inputs.block(0xe0);
  const std::uint32_t info = inputs.block(0x80);
  inputs.put(object + exe::PrimitiveProxy_sceneInfo, info);
  inputs.put(object + exe::PrimitiveProxy_flags, static_cast<std::uint8_t>(inputs.bits() & inputs.bits()));
  inputs.put(object + exe::PrimitiveProxy_squaredDrawDistance, inputs.real(1.0e6F) + 1.2e6F);
  inputs.put(info + exe::PrimitiveSceneInfo_flags, inputs.bits());
  inputs.put(info + exe::PrimitiveSceneInfo_owner, inputs.number(4));
  inputs.vector(info + exe::PrimitiveSceneInfo_center, 1000.0F);
  const std::uint32_t count = inputs.number(4);
  const std::uint32_t actors = inputs.array(object + exe::PrimitiveProxy_actors, count, 4);
  for (std::uint32_t i = 0; i < count; ++i) {
    inputs.put(actors + i * 4, inputs.number(4));
  }
  return {.object = object, .stack = {view(inputs)}};
}

Arguments visible_meshes(Inputs &inputs) {
  constexpr std::uint32_t kThings = 4;
  constexpr std::uint32_t kMeshes = 16;
  const std::uint32_t object = inputs.block(0x420);
  const std::uint32_t scene = view(inputs);
  inputs.put(object + exe::StaticMeshVisibility_view, scene);
  inputs.array(object + exe::StaticMeshVisibility_visible, kMeshes, 1);
  const std::uint32_t relevances = inputs.array(scene + exe::SceneView_relevances, kThings, 4);
  for (std::uint32_t i = 0; i < kThings; ++i) {
    inputs.put(relevances + i * 4, 0x01000000U | (inputs.number(4) == 0 ? 0U : 4U));
  }
  const std::uint32_t info = inputs.block(0x80);
  inputs.put(info + exe::PrimitiveSceneInfo_number, inputs.number(kThings));
  inputs.put(info + exe::PrimitiveSceneInfo_flags,
             (inputs.number(4) == 0 ? 0x04000000U : 0U) | (inputs.number(8) == 0 ? 0U : 2U));
  inputs.vector(info + exe::PrimitiveSceneInfo_center, 1000.0F);
  for (std::uint32_t i = 0; i < 3; ++i) {
    inputs.put(info + exe::PrimitiveSceneInfo_extent + i * 4, inputs.real(300.0F) + 300.0F);
  }
  const std::uint32_t count = 1 + inputs.number(6);
  const std::uint32_t meshes = inputs.array(info + exe::PrimitiveSceneInfo_staticMeshes, count, 4);
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint32_t mesh = inputs.block(0x80);
    const std::uint32_t level = inputs.number(3);
    inputs.put(meshes + i * 4, mesh);
    inputs.put(mesh + exe::StaticMesh_flags, inputs.bits() | inputs.bits());
    inputs.put(mesh + exe::StaticMesh_level, static_cast<std::uint8_t>(level));
    inputs.put(mesh + exe::StaticMesh_nearest, static_cast<float>(level) * 5.0e5F);
    inputs.put(mesh + exe::StaticMesh_farthest, static_cast<float>(level + 1) * 5.0e5F);
    inputs.put(mesh + exe::StaticMesh_number, inputs.number(kMeshes));
  }
  inputs.put(exe::g_LevelDistanceScale, inputs.real(0.5F) + 1.0F);
  return {.object = object, .stack = {info}};
}

Arguments feature_sets(Inputs &inputs) {
  std::vector<std::uint32_t> sets;
  for (int i = 0; i < 3; ++i) {
    sets.push_back(inputs.block(16));
    for (std::uint32_t word = 0; word < 4; ++word) {
      inputs.put(sets.back() + word * 4, inputs.bits());
    }
  }
  return {.object = 0, .stack = sets};
}

struct Case {
  std::uint32_t address;
  Arguments (*fill)(Inputs &inputs);
  bool answers; // in EAX
};

constexpr std::array kCases{
    Case{exe::Frustum_TouchesBox, touches_box, true},
    Case{exe::Frustum_ClassifyBox, classify_box, true},
    Case{exe::PrimitiveProxy_IsShownIn, proxy_in_view, true},
    Case{exe::PrimitiveProxy_CastsShadowIn, proxy_in_view, true},
    Case{exe::StaticMeshVisibility_Add, visible_meshes, false},
    Case{exe::MaterialUses_Both, feature_sets, true},
};

X86pCpu entered(const Guest &guest, const Arguments &arguments, std::uint32_t address) {
  X86pCpu cpu;
  x86p_cpu_reset(&cpu);
  cpu.x87.control = kWindowsX87Control;
  cpu.eip = address;
  cpu.reg[kX86pEcx] = arguments.object;
  cpu.reg[kX86pEsp] = kStack;
  guest.put(kStack, kStop);
  for (std::uint32_t i = 0; i < arguments.stack.size(); ++i) {
    guest.put(kStack + 4 + i * 4, arguments.stack[i]);
  }
  return cpu;
}

// Whether every round ends alike.
bool check(const Guest &guest, const Case &function, std::uint32_t rounds) {
  const auto natives = bl2::title::native::native_functions();
  const auto native = std::ranges::find(natives, function.address, &bl2::title::native::Function::address);
  if (native == natives.end()) {
    throw std::runtime_error("a function has no native version");
  }
  Inputs inputs(guest);
  std::array<std::uint32_t, 2> answers{};
  std::uint32_t changed = 0;
  std::uint32_t declined = 0;
  for (std::uint32_t round = 0; round < rounds; ++round) {
    inputs.start();
    const Arguments arguments = function.fill(inputs);
    std::uint8_t *const at = guest.memory() + kInputs;
    const std::vector<std::uint8_t> before(at, at + kInputBytes);

    X86pCpu theirs = entered(guest, arguments, function.address);
    guest.run(theirs);
    const std::vector<std::uint8_t> after(at, at + kInputBytes);

    std::ranges::copy(before, at);
    X86pCpu ours = entered(guest, arguments, function.address);
    if (native->leaf(&ours) == 0) {
      ++declined;
      continue;
    }
    const bool same = std::equal(after.begin(), after.end(), at) && ours.eip == kStop &&
                      ours.reg[kX86pEsp] == theirs.reg[kX86pEsp] &&
                      (!function.answers || ours.reg[kX86pEax] == theirs.reg[kX86pEax]);
    if (!same) {
      std::printf("%s: round %u differs: %08x, and the game's %08x\n",
                  native->name,
                  round,
                  ours.reg[kX86pEax],
                  theirs.reg[kX86pEax]);
      return false;
    }
    ++answers.at(theirs.reg[kX86pEax] != 0 ? 1 : 0);
    changed += before != after ? 1 : 0;
  }
  std::printf("%-30s ok: %u rounds, %u declined, memory changed in %u", native->name, rounds, declined, changed);
  if (function.answers) {
    std::printf(", answered 0 in %u and otherwise in %u", answers[0], answers[1]);
  }
  std::printf("\n");
  return true;
}

} // namespace

int main(int argc, char **argv) {
  if (argc < 2) {
    std::fprintf(stderr, "native_check Borderlands2.exe [rounds]\n");
    return 2;
  }
  try {
    const Guest guest(argv[1]);
    bl2::title::native::bind_native_functions({.memory = guest.memory()});
    // The game fills this in as it starts.
    for (std::uint32_t lane = 0; lane < 4; ++lane) {
      guest.put(exe::g_FloatSignMask + lane * 4, 0x7fffffffU);
    }
    const std::uint32_t rounds = argc > 2 ? static_cast<std::uint32_t>(std::strtoul(argv[2], nullptr, 10)) : 100000;
    bool good = true;
    for (const Case &function : kCases) {
      good = check(guest, function, rounds) && good;
    }
    return good ? 0 : 1;
  } catch (const std::exception &error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
  }
}
