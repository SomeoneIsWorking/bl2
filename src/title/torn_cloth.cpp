#include "title/torn_cloth.hpp"

#include "title/engine_objects.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include "cpu.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace bl2::title {
namespace {

using win32guest::services::load32;
using Memory = win32guest::memory::AddressSpace;

static_assert(sizeof(SkinnedVertex) == exe::SkinnedVertex_size);
static_assert(offsetof(SkinnedVertex, colour) == exe::SkinnedVertex_colour);
static_assert(offsetof(SkinnedVertex, tangent) == exe::SkinnedVertex_tangent);
static_assert(offsetof(SkinnedVertex, normal) == exe::SkinnedVertex_normal);

using Axis = std::array<float, 3>;

constexpr float kHalf = 127.5f; // a byte's middle, which stands for 0

Axis axis_of(const std::array<std::uint8_t, 4> &bytes) {
  Axis axis{};
  for (std::size_t i = 0; i < axis.size(); ++i) {
    axis.at(i) = (static_cast<float>(bytes.at(i)) / kHalf) - 1;
  }
  return axis;
}

float dot(const Axis &a, const Axis &b) {
  return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]);
}

// `tangent` turned to lie across `normal`; as it is where the two are one direction.
std::array<std::uint8_t, 4> across(const std::array<std::uint8_t, 4> &tangent,
                                   const std::array<std::uint8_t, 4> &normal) {
  constexpr float kTooShort = 0.05f;
  const Axis up = axis_of(normal);
  Axis along = axis_of(tangent);
  const float shared = dot(along, up) / std::max(dot(up, up), kTooShort);
  for (std::size_t i = 0; i < along.size(); ++i) {
    along.at(i) -= up.at(i) * shared;
  }
  const float length = std::sqrt(dot(along, along));
  std::array<std::uint8_t, 4> turned = tangent;
  if (length > kTooShort) {
    for (std::size_t i = 0; i < along.size(); ++i) {
      turned.at(i) = static_cast<std::uint8_t>(std::clamp(((along.at(i) / length) + 1) * kHalf, 0.0f, 255.0f));
    }
  }
  return turned;
}

struct GuestArray {
  std::uint32_t data = 0;
  std::uint32_t count = 0;
};

GuestArray array_at(const Memory &memory, std::uint32_t address) {
  return {.data = load32(memory, address), .count = load32(memory, address + 4)};
}

template <class Element> std::vector<Element> read(const Memory &memory, const GuestArray &array) {
  std::vector<std::uint8_t> bytes(array.count * sizeof(Element));
  if (!memory.read(array.data, bytes)) {
    throw std::runtime_error("a cloth's arrays are unreadable");
  }
  std::vector<Element> elements(array.count);
  std::memcpy(elements.data(), bytes.data(), bytes.size());
  return elements;
}

// One of the routine's two copies, at the place where it has done all it does for a cloth.
struct Routine {
  const char *name;
  std::uint32_t done;
  // In its frame, below EBP:
  std::uint32_t mesh;
  std::uint32_t mesh_vertices;
  std::uint32_t loaded; // what the instruction at `done` loads
  int loads;            // and into which register
};

constexpr std::uint32_t kLoadBytes = 6; // mov reg, [ebp - disp32]

void finish(const Memory &memory, const Routine &routine, std::uint32_t frame) {
  const std::uint32_t skinned = load32(memory, frame - routine.mesh);
  const std::uint32_t mesh = load32(memory, skinned + exe::SkinnedMesh_mesh);
  if ((load32(memory, mesh + exe::SkeletalMesh_clothFlags) & 1u) == 0 ||
      load32(memory, mesh + exe::SkeletalMesh_weldedCloth) != 0) {
    return;
  }
  const bool in_job = routine.done == exe::SkinnedMesh_SkinInJob_clothDone;
  const std::uint32_t cloth =
      in_job ? load32(memory, frame - routine.loaded) : load32(memory, skinned + exe::SkinnedMesh_frame);
  const GuestArray vertices =
      array_at(memory, in_job ? cloth + exe::SkinnedMeshFrame_vertices : skinned + exe::SkinnedMesh_vertices);
  const GuestArray to_vertex = array_at(memory, mesh + exe::SkeletalMesh_clothToVertex);
  GuestArray parents = array_at(memory, cloth + exe::SkinnedMeshFrame_clothParents);
  // The array has room for more than there are.
  parents.count = std::min(parents.count, load32(memory, cloth + exe::SkinnedMeshFrame_clothCount));
  if (parents.count <= to_vertex.count) {
    return; // not torn yet
  }
  auto all = read<SkinnedVertex>(memory, vertices);
  const std::uint32_t own = load32(memory, frame - routine.mesh_vertices);
  finish_torn_vertices({.to_vertex = read<std::uint32_t>(memory, to_vertex),
                        .parents = read<std::uint32_t>(memory, parents),
                        .mesh_vertices = own},
                       all);
  const auto added = std::span(all).subspan(std::min<std::size_t>(own, all.size()));
  std::vector<std::uint8_t> bytes(added.size_bytes());
  std::memcpy(bytes.data(), added.data(), bytes.size());
  if (!memory.write(vertices.data + (own * exe::SkinnedVertex_size), bytes)) {
    throw std::runtime_error("a cloth's vertices are unwritable");
  }
}

win32guest::process::GuestOverride override_of(const Routine &routine) {
  return {.module = "Borderlands2.exe",
          .address = routine.done,
          .name = routine.name,
          .handler = [routine](win32guest::abi::GuestCall &call, win32guest::process::Process &process) {
            X86pCpu &cpu = call.cpu();
            const std::uint32_t frame = cpu.reg[kX86pEbp];
            finish(process.memory(), routine, frame);
            cpu.reg[routine.loads] = load32(process.memory(), frame - routine.loaded);
            cpu.eip = routine.done + kLoadBytes;
            call.transfer();
          }};
}

} // namespace

void finish_torn_vertices(const TornCloth &cloth, std::span<SkinnedVertex> vertices) {
  const std::size_t began = cloth.to_vertex.size();
  for (std::size_t i = began; i < cloth.parents.size(); ++i) {
    std::size_t from = i;
    // A vertex is torn from one that was there before it.
    while (from >= began && cloth.parents[from] < from) {
      from = cloth.parents[from];
    }
    const std::size_t place = cloth.mesh_vertices + (i - began);
    if (from >= began || place >= vertices.size() || cloth.to_vertex[from] >= vertices.size()) {
      continue;
    }
    const SkinnedVertex &whole = vertices[cloth.to_vertex[from]];
    SkinnedVertex &torn = vertices[place];
    torn.colour = whole.colour;
    torn.tangent = across(whole.tangent, torn.normal);
    torn.normal[3] = whole.normal[3];
  }
}

std::vector<win32guest::process::GuestOverride> torn_cloth_overrides() {
  return {override_of({.name = "SkinnedMesh_CacheVertices_clothDone",
                       .done = exe::SkinnedMesh_CacheVertices_clothDone,
                       .mesh = 0xb8,
                       .mesh_vertices = 0x13c,
                       .loaded = 0xb8,
                       .loads = kX86pEsi}),
          override_of({.name = "SkinnedMesh_SkinInJob_clothDone",
                       .done = exe::SkinnedMesh_SkinInJob_clothDone,
                       .mesh = 0x138,
                       .mesh_vertices = 0x184,
                       .loaded = 0xc0,
                       .loads = kX86pEdi})};
}

} // namespace bl2::title
