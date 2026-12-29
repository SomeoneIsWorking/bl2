#include "physics/nx_world.hpp"

#include "physics/force_fields.hpp"
#include "physics/jolt_runtime.hpp"
#include "physics/nx_gpu_scene.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/EstimateCollisionResponse.h>
#include <Jolt/Physics/Collision/Shape/CompoundShape.h>
#include <Jolt/Physics/Collision/Shape/EmptyShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>

#include <lucent/log.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <iterator>
#include <stdexcept>
#include <string>

namespace bl2::physics {
namespace {

constexpr JPH::uint kMaxBodies = 32768;
constexpr JPH::uint kMaxBodyPairs = 65536;
constexpr JPH::uint kMaxContacts = 32768;
// Bodies added between two steps past which the broad phase is rebuilt: a level streaming in.
constexpr std::uint32_t kRebuildAfter = 256;
// Metres a second no body on the ground keeps: what a fall of 10 m reaches.
constexpr float kFallingSpeed = 14.0f;
constexpr float kSmallestMass = 1.0e-4f;
// PhysX's NX_SLEEP_INTERVAL: how long a body is still before it may sleep.
constexpr float kStillBeforeSleep = 0.4f;
// PhysX's default sleep velocities, which a negative limit asks for.
constexpr float kDefaultSleepLinear = 0.15f;
constexpr float kDefaultSleepAngular = 0.14f;
// Steps between two debug reports of the bodies in motion: a second at the game's rate.
constexpr std::uint64_t kStepsPerReport = 60;

constexpr JPH::ObjectLayer kStaticLayer = 0;
constexpr JPH::ObjectLayer kMovingLayer = 1;
constexpr JPH::uint kLayers = 2;

class Layers final : public JPH::BroadPhaseLayerInterface {
public:
  [[nodiscard]] JPH::uint GetNumBroadPhaseLayers() const override {
    return kLayers;
  }
  [[nodiscard]] JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override {
    return JPH::BroadPhaseLayer(static_cast<JPH::BroadPhaseLayer::Type>(layer));
  }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
  [[nodiscard]] const char *GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override {
    return layer == JPH::BroadPhaseLayer(0) ? "static" : "moving";
  }
#endif
};

class LayerPairs final : public JPH::ObjectLayerPairFilter {
public:
  [[nodiscard]] bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
    return a == kMovingLayer || b == kMovingLayer;
  }
};

class LayerSweeps final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
  [[nodiscard]] bool ShouldCollide(JPH::ObjectLayer a, JPH::BroadPhaseLayer b) const override {
    return a == kMovingLayer || b == JPH::BroadPhaseLayer(static_cast<JPH::BroadPhaseLayer::Type>(kMovingLayer));
  }
};

const Layers kLayerTable;
const LayerPairs kLayerPairs;
const LayerSweeps kLayerSweeps;

float combined(nx::Combine a, nx::Combine b, float x, float y) {
  switch (std::max(a, b)) {
  case nx::Combine::kMin:
    return std::min(x, y);
  case nx::Combine::kMultiply:
    return x * y;
  case nx::Combine::kMax:
    return std::max(x, y);
  case nx::Combine::kAverage:
    break;
  }
  return 0.5f * (x + y);
}

std::uint32_t apply(FilterOp op, std::uint32_t a, std::uint32_t b) {
  switch (op) {
  case FilterOp::kOr:
    return a | b;
  case FilterOp::kXor:
    return a ^ b;
  case FilterOp::kNand:
    return ~(a & b);
  case FilterOp::kNor:
    return ~(a | b);
  case FilterOp::kNxor:
    return ~(a ^ b);
  case FilterOp::kAnd:
  case FilterOp::kSwapAnd:
    break;
  }
  return a & b;
}

GroupsMask apply(FilterOp op, const GroupsMask &a, const GroupsMask &b) {
  GroupsMask result{};
  for (std::size_t i = 0; i < result.size(); ++i) {
    // SWAP_AND meets each half of one mask with the other half of the other.
    result.at(i) = apply(op, a.at(i), b.at(op == FilterOp::kSwapAnd ? (i + 2) % 4 : i));
  }
  return result;
}

NxActor &actor_of(const JPH::Body &body) {
  return *reinterpret_cast<NxActor *>(body.GetUserData()); // NOLINT(performance-no-int-to-ptr)
}

JPH::EMotionType motion_of(const NxActor &actor) {
  if (!actor.dynamic) {
    return JPH::EMotionType::Static;
  }
  const bool immovable = actor.geometry->MustBeStatic();
  return actor.kinematic() || immovable ? JPH::EMotionType::Kinematic : JPH::EMotionType::Dynamic;
}

JPH::EAllowedDOFs freedoms(const NxActor &actor) {
  if (actor.frozen()) {
    return JPH::EAllowedDOFs::All; // the body is kinematic
  }
  // Jolt's bits run in the same order, one place lower.
  return static_cast<JPH::EAllowedDOFs>((~actor.body_flags & nx::kBodyFrozen) >> 1u);
}

JPH::MassProperties mass_of(const NxActor &actor) {
  JPH::MassProperties properties;
  properties.mMass = std::max(actor.mass, kSmallestMass);
  const JPH::Vec3 inertia = JPH::Vec3::sMax(actor.inertia, JPH::Vec3::sReplicate(kSmallestMass * kSmallestMass));
  const JPH::Mat44 axes = JPH::Mat44::sRotation(actor.mass_pose.rotation);
  properties.mInertia = axes * JPH::Mat44::sScale(inertia) * axes.Transposed3x3();
  properties.mInertia.SetColumn4(3, JPH::Vec4(0, 0, 0, 1));
  return properties;
}

// The actor's shapes with its own centre of mass.
JPH::RefConst<JPH::Shape> weighted(const NxActor &actor) {
  const JPH::Vec3 offset = actor.mass_pose.position - actor.geometry->GetCenterOfMass();
  if (!actor.dynamic || offset.LengthSq() < 1.0e-10f) {
    return actor.geometry;
  }
  return new JPH::OffsetCenterOfMassShape(actor.geometry, offset);
}

JPH::RefConst<JPH::Shape> joined(const NxActor &actor) {
  JPH::StaticCompoundShapeSettings parts;
  std::uint32_t index = 0;
  for (const NxShape *shape : actor.shapes) {
    if (shape->geometry != nullptr) {
      parts.AddShape(shape->local.position, shape->local.rotation, shape->geometry, index);
    }
    ++index;
  }
  if (parts.mSubShapes.empty()) {
    return new JPH::EmptyShape();
  }
  const JPH::ShapeSettings::ShapeResult made = parts.Create();
  if (made.HasError()) {
    lucent::warn("physics", "an actor's shapes do not join: {}", std::string(made.GetError()));
    return new JPH::EmptyShape();
  }
  return made.Get();
}

} // namespace

bool MaskFilter::passes(const GroupsMask &a, const GroupsMask &b) const {
  const GroupsMask merged = apply(ops[2], apply(ops[0], a, constant0), apply(ops[1], b, constant1));
  return std::ranges::any_of(merged, [](std::uint32_t bits) {
           return bits != 0;
         }) == result;
}

// Jolt's per-body-pair test, by the actors' places in this table.
class NxWorld::ActorFilter final : public JPH::GroupFilter {
public:
  explicit ActorFilter(const NxWorld &world) : world_(world) {}

  std::uint32_t place(NxActor &actor) {
    if (free_.empty()) {
      actors_.push_back(&actor);
      return static_cast<std::uint32_t>(actors_.size() - 1);
    }
    const std::uint32_t id = free_.back();
    free_.pop_back();
    actors_.at(id) = &actor;
    return id;
  }
  void vacate(std::uint32_t id) {
    actors_.at(id) = nullptr;
    free_.push_back(id);
  }
  [[nodiscard]] bool CanCollide(const JPH::CollisionGroup &a, const JPH::CollisionGroup &b) const override {
    return world_.actors_meet(*actors_[a.GetGroupID()], *actors_[b.GetGroupID()]);
  }

private:
  const NxWorld &world_;
  std::vector<NxActor *> actors_;
  std::vector<std::uint32_t> free_;
};

void NxTally::add(const NxTally &other) {
  steps += other.steps;
  seconds += other.seconds;
  most_awake = std::max(most_awake, other.most_awake);
  simulated += other.simulated;
  rested += other.rested;
  lost += other.lost;
  longest = std::max(longest, other.longest);
  pushed += other.pushed;
}

bool NxActor::still() const {
  const JPH::Vec3 linear = body->GetLinearVelocity();
  const JPH::Vec3 angular = body->GetAngularVelocity();
  if ((body_flags & nx::kBodyEnergySleep) != 0 && sleep_energy >= 0) {
    const JPH::Vec3 turning = (body->GetRotation() * mass_pose.rotation).Conjugated() * angular;
    return 0.5f * (linear.LengthSq() + (inertia * turning).Dot(turning) / mass) < sleep_energy;
  }
  const float most_linear = sleep_linear >= 0 ? sleep_linear : kDefaultSleepLinear;
  const float most_angular = sleep_angular >= 0 ? sleep_angular : kDefaultSleepAngular;
  return linear.LengthSq() < most_linear * most_linear && angular.LengthSq() < most_angular * most_angular;
}

NxWorld::NxWorld() {
  JoltRuntime::instance();
  system_.Init(kMaxBodies, 0, kMaxBodyPairs, kMaxContacts, kLayerTable, kLayerSweeps, kLayerPairs);
  system_.SetContactListener(this);
  system_.AddStepListener(&wheels_);
  // Jolt puts an island to sleep once every body in it is allowed to; simulate() allows it by PhysX's rule, so
  // Jolt's own stillness test passes for any motion.
  JPH::PhysicsSettings settings = system_.GetPhysicsSettings();
  settings.mTimeBeforeSleep = 1.0e-3f;
  settings.mPointVelocitySleepThreshold = 1.0e9f;
  system_.SetPhysicsSettings(settings);
  filter_ = new ActorFilter(*this);
}

NxWorld::~NxWorld() {
  while (!joints.empty()) {
    remove(*joints.back());
  }
  while (!actors.empty()) {
    remove(*actors.back());
  }
}

void NxWorld::add(NxActor &actor, const Pose &pose) {
  actor.world = this;
  actor.geometry = joined(actor);
  JPH::BodyCreationSettings settings;
  settings.SetShape(weighted(actor));
  settings.mPosition = JPH::RVec3(pose.position);
  settings.mRotation = pose.rotation;
  settings.mUserData = reinterpret_cast<std::uint64_t>(&actor);
  settings.mMotionType = motion_of(actor);
  settings.mAllowDynamicOrKinematic = actor.dynamic;
  settings.mObjectLayer = actor.dynamic ? kMovingLayer : kStaticLayer;
  settings.mCollisionGroup = JPH::CollisionGroup(filter_, filter_->place(actor), 0);
  settings.mMaxAngularVelocity = actor.max_angular_velocity;
  settings.mAllowSleeping = false;
  if (actor.dynamic) {
    settings.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
    settings.mMassPropertiesOverride = mass_of(actor);
    settings.mAllowedDOFs = freedoms(actor);
    settings.mGravityFactor = (actor.body_flags & nx::kBodyNoGravity) != 0 ? 0.0f : 1.0f;
    const bool swept = std::ranges::any_of(actor.shapes, [](const NxShape *s) {
      return s->ccd_skeleton != 0;
    });
    settings.mMotionQuality = swept ? JPH::EMotionQuality::LinearCast : JPH::EMotionQuality::Discrete;
  }
  actor.body = bodies().CreateBody(settings);
  if (actor.body == nullptr) {
    throw std::runtime_error("the physics scene is full");
  }
  bodies().AddBody(actor.body->GetID(), JPH::EActivation::DontActivate);
  actor.in_scene = true;
  tally_.simulated += settings.mMotionType == JPH::EMotionType::Dynamic ? 1 : 0;
  actors.push_back(&actor);
  level_changed(actor);
  ++added_since_step_;
}

void NxWorld::remove(NxActor &actor) {
  for (std::size_t i = joints.size(); i-- > 0;) {
    NxJoint &joint = *joints[i];
    if (joint.actors[0] == &actor || joint.actors[1] == &actor) {
      if (joint.constraint != nullptr) {
        remove(joint);
        joints.push_back(&joint); // the game releases it itself
      }
      joint.broken = true;
      std::ranges::replace(joint.actors, &actor, nullptr);
    }
  }
  if (actor.in_scene) {
    if (gpu != nullptr) {
      gpu->actor_leaves(actor);
    }
    if (actor.body->IsDynamic() && actor.body->GetLinearVelocity().Length() > kFallingSpeed) {
      ++tally_.lost;
    }
    level_changed(actor);
    filter_->vacate(actor.body->GetCollisionGroup().GetGroupID());
    bodies().RemoveBody(actor.body->GetID());
    bodies().DestroyBody(actor.body->GetID());
    actor.body = nullptr;
    actor.in_scene = false;
    std::erase(actors, &actor);
  }
  const auto of_actor = [&](const auto &entry) {
    return entry.first.first == actor.address || entry.first.second == actor.address;
  };
  std::erase_if(pair_flags_, of_actor);
  std::erase_if(jointed_, of_actor);
  std::erase_if(contacts_, [&](const NxContact &contact) {
    return contact.shapes[0]->actor == &actor || contact.shapes[1]->actor == &actor;
  });
}

void NxWorld::refresh_shapes(NxActor &actor) {
  level_changed(actor);
  actor.geometry = joined(actor);
  bodies().SetShape(actor.body->GetID(), weighted(actor), false, JPH::EActivation::DontActivate);
  level_changed(actor);
}

bool NxWorld::mass_from_shapes(NxActor &actor, MassWanted wanted) {
  const JPH::RefConst<JPH::Shape> shapes = actor.geometry != nullptr ? actor.geometry : joined(actor);
  if (shapes->MustBeStatic()) {
    return false;
  }
  JPH::MassProperties properties = shapes->GetMassProperties();
  if (!(properties.mMass > 0)) {
    return false;
  }
  if (wanted.total > 0) {
    properties.ScaleToMass(wanted.total);
  } else {
    properties.mInertia *= wanted.density;
    properties.mMass *= wanted.density;
  }
  JPH::Mat44 axes;
  JPH::Vec3 inertia;
  if (!properties.DecomposePrincipalMomentsOfInertia(axes, inertia)) {
    return false;
  }
  actor.mass = std::max(properties.mMass, kSmallestMass);
  actor.inertia = inertia;
  actor.mass_pose = {axes.GetQuaternion().Normalized(), shapes->GetCenterOfMass()};
  return true;
}

void NxWorld::refresh_mass(NxActor &actor) {
  if (!actor.dynamic) {
    return;
  }
  bodies().SetShape(actor.body->GetID(), weighted(actor), false, JPH::EActivation::DontActivate);
  actor.body->GetMotionPropertiesUnchecked()->SetMassProperties(freedoms(actor), mass_of(actor));
}

void NxWorld::refresh_flags(NxActor &actor) {
  if (!actor.dynamic) {
    return;
  }
  const JPH::BodyID id = actor.body->GetID();
  const JPH::EMotionType motion = motion_of(actor);
  if (motion != actor.body->GetMotionType()) {
    if (motion == JPH::EMotionType::Kinematic && actor.body->IsActive()) {
      bodies().SetLinearAndAngularVelocity(id, JPH::Vec3::sZero(), JPH::Vec3::sZero());
    }
    bodies().SetMotionType(id, motion, JPH::EActivation::DontActivate);
    tally_.simulated += motion == JPH::EMotionType::Dynamic ? 1 : 0;
  }
  actor.has_target = actor.has_target && motion == JPH::EMotionType::Kinematic;
  actor.body->GetMotionPropertiesUnchecked()->SetMassProperties(freedoms(actor), mass_of(actor));
  bodies().SetGravityFactor(id, (actor.body_flags & nx::kBodyNoGravity) != 0 ? 0.0f : 1.0f);
}

void NxWorld::teleport(NxActor &actor, const Pose &pose) {
  level_changed(actor);
  actor.has_target = false;
  bodies().SetPositionAndRotation(actor.body->GetID(),
                                  JPH::RVec3(pose.position),
                                  pose.rotation,
                                  actor.dynamic && !actor.kinematic() ? JPH::EActivation::Activate
                                                                      : JPH::EActivation::DontActivate);
  level_changed(actor);
}

void NxWorld::level_changed(const NxActor &actor) {
  if (gpu != nullptr && !actor.dynamic) {
    gpu->level_changed(actor.body->GetWorldSpaceBounds());
  }
}

NxActor &NxWorld::actor_at(const JPH::BodyID &body) {
  return actor_of(*system_.GetBodyLockInterfaceNoLock().TryGetBody(body));
}

void NxWorld::wake(NxActor &actor) {
  if (actor.dynamic && !actor.kinematic()) {
    actor.still_for = 0;
    actor.body->SetAllowSleeping(false);
    bodies().ActivateBody(actor.body->GetID());
  }
}

void NxWorld::sleep(NxActor &actor) {
  if (actor.dynamic && !actor.kinematic()) {
    bodies().DeactivateBody(actor.body->GetID());
  }
}

void NxWorld::set_group_collision(std::uint16_t a, std::uint16_t b, bool collides) {
  if (collides) {
    groups_apart_.erase(ordered(a, b));
  } else {
    groups_apart_.insert(ordered(a, b));
  }
}

bool NxWorld::group_collision(std::uint16_t a, std::uint16_t b) const {
  return groups_apart_.empty() || !groups_apart_.contains(ordered(a, b));
}

void NxWorld::set_actor_group_flags(std::uint16_t a, std::uint16_t b, std::uint32_t flags) {
  actor_group_flags_[ordered(a, b)] = flags;
}

std::uint32_t NxWorld::actor_group_flags(std::uint16_t a, std::uint16_t b) const {
  const auto found = actor_group_flags_.find(ordered(a, b));
  return found == actor_group_flags_.end() ? 0 : found->second;
}

void NxWorld::set_pair_flags(const NxActor &a, const NxActor &b, std::uint32_t flags) {
  if (flags == 0) {
    pair_flags_.erase(ordered(a.address, b.address));
  } else {
    pair_flags_[ordered(a.address, b.address)] = flags;
  }
}

std::uint32_t NxWorld::pair_flags(const NxActor &a, const NxActor &b) const {
  const auto found = pair_flags_.find(ordered(a.address, b.address));
  return found == pair_flags_.end() ? 0 : found->second;
}

bool NxWorld::actors_meet(const NxActor &a, const NxActor &b) const {
  if (((a.flags | b.flags) & nx::kActorNoCollision) != 0) {
    return false;
  }
  if (a.dynamic && b.dynamic && a.compartment != b.compartment) {
    return false;
  }
  if (a.joints != 0 && b.joints != 0 && jointed_.contains(ordered(a.address, b.address))) {
    return false;
  }
  return pair_flags_.empty() || (pair_flags(a, b) & nx::kPairIgnore) == 0;
}

NxShape &NxWorld::shape_at(const NxActor &actor, const JPH::SubShapeID &sub_shape) {
  const JPH::Shape *shape = actor.geometry;
  if (shape->GetType() == JPH::EShapeType::Compound) {
    JPH::SubShapeID rest;
    const auto *compound = static_cast<const JPH::CompoundShape *>(shape);
    return *actor.shapes.at(compound->GetCompoundUserData(compound->GetSubShapeIndexFromID(sub_shape, rest)));
  }
  const auto solid = std::ranges::find_if(actor.shapes, [](const NxShape *s) {
    return s->geometry != nullptr;
  });
  return **solid;
}

// A height field's triangles name their own materials; every other shape has one.
const NxMaterial &NxWorld::material_at(const NxShape &shape, const JPH::SubShapeID &sub_shape) const {
  std::size_t index = shape.material;
  if (shape.type == nx::ShapeType::kHeightField) {
    JPH::SubShapeID triangle;
    const JPH::Shape *leaf = shape.actor->geometry->GetLeafShape(sub_shape, triangle);
    if (leaf != nullptr && leaf->GetSubType() == JPH::EShapeSubType::Mesh) {
      index = shape.material_bits | static_cast<const JPH::MeshShape *>(leaf)->GetTriangleUserData(triangle);
    }
  }
  const NxMaterial *own = index < materials.size() ? materials[index] : nullptr;
  return own != nullptr ? *own : *materials.front();
}

bool NxWorld::shapes_meet(const NxShape &a, const NxShape &b) const {
  return ((a.flags | b.flags) & nx::kShapeNoCollision) == 0 && group_collision(a.group, b.group) &&
         mask_filter.passes(a.mask, b.mask);
}

JPH::ValidateResult NxWorld::OnContactValidate(const JPH::Body &a,
                                               const JPH::Body &b,
                                               JPH::RVec3Arg /*base*/,
                                               const JPH::CollideShapeResult &result) {
  const NxShape &first = shape_at(actor_of(a), result.mSubShapeID1);
  const NxShape &second = shape_at(actor_of(b), result.mSubShapeID2);
  return shapes_meet(first, second) ? JPH::ValidateResult::AcceptContact : JPH::ValidateResult::RejectContact;
}

void NxWorld::OnContactAdded(const JPH::Body &a,
                             const JPH::Body &b,
                             const JPH::ContactManifold &manifold,
                             JPH::ContactSettings &settings) {
  touch(a, b, manifold, settings);
}

void NxWorld::OnContactPersisted(const JPH::Body &a,
                                 const JPH::Body &b,
                                 const JPH::ContactManifold &manifold,
                                 JPH::ContactSettings &settings) {
  touch(a, b, manifold, settings);
}

void NxWorld::touch(const JPH::Body &a,
                    const JPH::Body &b,
                    const JPH::ContactManifold &manifold,
                    JPH::ContactSettings &settings) {
  NxActor &first = actor_of(a);
  NxActor &second = actor_of(b);
  NxShape &shape1 = shape_at(first, manifold.mSubShapeID1);
  NxShape &shape2 = shape_at(second, manifold.mSubShapeID2);
  const NxMaterial &m1 = material_at(shape1, manifold.mSubShapeID1);
  const NxMaterial &m2 = material_at(shape2, manifold.mSubShapeID2);
  settings.mCombinedFriction =
      combined(m1.friction_combine, m2.friction_combine, m1.dynamic_friction, m2.dynamic_friction);
  settings.mCombinedRestitution =
      combined(m1.restitution_combine, m2.restitution_combine, m1.restitution, m2.restitution);
  const bool responds = ((first.flags | second.flags) & nx::kActorNoResponse) == 0 &&
                        ((shape1.flags | shape2.flags) & nx::kShapeNoResponse) == 0;
  settings.mIsSensor = settings.mIsSensor || !responds;

  const std::uint32_t wanted = actor_group_flags(first.group, second.group) | pair_flags(first, second);
  const bool every_touch = (wanted & (nx::kPairStartTouch | nx::kPairTouch)) != 0;
  const bool hard_touch = (wanted & (nx::kPairStartThreshold | nx::kPairTouchThreshold)) != 0;
  if (!every_touch && !hard_touch) {
    return;
  }
  NxContact contact;
  contact.shapes = {&shape1, &shape2};
  contact.normal = -manifold.mWorldSpaceNormal;
  contact.separation = -manifold.mPenetrationDepth;
  if (responds) {
    JPH::CollisionEstimationResult response;
    JPH::EstimateCollisionResponse(a, b, manifold, response, settings);
    float impulse = 0;
    for (const float part : response.mContactImpulse) {
      impulse += part;
    }
    contact.normal_force = contact.normal * (impulse / step_);
    contact.friction_force = response.mFrictionImpulse / step_;
  }
  if (!every_touch) {
    float threshold = FLT_MAX;
    for (const NxActor *actor : {&first, &second}) {
      threshold = std::min(threshold, actor->dynamic ? actor->contact_threshold : FLT_MAX);
    }
    if (contact.normal_force.Length() < threshold) {
      return;
    }
  }
  contact.points.reserve(manifold.mRelativeContactPointsOn1.size());
  for (JPH::uint i = 0; i < manifold.mRelativeContactPointsOn1.size(); ++i) {
    contact.points.emplace_back(manifold.GetWorldSpaceContactPointOn1(i));
  }
  const std::scoped_lock lock(contacts_mutex_);
  // A step split into several keeps each pair's hardest touch.
  const auto known = std::ranges::find_if(contacts_, [&](const NxContact &other) {
    return other.shapes == contact.shapes && other.normal.Dot(contact.normal) > 0.99f;
  });
  if (known == contacts_.end()) {
    contacts_.push_back(std::move(contact));
  } else if (known->normal_force.LengthSq() < contact.normal_force.LengthSq()) {
    *known = std::move(contact);
  }
}

void NxWorld::simulate(float seconds) {
  contacts_.clear();
  left_over_ += seconds;
  constexpr float kRounding = 1.0e-3f;
  auto count = static_cast<std::uint32_t>(std::max(0.0f, std::floor((left_over_ / timing.max_step) + kRounding)));
  if (count > timing.max_iterations) {
    count = timing.max_iterations;
    left_over_ = 0;
  } else {
    left_over_ = std::max(0.0f, left_over_ - (static_cast<float>(count) * timing.max_step));
  }
  if (count == 0) {
    return;
  }
  if (added_since_step_ > kRebuildAfter) {
    system_.OptimizeBroadPhase();
  }
  const auto changed = added_since_step_;
  added_since_step_ = 0;
  const float span = static_cast<float>(count) * timing.max_step;
  step_ = timing.max_step;
  for (NxActor *actor : actors) {
    if (actor->has_target) {
      bodies().MoveKinematic(actor->body->GetID(), JPH::RVec3(actor->target.position), actor->target.rotation, span);
      actor->moving = true;
      actor->has_target = false;
    } else if (actor->moving) {
      bodies().SetLinearAndAngularVelocity(actor->body->GetID(), JPH::Vec3::sZero(), JPH::Vec3::sZero());
      actor->moving = false;
    }
  }
  JoltRuntime &runtime = JoltRuntime::instance();
  const auto begin = std::chrono::steady_clock::now();
  tally_.pushed += push_bodies(*this);
  const JPH::EPhysicsUpdateError error =
      system_.Update(span, static_cast<int>(count), &runtime.memory(), &runtime.jobs());
  const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
  tally_.seconds += took;
  tally_.longest = std::max(tally_.longest, took);
  constexpr double kSlow = 0.02;
  if (took > kSlow) {
    lucent::debug("physics",
                  "a slow frame: {} steps in {:.1f} ms, {} bodies awake, {} actors new since the last",
                  count,
                  1000.0 * took,
                  system_.GetNumActiveBodies(JPH::EBodyType::RigidBody),
                  changed);
  }
  tally_.steps += count;
  tally_.most_awake = std::max(tally_.most_awake, system_.GetNumActiveBodies(JPH::EBodyType::RigidBody));
  for (NxActor *actor : actors) {
    if (actor->dynamic && actor->body->IsDynamic()) {
      const bool awake = actor->body->IsActive();
      tally_.rested += actor->was_awake && !awake ? 1 : 0;
      actor->was_awake = awake;
      actor->still_for = awake && actor->still() ? actor->still_for + span : 0;
      actor->body->SetAllowSleeping(actor->still_for >= kStillBeforeSleep);
    }
  }
  if (error != JPH::EPhysicsUpdateError::None) {
    lucent::warn("physics", "a step ran out of room for contacts: {:#x}", static_cast<std::uint32_t>(error));
  }
  find_broken_joints(step_);
  if (const std::uint64_t second = tally_.steps / kStepsPerReport; second != reported_) {
    reported_ = second;
    report_motion();
  }
}

// The awake bodies, fastest first, with each one's first material, on the physics debug channel.
void NxWorld::report_motion() const {
  if (!lucent::detail::channel_enabled("physics")) {
    return;
  }
  std::vector<const NxActor *> awake;
  std::ranges::copy_if(actors, std::back_inserter(awake), &NxActor::was_awake);
  std::ranges::sort(awake, std::ranges::greater{}, [](const NxActor *actor) {
    return actor->body->GetLinearVelocity().LengthSq();
  });
  for (const NxActor *actor : awake) {
    const JPH::RVec3 at = actor->body->GetPosition();
    const std::size_t index = actor->shapes.empty() ? 0 : actor->shapes.front()->material;
    const NxMaterial *own = index < materials.size() ? materials[index] : nullptr;
    const NxMaterial &material = own != nullptr ? *own : *materials.front();
    lucent::debug("physics",
                  "awake {:#x} at {:.2f} {:.2f} {:.2f}: {:.3f} m/s, {:.3f} rad/s; material {} friction {} combine {}",
                  actor->address,
                  at.GetX(),
                  at.GetY(),
                  at.GetZ(),
                  actor->body->GetLinearVelocity().Length(),
                  actor->body->GetAngularVelocity().Length(),
                  index,
                  material.dynamic_friction,
                  static_cast<int>(material.friction_combine));
  }
}

std::vector<NxContact> NxWorld::take_contacts() {
  std::vector<NxContact> taken = std::exchange(contacts_, {});
  const auto pair_of = [](const NxContact &contact) {
    return std::pair{contact.shapes[0]->actor->address, contact.shapes[1]->actor->address};
  };
  std::ranges::stable_sort(taken, {}, pair_of);
  return taken;
}

} // namespace bl2::physics
