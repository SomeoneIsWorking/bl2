#include "physics/nx_cloths.hpp"
#include "physics/moving_shapes.hpp"

#include "physics/level_bricks.hpp"
#include "physics/nx_world.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace bl2::physics {
namespace {

// How near a moving shape is looked for, in metres.
constexpr float kReachOut = 0.25f;
// A cloth slower than this everywhere for this long sleeps, unless the game says otherwise.
constexpr float kSleepSpeed = 0.15f;
constexpr float kStillBeforeSleep = 0.5f;
// Places a step may tear one cloth at by its stretch.
constexpr std::size_t kMostTears = 4;
constexpr float kLeastThickness = 0.005f;

JPH::Vec3 vec3(const Real3 &v) {
  return {v[0], v[1], v[2]};
}

} // namespace

Real3 ClothHold::now() const {
  return real3(actor == nullptr ? place : actor->pose().apply(place));
}

std::vector<Real3> NxCloth::positions() const {
  std::vector<Real3> all;
  all.reserve(vertices.size());
  for (const NxClothVertex &vertex : vertices) {
    all.push_back(vertex.position);
  }
  return all;
}

JPH::AABox NxCloth::bounds() const {
  JPH::AABox box;
  for (const NxClothVertex &vertex : vertices) {
    box.Encapsulate(vec3(vertex.position));
  }
  return box;
}

void NxCloths::add(NxCloth &cloth) {
  cloth.first_slot = first_gap(cloths_, cloth.limit);
  slots_ = std::max(slots_, cloth.first_slot + cloth.limit);
  const auto gap = std::ranges::find(cloths_, nullptr);
  cloth.index = static_cast<std::uint32_t>(gap - cloths_.begin());
  if (gap == cloths_.end()) {
    cloths_.push_back(&cloth);
  } else {
    *gap = &cloth;
  }
  for (std::uint32_t i = 0; i < cloth.vertices.size(); ++i) {
    cloth.vertices[i].born = started_ + 1;
    command(cloth, i);
  }
}

void NxCloths::remove(NxCloth &cloth) {
  for (std::uint32_t i = 0; i < cloth.vertices.size(); ++i) {
    commands_.put({.vertex = {}, .slot = cloth.first_slot + i});
  }
  cloths_.at(cloth.index) = nullptr;
  edges_changed_ = true;
}

void NxCloths::command(const NxCloth &cloth, std::uint32_t vertex) {
  const NxClothVertex &v = cloth.vertices.at(vertex);
  commands_.put({.vertex = {.position = v.position, .velocity = v.velocity, .cloth = cloth.index},
                 .slot = cloth.first_slot + vertex});
}

void NxCloths::place(NxCloth &cloth, std::uint32_t vertex, const Real3 &position, const Real3 &velocity) {
  NxClothVertex &v = cloth.vertices.at(vertex);
  v.position = position;
  v.velocity = velocity;
  v.push = {};
  v.born = started_ + 1;
  command(cloth, vertex);
  cloth.wake();
}

void NxCloths::push(NxCloth &cloth, std::uint32_t vertex, const Real3 &change) {
  NxClothVertex &v = cloth.vertices.at(vertex);
  if (change == Real3{} || v.hold) {
    return;
  }
  for (std::size_t axis = 0; axis < change.size(); ++axis) {
    v.push.at(axis) += change.at(axis);
    v.velocity.at(axis) += change.at(axis);
  }
  cloth.wake();
}

void NxCloths::hold(NxCloth &cloth, std::uint32_t vertex, const ClothHold &hold) {
  NxClothVertex &v = cloth.vertices.at(vertex);
  if (!v.hold || v.hold->actor != hold.actor || !v.hold->place.IsClose(hold.place, 1.0e-8f)) {
    v.hold = hold;
    cloth.wake();
  }
}

void NxCloths::let_go(NxCloth &cloth, std::uint32_t vertex) {
  cloth.vertices.at(vertex).hold.reset();
  cloth.wake();
}

void NxCloths::forget(const NxActor &actor) {
  for (NxCloth *cloth : cloths_) {
    if (cloth == nullptr) {
      continue;
    }
    for (NxClothVertex &vertex : cloth->vertices) {
      if (vertex.hold && vertex.hold->actor == &actor) {
        vertex.hold = ClothHold{.place = vec3(vertex.hold->now())};
      }
    }
  }
}

// Tearing gave the surface vertices past `from`: each starts where the one it was torn from is.
void NxCloths::grown(NxCloth &cloth, std::uint32_t from) {
  for (std::uint32_t i = from; i < cloth.surface.rest.size(); ++i) {
    const auto &place = cloth.vertices[i].position;
    lucent::debug("physics", "cloth {:#x} torn at {:.2f} {:.2f} {:.2f}", cloth.address, place[0], place[1], place[2]);
    command(cloth, i);
  }
  cloth.edges_changed = true;
  cloth.surface_changed = true;
  cloth.wake();
}

void NxCloths::tear(NxCloth &cloth, std::uint32_t vertex, const Real3 &direction) {
  const auto count = static_cast<std::uint32_t>(cloth.vertices.size());
  if (count >= cloth.limit || cloth.vertices.at(vertex).hold ||
      !tear_at(cloth.surface, vertex, direction, cloth.positions())) {
    return;
  }
  NxClothVertex torn = cloth.vertices.at(vertex);
  torn.born = started_ + 1;
  cloth.vertices.push_back(torn);
  ++tears_;
  grown(cloth, count);
}

void NxCloths::tear_overstretched(const std::vector<float> &stretch) {
  constexpr float kNeverTears = 1.05f; // PhysX's least factor is above it
  std::vector<std::size_t> pulled;
  for (std::size_t i = 0; i < std::min(stretch.size(), sent_edges_.size()); ++i) {
    if (stretch[i] > kNeverTears) {
      pulled.push_back(i);
    }
  }
  for (NxCloth *cloth : cloths_) {
    if (cloth == nullptr || (cloth->flags & nx::kClothTearable) == 0) {
      continue;
    }
    std::vector<std::pair<float, std::size_t>> over;
    for (const std::size_t i : pulled) {
      const ClothEdge &edge = sent_edges_[i];
      if (stretch[i] > cloth->traits.tear_factor && edge.a >= cloth->first_slot &&
          std::max(edge.a, edge.b) - cloth->first_slot < cloth->vertices.size()) {
        over.emplace_back(stretch[i], i);
      }
    }
    std::ranges::sort(over, std::ranges::greater{});
    over.resize(std::min(over.size(), kMostTears));
    for (const auto &[by, i] : over) {
      const std::uint32_t a = sent_edges_[i].a - cloth->first_slot;
      const std::uint32_t b = sent_edges_[i].b - cloth->first_slot;
      const auto count = static_cast<std::uint32_t>(cloth->vertices.size());
      if (count >= cloth->limit || cloth->vertices[a].born > started_ || cloth->vertices[b].born > started_) {
        break;
      }
      const auto torn = physics::tear(cloth->surface, a, b, cloth->positions(), [&](std::uint32_t vertex) {
        return cloth->vertices[vertex].hold.has_value();
      });
      if (torn) {
        NxClothVertex vertex = cloth->vertices[torn->from];
        vertex.born = started_ + 1;
        cloth->vertices.push_back(vertex);
        ++tears_;
        grown(*cloth, count);
      }
    }
  }
}

void NxCloths::advance(float seconds) {
  since_step_ += seconds;
  for (NxCloth *cloth : cloths_) {
    // What holds a sleeping cloth may have moved.
    if (cloth != nullptr && cloth->asleep && std::ranges::any_of(cloth->vertices, [](const NxClothVertex &vertex) {
          constexpr float kMoved = 1.0e-6f; // metres squared
          return vertex.hold && (vec3(vertex.hold->now()) - vec3(vertex.position)).LengthSq() > kMoved;
        })) {
      cloth->wake();
    }
  }
}

bool NxCloths::busy() const {
  return !commands_.empty() || edges_changed_ || std::ranges::any_of(cloths_, [](const NxCloth *cloth) {
    return cloth != nullptr && !cloth->asleep;
  });
}

void NxCloths::add_places(std::vector<JPH::AABox> &places) const {
  for (const NxCloth *cloth : cloths_) {
    if (cloth != nullptr && (cloth->flags & nx::kClothNoCollision) == 0) {
      JPH::AABox box = cloth->bounds();
      box.ExpandBy(JPH::Vec3::sReplicate(kReachOut + cloth->traits.thickness));
      places.push_back(box);
    }
  }
}

void NxCloths::wake_all() {
  for (NxCloth *cloth : cloths_) {
    if (cloth != nullptr) {
      cloth->wake();
    }
  }
}

ClothSettings NxCloths::settings_of(const NxCloth &cloth) {
  const JPH::Vec3 gravity = (cloth.flags & nx::kClothGravity) != 0 ? world_.system().GetGravity() : JPH::Vec3::sZero();
  return {.acceleration = real3(gravity + cloth.external),
          .damping = (cloth.flags & nx::kClothDamping) != 0 ? cloth.traits.damping : 0,
          .thickness = std::max(cloth.traits.thickness, kLeastThickness),
          .friction = cloth.traits.friction,
          .level = (cloth.flags & nx::kClothNoCollision) != 0 ? kNoLevel : level_.level_for(cloth.group, cloth.mask),
          .first_slot = cloth.first_slot,
          .slots = static_cast<std::uint32_t>(cloth.vertices.size()),
          .first_run = cloth.first_run,
          .runs = cloth.runs,
          .lightness = cloth.traits.density > 0 ? 1 / cloth.traits.density : 1};
}

ClothEdges NxCloths::all_edges() {
  ClothEdges all;
  for (NxCloth *cloth : cloths_) {
    if (cloth == nullptr) {
      continue;
    }
    cloth->edges_changed = false;
    const bool bends = (cloth->flags & nx::kClothBending) != 0;
    cloth->first_run = static_cast<std::uint32_t>(all.runs.size());
    cloth->runs = add_in_runs(
        edges_of(cloth->surface,
                 {.stretch = cloth->traits.stretching_stiffness, .bend = bends ? cloth->traits.bending_stiffness : 0},
                 cloth->first_slot),
        all);
  }
  return all;
}

ClothStep NxCloths::take_step() {
  ClothStep step;
  step.slots = slots_;
  step.commands = commands_.take();
  step.inputs.resize(slots_);
  step.cloths.resize(cloths_.size());
  if (std::exchange(edges_changed_, false) || std::ranges::any_of(cloths_, [](const NxCloth *cloth) {
        return cloth != nullptr && cloth->edges_changed;
      })) {
    step.edges = all_edges();
    sent_edges_ = step.edges->edges;
  }
  for (NxCloth *cloth : cloths_) {
    if (cloth == nullptr) {
      continue;
    }
    const ClothSettings &settings = step.cloths.at(cloth->index) = settings_of(*cloth);
    for (std::size_t i = 0; i < cloth->vertices.size(); ++i) {
      NxClothVertex &vertex = cloth->vertices[i];
      ClothInput &input = step.inputs.at(cloth->first_slot + i);
      input = vertex.hold ? ClothInput{.value = vertex.hold->now(), .held = 1} : ClothInput{.value = vertex.push};
      vertex.push = {};
      level_.want(settings.level, vertex.position);
    }
  }
  ++started_;
  return step;
}

void NxCloths::take_results(const SolverResults &results) {
  const float seconds = std::exchange(since_step_, 0.0f);
  for (NxCloth *cloth : cloths_) {
    if (cloth == nullptr) {
      continue;
    }
    float fastest = 0;
    for (std::uint32_t i = 0; i < cloth->vertices.size(); ++i) {
      NxClothVertex &vertex = cloth->vertices[i];
      if (vertex.born > started_) {
        fastest = kSleepSpeed;
        continue;
      }
      const ClothVertex &now = results.vertices.at(cloth->first_slot + i);
      const float speed = vec3(now.velocity).Length();
      if (!std::isfinite(speed) || !std::isfinite(vec3(now.position).LengthSq())) {
        place(*cloth, i, vertex.position, {}); // gone wrong: back to where it last was
        continue;
      }
      vertex.position = now.position;
      vertex.velocity = now.velocity;
      fastest = std::max(fastest, speed);
    }
    const float rest = cloth->traits.sleep_linear_velocity >= 0 ? cloth->traits.sleep_linear_velocity : kSleepSpeed;
    cloth->still_for = fastest < rest ? cloth->still_for + seconds : 0;
    cloth->asleep = cloth->still_for >= kStillBeforeSleep;
  }
  tear_overstretched(results.stretch);
}

} // namespace bl2::physics
