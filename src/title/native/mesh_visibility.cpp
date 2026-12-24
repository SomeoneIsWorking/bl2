#include "title/native/mesh_visibility.hpp"

#include "borderlands2_symbols.hpp"
#include "title/native/guest_function.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace bl2::title::native {
namespace {

namespace exe = symbols::borderlands2;

using Vector = std::array<float, 3>;

// PrimitiveProxy.flags
constexpr std::uint32_t kHidden = 0x02;
constexpr std::uint32_t kShownOnlyTo = 0x04; // the actors in the list
constexpr std::uint32_t kHiddenFrom = 0x08;  // the actors in the list
constexpr std::uint32_t kOnlyOwnerSees = 0x10;
constexpr std::uint32_t kOwnerDoesNotSee = 0x20;

struct Proxy {
  Proxy(const Memory &memory, std::uint32_t at)
      : address(at), flags(memory.load<std::uint8_t>(at + exe::PrimitiveProxy_flags)) {}
  std::uint32_t address;
  std::uint32_t flags;
};

// Whether the proxy's list of actors lets the view's own actor see it.
bool list_allows(const Memory &memory, const Proxy &proxy, std::uint32_t viewer) {
  if ((proxy.flags & (kShownOnlyTo | kHiddenFrom)) == 0) {
    return true;
  }
  const std::uint32_t actors = memory.word(proxy.address + exe::PrimitiveProxy_actors + exe::Array_data);
  const std::uint32_t count = memory.word(proxy.address + exe::PrimitiveProxy_actors + exe::Array_count);
  bool listed = false;
  for (std::uint32_t i = 0; i < count && !listed; ++i) {
    listed = memory.word(actors + i * 4) == viewer;
  }
  return !((proxy.flags & kShownOnlyTo) != 0 && !listed) && !((proxy.flags & kHiddenFrom) != 0 && listed);
}

float squared(float value) {
  return value * value;
}

// The square of the distance from `point` to the box. The game adds the sides up in the x87's double precision.
float squared_distance(const Vector &point, const Vector &center, const Vector &extent) {
  std::array<float, 3> below{};
  std::array<float, 3> above{};
  for (std::size_t i = 0; i < point.size(); ++i) {
    const float from_low = point[i] - (center[i] - extent[i]);
    const float from_high = point[i] - (extent[i] + center[i]);
    below[i] = from_low >= 0.0F ? 0.0F : squared(from_low);
    above[i] = from_high >= 0.0F ? squared(from_high) : 0.0F;
  }
  double sum = below[1];
  for (const float side : {below[0], below[2], above[0], above[1], above[2]}) {
    sum += static_cast<double>(side);
  }
  return static_cast<float>(sum);
}

// One thing's static meshes, of which a view draws those of one level of detail.
class StaticMeshes {
public:
  StaticMeshes(const Memory &memory, std::uint32_t scene_info)
      : memory_(memory), meshes_(memory.word(scene_info + exe::PrimitiveSceneInfo_staticMeshes + exe::Array_data)),
        count_(memory.word(scene_info + exe::PrimitiveSceneInfo_staticMeshes + exe::Array_count)) {}

  [[nodiscard]] std::uint32_t count() const {
    return count_;
  }
  [[nodiscard]] std::uint32_t mesh(std::uint32_t index) const {
    return memory_.word(meshes_ + index * 4);
  }
  // The level whose range holds a squared distance; none when no mesh's does.
  [[nodiscard]] std::optional<std::uint8_t> level_at(float distance) const {
    const float scale = squared(memory_.load<float>(exe::g_LevelDistanceScale));
    for (std::uint32_t i = 0; i < count_; ++i) {
      const std::uint32_t candidate = mesh(i);
      const auto level = memory_.load<std::uint8_t>(candidate + exe::StaticMesh_level);
      const float nearest = memory_.load<float>(candidate + exe::StaticMesh_nearest) * (level == 0 ? 1.0F : scale);
      const float farthest = memory_.load<float>(candidate + exe::StaticMesh_farthest) * scale;
      if (nearest <= distance && distance < farthest) {
        return level;
      }
    }
    return std::nullopt;
  }

private:
  const Memory &memory_;
  std::uint32_t meshes_;
  std::uint32_t count_;
};

} // namespace

// __thiscall (view)
int primitive_proxy_shown_in(X86pCpu *cpu) {
  Call call(*cpu);
  const Memory &memory = call.memory;
  const Proxy proxy(memory, call.object());
  const std::uint32_t viewer = memory.word(call.arg(0) + exe::SceneView_viewer);
  const auto shown = [&] {
    if ((proxy.flags & kHidden) != 0) {
      return false;
    }
    if ((proxy.flags & (kOnlyOwnerSees | kOwnerDoesNotSee)) != 0) {
      const std::uint32_t scene_info = memory.word(proxy.address + exe::PrimitiveProxy_sceneInfo);
      const std::uint32_t owner = memory.word(scene_info + exe::PrimitiveSceneInfo_owner);
      if (owner != 0 && (proxy.flags & kOnlyOwnerSees) != 0) {
        return owner == viewer;
      }
      if (owner != 0 && owner == viewer) {
        return false;
      }
    }
    return list_allows(memory, proxy, viewer);
  };
  return call.result(shown() ? 1 : 0).returns(1);
}

// __thiscall (view)
int primitive_proxy_casts_shadow_in(X86pCpu *cpu) {
  Call call(*cpu);
  const Memory &memory = call.memory;
  const Proxy proxy(memory, call.object());
  const std::uint32_t view = call.arg(0);
  const std::uint32_t scene_info = memory.word(proxy.address + exe::PrimitiveProxy_sceneInfo);
  const std::uint32_t info_flags = memory.word(scene_info + exe::PrimitiveSceneInfo_flags);
  constexpr std::uint32_t kCastsShadow = 0x0a;
  constexpr std::uint32_t kCastsHiddenShadow = 0x10;
  const auto casts = [&] {
    if ((info_flags & kCastsShadow) == 0) {
      return false;
    }
    if ((proxy.flags & kHidden) != 0 || !list_allows(memory, proxy, memory.word(view + exe::SceneView_viewer))) {
      return (info_flags & kCastsHiddenShadow) != 0;
    }
    if (!(memory.load<float>(view + exe::SceneView_projection) > memory.load<float>(exe::k_SmallestPerspective))) {
      return true;
    }
    const auto center = memory.load<Vector>(scene_info + exe::PrimitiveSceneInfo_center);
    const auto origin = memory.load<Vector>(view + exe::SceneView_origin);
    const float distance =
        (squared(center[0] - origin[0]) + squared(center[1] - origin[1]) + squared(center[2] - origin[2])) *
        memory.load<float>(view + exe::SceneView_squaredDistanceScale);
    return !(distance > memory.load<float>(proxy.address + exe::PrimitiveProxy_squaredDrawDistance));
  };
  return call.result(casts() ? 1 : 0).returns(1);
}

// __thiscall (scene info): marks the static meshes the view draws of one thing
int static_mesh_visibility_add(X86pCpu *cpu) {
  constexpr std::uint32_t kCandidate = 0x08;        // of StaticMesh.flags
  constexpr std::uint32_t kDrawn = 0x1800;          // of StaticMesh.flags
  constexpr std::uint32_t kHasCandidates = 0x02;    // of PrimitiveSceneInfo.flags
  constexpr std::uint32_t kEveryLevel = 0x04000000; // of PrimitiveSceneInfo.flags
  constexpr std::uint32_t kRelevanceKnown = 0x01000000;
  constexpr std::uint32_t kStaticRelevance = 0x04;
  Call call(*cpu);
  const Memory &memory = call.memory;
  const std::uint32_t object = call.object();
  const std::uint32_t scene_info = call.arg(0);
  const std::uint32_t flags = memory.word(scene_info + exe::PrimitiveSceneInfo_flags);
  if ((flags & kHasCandidates) == 0) {
    return call.returns(1);
  }
  const StaticMeshes meshes(memory, scene_info);
  const std::uint32_t view = memory.word(object + exe::StaticMeshVisibility_view);
  // Things without static meshes are listed, and a view asks a thing once what it is: both the game's own code does.
  if (meshes.count() == 0 || view == 0) {
    return kDeclined;
  }
  const std::uint32_t number = memory.word(scene_info + exe::PrimitiveSceneInfo_number);
  if (number >= memory.word(view + exe::SceneView_relevances + exe::Array_count)) {
    return kDeclined;
  }
  const std::uint32_t relevance =
      memory.word(memory.word(view + exe::SceneView_relevances + exe::Array_data) + number * 4);
  if ((relevance & kRelevanceKnown) == 0) {
    return kDeclined;
  }
  if ((relevance & kStaticRelevance) == 0) {
    return call.returns(1);
  }

  const std::uint32_t visible = memory.word(object + exe::StaticMeshVisibility_visible + exe::Array_data);
  const auto mark = [&](std::uint32_t mesh) {
    memory.store<std::uint8_t>(visible + memory.word(mesh + exe::StaticMesh_number), 1);
  };
  bool any = false;
  if ((flags & kEveryLevel) != 0) {
    for (std::uint32_t i = 0; i < meshes.count(); ++i) {
      const std::uint32_t mesh = meshes.mesh(i);
      if ((memory.word(mesh + exe::StaticMesh_flags) & kDrawn) != 0) {
        mark(mesh);
        any = true;
      }
    }
  } else {
    const float distance = squared(memory.load<float>(view + exe::SceneView_levelDistanceScale)) *
                           squared_distance(memory.load<Vector>(view + exe::SceneView_origin),
                                            memory.load<Vector>(scene_info + exe::PrimitiveSceneInfo_center),
                                            memory.load<Vector>(scene_info + exe::PrimitiveSceneInfo_extent));
    const std::optional<std::uint8_t> level = meshes.level_at(distance);
    if (!level) {
      return call.returns(1);
    }
    for (std::uint32_t i = 0; i < meshes.count(); ++i) {
      const std::uint32_t mesh = meshes.mesh(i);
      const std::uint32_t mesh_flags = memory.word(mesh + exe::StaticMesh_flags);
      if ((mesh_flags & kCandidate) != 0 && (mesh_flags & kDrawn) != 0 &&
          memory.load<std::uint8_t>(mesh + exe::StaticMesh_level) == *level) {
        mark(mesh);
        any = true;
      }
    }
  }
  if (any) {
    const std::uint32_t count = object + exe::StaticMeshVisibility_thingCount;
    memory.store(count, memory.word(count) + 1);
  }
  return call.returns(1);
}

} // namespace bl2::title::native
