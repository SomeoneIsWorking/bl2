#pragma once

#include "physics/nx_objects.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/GroupFilter.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

namespace bl2::physics {

class NxGpuScene;
class PhysicsReader;
class PhysicsWriter;
struct NxForceField;

// NxFilterOp.
enum class FilterOp : std::uint8_t { kAnd, kOr, kXor, kNand, kNor, kNxor, kSwapAnd };

// NxScene's test of two shapes' group masks: ((a op0 k0) op2 (b op1 k1)) != 0 equals `result`.
struct MaskFilter {
  std::array<FilterOp, 3> ops{FilterOp::kAnd, FilterOp::kAnd, FilterOp::kAnd};
  GroupsMask constant0{};
  GroupsMask constant1{};
  bool result = false;

  [[nodiscard]] bool passes(const GroupsMask &a, const GroupsMask &b) const;
};

// One touching pair of shapes in a step, for the game's contact report.
struct NxContact {
  std::array<NxShape *, 2> shapes{};
  JPH::Vec3 normal = JPH::Vec3::sZero(); // from the second shape's actor to the first's
  float separation = 0;
  std::vector<JPH::Vec3> points;
  JPH::Vec3 normal_force = JPH::Vec3::sZero(); // on the first actor
  JPH::Vec3 friction_force = JPH::Vec3::sZero();
};

// What a scene has done, for the run's report.
struct NxTally {
  std::uint64_t steps = 0;
  double seconds = 0;
  double longest = 0;           // seconds of one simulate(), which may be several steps
  std::uint32_t most_awake = 0; // bodies in one step
  std::uint32_t simulated = 0;  // dynamic bodies made, or let go by the game
  std::uint32_t rested = 0;     // times a body fell asleep by itself
  std::uint32_t pushed = 0;     // times a force field pushed a body for a step
  std::uint32_t lost = 0;       // bodies the game removed still falling fast: through the ground, if there was any

  void add(const NxTally &other);
};

struct NxTiming {
  float max_step = 1.0f / 60.0f;
  std::uint32_t max_iterations = 8;
};

// One NxScene's simulation: the Jolt world, which of its bodies meet, and what a step reports. It knows
// the objects of the Nx API and nothing of guest memory.
class NxWorld final : public NxObject, private JPH::ContactListener {
public:
  NxWorld();
  ~NxWorld() override;

  // --- actors
  // Makes `actor`'s body from its shapes, mass and flags, and adds it.
  void add(NxActor &actor, const Pose &pose);
  void remove(NxActor &actor);
  // The shapes changed: the body takes them, keeping its mass.
  void refresh_shapes(NxActor &actor);
  // Mass and inertia from the shapes at the density, or scaled to the total when that is not 0. False when
  // the shapes have no volume.
  struct MassWanted {
    float density;
    float total;
  };
  static bool mass_from_shapes(NxActor &actor, MassWanted wanted);
  // The body takes the actor's mass, inertia and mass frame.
  void refresh_mass(NxActor &actor);
  // The body takes the actor's flags: kinematic or not, frozen axes, gravity, collision.
  void refresh_flags(NxActor &actor);
  void teleport(NxActor &actor, const Pose &pose);
  void wake(NxActor &actor);
  void sleep(NxActor &actor);

  // --- joints
  // Builds the joint's constraint from its fields, in place of the one it had.
  void refresh(NxJoint &joint);
  void remove(NxJoint &joint);
  // Which of the step's joints passed their limits: broken, with the impulse that did it.
  [[nodiscard]] std::vector<std::pair<NxJoint *, float>> take_broken();

  // --- filtering
  MaskFilter mask_filter;
  void set_group_collision(std::uint16_t a, std::uint16_t b, bool collides);
  [[nodiscard]] bool group_collision(std::uint16_t a, std::uint16_t b) const;
  // Whether two shapes collide, by their own flags, groups and masks.
  [[nodiscard]] bool shapes_meet(const NxShape &a, const NxShape &b) const;
  void set_actor_group_flags(std::uint16_t a, std::uint16_t b, std::uint32_t flags);
  [[nodiscard]] std::uint32_t actor_group_flags(std::uint16_t a, std::uint16_t b) const;
  void set_pair_flags(const NxActor &a, const NxActor &b, std::uint32_t flags);
  [[nodiscard]] std::uint32_t pair_flags(const NxActor &a, const NxActor &b) const;
  [[nodiscard]] bool actors_meet(const NxActor &a, const NxActor &b) const;

  // --- stepping
  NxTiming timing;
  void simulate(float seconds);
  // The contacts of the last step that the game asked to hear of, grouped by pair of actors.
  [[nodiscard]] std::vector<NxContact> take_contacts();
  [[nodiscard]] const NxTally &tally() const {
    return tally_;
  }

  [[nodiscard]] JPH::PhysicsSystem &system() {
    return system_;
  }
  [[nodiscard]] JPH::BodyInterface &bodies() {
    return system_.GetBodyInterfaceNoLock();
  }
  [[nodiscard]] NxActor &actor_at(const JPH::BodyID &body);
  // The shape of `actor` a sub-shape of its body belongs to.
  [[nodiscard]] static NxShape &shape_at(const NxActor &actor, const JPH::SubShapeID &sub_shape);
  [[nodiscard]] const NxMaterial &material_at(const NxShape &shape, const JPH::SubShapeID &sub_shape) const;

  std::vector<NxActor *> actors;
  std::vector<NxJoint *> joints;
  std::vector<NxMaterial *> materials; // by index; null once released
  std::vector<NxCompartment *> compartments;
  std::vector<NxForceField *> force_fields;
  std::uint32_t user_notify = 0;
  std::uint32_t contact_report = 0;
  std::unique_ptr<NxGpuScene> gpu; // made for the scene's first fluid or cloth
  bool results_pending = false;    // simulate() ran and fetchResults has not

  // Once every object is there, with its own parts.
  void save(PhysicsWriter &archive);
  void load(PhysicsReader &archive);

private:
  class ActorFilter;

  using IdPair = std::pair<std::uint32_t, std::uint32_t>;
  static IdPair ordered(std::uint32_t a, std::uint32_t b) {
    return a < b ? IdPair{a, b} : IdPair{b, a};
  }

  JPH::ValidateResult OnContactValidate(const JPH::Body &a,
                                        const JPH::Body &b,
                                        JPH::RVec3Arg base,
                                        const JPH::CollideShapeResult &result) override;
  void OnContactAdded(const JPH::Body &a,
                      const JPH::Body &b,
                      const JPH::ContactManifold &manifold,
                      JPH::ContactSettings &settings) override;
  void OnContactPersisted(const JPH::Body &a,
                          const JPH::Body &b,
                          const JPH::ContactManifold &manifold,
                          JPH::ContactSettings &settings) override;
  void
  touch(const JPH::Body &a, const JPH::Body &b, const JPH::ContactManifold &manifold, JPH::ContactSettings &settings);
  // The GPU looks at the level again where a fixed actor came, went or moved.
  void level_changed(const NxActor &actor);
  // The body takes the mass and frozen axes alone.
  static void give_mass(NxActor &actor);
  // What is written as it lies in memory.
  template <class Archive> void own_parts(Archive &archive);
  void find_broken_joints(float step);
  void report_motion() const;

  JPH::PhysicsSystem system_;
  JPH::Ref<ActorFilter> filter_;
  NxWheels wheels_{*this};
  float left_over_ = 0; // time not yet stepped
  float step_ = 0;      // the length of the step under way
  NxTally tally_;
  std::uint64_t reported_ = 0; // the last debug report of moving bodies
  std::uint32_t added_since_step_ = 0;
  std::set<IdPair> groups_apart_;
  std::map<IdPair, std::uint32_t> actor_group_flags_;
  std::map<IdPair, std::uint32_t> pair_flags_; // by actor address
  std::map<IdPair, std::uint32_t> jointed_;    // joints that keep a pair from colliding
  std::vector<std::pair<NxJoint *, float>> broken_;
  std::mutex contacts_mutex_;
  std::vector<NxContact> contacts_;
};

} // namespace bl2::physics
