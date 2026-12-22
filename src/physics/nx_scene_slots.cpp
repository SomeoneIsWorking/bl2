#include "physics/nx_cloth_slots.hpp"
#include "physics/nx_contacts.hpp"
#include "physics/nx_fluids.hpp"
#include "physics/nx_force_fields.hpp"
#include "physics/nx_gpu_scene.hpp"
#include "physics/nx_interfaces.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <memory>

namespace bl2::physics {
namespace {

using Interfaces = NxModule::Interfaces;

void set_gravity(NxCall &call) {
  call.self<NxWorld>().system().SetGravity(call.guest.vec3(call.arg(0)));
}
std::uint32_t get_gravity(NxCall &call) {
  return call.give(call.self<NxWorld>().system().GetGravity());
}

// NxBodyDesc's fields into `actor`; its mass is settled once the shapes are known.
void read_body(const GuestValues &guest, NxActor &actor, std::uint32_t desc) {
  namespace at = nx::body_desc;
  actor.dynamic = true;
  actor.mass = guest.real(desc + at::kMass);
  actor.inertia = guest.vec3(desc + at::kInertia);
  actor.mass_pose = guest.pose(desc + at::kMassPose);
  actor.body_flags = guest.word(desc + at::kFlags);
  actor.ccd_threshold = guest.real(desc + at::kCcdThreshold);
  actor.contact_threshold = guest.real(desc + at::kContactThreshold);
  actor.sleep_angular = guest.real(desc + at::kSleepAngular);
  actor.sleep_linear = guest.real(desc + at::kSleepLinear);
  actor.sleep_energy = guest.real(desc + at::kSleepEnergy);
  actor.sleep_damping = guest.real(desc + at::kSleepDamping);
  actor.solver_iterations = guest.word(desc + at::kSolverIterations);
  if (const float most = guest.real(desc + at::kMaxAngularVelocity); most > 0) {
    actor.max_angular_velocity = most;
  }
}

// Gives a new dynamic actor its mass: from its shapes at the actor's density, or from the body's own mass
// with the inertia the game gave or, without one, the shapes'.
void settle_mass(NxActor &actor) {
  const bool own_inertia = actor.inertia.LengthSq() > 0;
  if (actor.density <= 0 && own_inertia) {
    return;
  }
  const float mass = actor.mass;
  if (!NxWorld::mass_from_shapes(actor, {.density = actor.density, .total = actor.density > 0 ? 0 : mass})) {
    actor.mass = mass > 0 ? mass : 1;
    actor.inertia = JPH::Vec3::sReplicate(actor.mass);
    actor.mass_pose = {};
  }
}

std::uint32_t create_actor(NxCall &call) {
  namespace at = nx::actor_desc;
  auto &world = call.self<NxWorld>();
  const GuestValues &guest = call.guest;
  const std::uint32_t desc = call.arg(0);
  NxActor &actor = call.module.adopt(
      call.process, std::make_unique<NxActor>(), call.module.interfaces().actor, guest.word(desc + at::kUserData));
  actor.flags = guest.word(desc + at::kFlags);
  actor.density = guest.real(desc + at::kDensity);
  actor.group = guest.half(desc + at::kGroup);
  actor.dominance_group = guest.half(desc + at::kDominanceGroup);
  actor.contact_report_flags = guest.word(desc + at::kContactReportFlags);
  actor.force_field_material = guest.half(desc + at::kForceFieldMaterial);
  actor.name = guest.word(desc + at::kName);
  actor.compartment = call.module.object_or_null<NxCompartment>(guest.word(desc + at::kCompartment));
  const std::uint32_t body = guest.word(desc + at::kBody);
  if (body != 0) {
    read_body(guest, actor, body);
  }
  for (std::uint32_t shape = guest.word(desc + at::kShapesBegin); shape != guest.word(desc + at::kShapesEnd);
       shape += 4) {
    call.module.make_shape(call, actor, guest.word(shape));
  }
  if (actor.dynamic) {
    settle_mass(actor);
  }
  world.add(actor, guest.pose(desc + at::kPose));
  if (actor.dynamic) {
    lucent::debug(
        "physics",
        "body {:#x}: {} kg, flags {:#x}, sleeps under {} m/s, {} rad/s, energy {}, damping {} and {}, {} iterations",
        actor.address,
        actor.mass,
        actor.body_flags,
        actor.sleep_linear,
        actor.sleep_angular,
        actor.sleep_energy,
        guest.real(body + nx::body_desc::kLinearDamping),
        guest.real(body + nx::body_desc::kAngularDamping),
        actor.solver_iterations);
  }
  if (body != 0) {
    JPH::MotionProperties &motion = *actor.body->GetMotionPropertiesUnchecked();
    motion.SetLinearDamping(guest.real(body + nx::body_desc::kLinearDamping));
    motion.SetAngularDamping(guest.real(body + nx::body_desc::kAngularDamping));
    if (!actor.kinematic()) {
      world.bodies().SetLinearAndAngularVelocity(actor.body->GetID(),
                                                 guest.vec3(body + nx::body_desc::kLinearVelocity),
                                                 guest.vec3(body + nx::body_desc::kAngularVelocity));
      if (guest.real(body + nx::body_desc::kWakeUpCounter) > 0) {
        world.wake(actor);
      }
    }
  }
  return actor.address;
}

void release_actor(NxCall &call) {
  call.module.release_actor(call.process, call.object_arg<NxActor>(0));
}

std::uint32_t create_joint(NxCall &call) {
  auto &world = call.self<NxWorld>();
  Interfaces &interfaces = call.module.interfaces();
  const std::uint32_t desc = call.arg(0);
  const auto type = static_cast<nx::JointType>(call.guest.word(desc + nx::joint_desc::kType));
  NxJoint &joint = call.module.adopt(call.process,
                                     std::make_unique<NxJoint>(),
                                     type == nx::JointType::kD6 ? interfaces.d6 : interfaces.joint,
                                     call.guest.word(desc + nx::joint_desc::kUserData));
  joint.type = type;
  read_joint(call, joint, desc);
  world.refresh(joint);
  for (NxActor *actor : joint.actors) {
    if (actor != nullptr) {
      world.wake(*actor);
    }
  }
  return joint.address;
}

void release_joint(NxCall &call) {
  auto &joint = call.object_arg<NxJoint>(0);
  call.self<NxWorld>().remove(joint);
  call.module.release(call.process, joint);
}

std::uint32_t create_material(NxCall &call) {
  namespace at = nx::material_desc;
  auto &world = call.self<NxWorld>();
  const GuestValues &guest = call.guest;
  const std::uint32_t desc = call.arg(0);
  NxMaterial &material =
      call.module.adopt(call.process, std::make_unique<NxMaterial>(), call.module.interfaces().material, 0);
  material.world = &world;
  material.index = static_cast<std::uint16_t>(world.materials.size());
  material.dynamic_friction = guest.real(desc + at::kDynamicFriction);
  material.static_friction = guest.real(desc + at::kStaticFriction);
  material.restitution = guest.real(desc + at::kRestitution);
  material.flags = guest.word(desc + at::kFlags);
  material.friction_combine = static_cast<nx::Combine>(guest.word(desc + at::kFrictionCombine));
  material.restitution_combine = static_cast<nx::Combine>(guest.word(desc + at::kRestitutionCombine));
  world.materials.push_back(&material);
  return material.address;
}

void release_material(NxCall &call) {
  auto &material = call.object_arg<NxMaterial>(0);
  call.self<NxWorld>().materials.at(material.index) = nullptr;
  call.module.release(call.process, material);
}

std::uint32_t material_at(NxCall &call) {
  const auto &materials = call.self<NxWorld>().materials;
  const std::uint32_t index = call.arg(0) & 0xffffu;
  return index < materials.size() && materials[index] != nullptr ? materials[index]->address : 0;
}
std::uint32_t highest_material(NxCall &call) {
  return static_cast<std::uint32_t>(call.self<NxWorld>().materials.size() - 1);
}

std::uint32_t create_compartment(NxCall &call) {
  auto &world = call.self<NxWorld>();
  NxCompartment &compartment =
      call.module.adopt(call.process, std::make_unique<NxCompartment>(), call.module.interfaces().compartment, 0);
  compartment.world = &world;
  compartment.type = call.guest.word(call.arg(0));
  world.compartments.push_back(&compartment);
  return compartment.address;
}

std::uint32_t actor_count(NxCall &call) {
  return static_cast<std::uint32_t>(call.self<NxWorld>().actors.size());
}
std::uint32_t actor_array(NxCall &call) {
  const auto &actors = call.self<NxWorld>().actors;
  const std::uint32_t array = call.module.scratch(call.process, static_cast<std::uint32_t>(actors.size()) + 1);
  for (std::uint32_t i = 0; i < actors.size(); ++i) {
    call.guest.put_word(array + i * 4, actors[i]->address);
  }
  return array;
}

// NX_TIMESTEP_FIXED steps of at most `max_step`, at most so many a call.
void set_timing(NxCall &call) {
  NxTiming &timing = call.self<NxWorld>().timing;
  timing.max_step = call.real(0);
  timing.max_iterations = call.arg(1);
}
void get_timing(NxCall &call) {
  const NxTiming &timing = call.self<NxWorld>().timing;
  call.guest.put_real(call.arg(0), timing.max_step);
  call.guest.put_word(call.arg(1), timing.max_iterations);
  call.guest.put_word(call.arg(2), 0);
  if (call.arg(3) != 0) {
    call.guest.put_word(call.arg(3), 0);
  }
}

void simulate(NxCall &call) {
  auto &world = call.self<NxWorld>();
  call.module.next_frame();
  world.simulate(call.real(0));
  if (world.gpu != nullptr) {
    world.gpu->step(call.real(0));
  }
  world.results_pending = true;
}
bool check_results(NxCall &call) {
  return call.self<NxWorld>().results_pending;
}
bool fetch_results(NxCall &call) {
  auto &world = call.self<NxWorld>();
  if (call.arg(2) != 0) {
    call.guest.put_word(call.arg(2), 0);
  }
  if (!std::exchange(world.results_pending, false)) {
    return false;
  }
  report_contacts(call, world);
  report_broken_joints(call, world);
  if (world.gpu != nullptr) {
    world.gpu->collect();
    report_fluids(call, world.gpu->particles());
    report_cloths(call, world.gpu->cloths());
  }
  return true;
}

bool always(NxCall & /*call*/) {
  return true;
}
void nothing(NxCall & /*call*/) {}
std::uint32_t none(NxCall & /*call*/) {
  return 0;
}

void set_user_notify(NxCall &call) {
  call.self<NxWorld>().user_notify = call.arg(0);
}
std::uint32_t get_user_notify(NxCall &call) {
  return call.self<NxWorld>().user_notify;
}
void set_contact_report(NxCall &call) {
  call.self<NxWorld>().contact_report = call.arg(0);
}
std::uint32_t get_contact_report(NxCall &call) {
  return call.self<NxWorld>().contact_report;
}

// The game copes without these: it checks what it is given.
std::uint32_t create_soft_body(NxCall &call) {
  call.module.not_simulated("a soft body");
  return 0;
}
std::uint32_t create_effector(NxCall &call) {
  call.module.not_simulated("a spring and damper");
  return 0;
}

} // namespace

std::vector<NxSlot> scene_slots() {
  return {
      slot<set_gravity>(0x14, "setGravity", 1),
      slot<get_gravity>(0x18, "getGravity", 1),
      slot<create_actor>(0x1c, "createActor", 1),
      slot<release_actor>(0x20, "releaseActor", 1),
      slot<create_joint>(0x24, "createJoint", 1),
      slot<release_joint>(0x28, "releaseJoint", 1),
      slot<create_effector>(0x2c, "createSpringAndDamperEffector", 1),
      slot<create_force_field>(0x38, "createForceField", 1),
      slot<release_force_field>(0x3c, "releaseForceField", 1),
      slot<force_field_count>(0x40, "getNbForceFields"),
      slot<create_linear_kernel>(0x48, "createForceFieldLinearKernel", 1),
      slot<release_linear_kernel>(0x4c, "releaseForceFieldLinearKernel", 1),
      slot<create_material>(0x90, "createMaterial", 1),
      slot<release_material>(0x94, "releaseMaterial", 1),
      slot<create_compartment>(0x98, "createCompartment", 1),
      slot<actor_count>(0xfc, "getNbActors"),
      slot<actor_array>(0x100, "getActors"),
      slot<highest_material>(0x13c, "getHighestMaterialIndex"),
      slot<material_at>(0x140, "getMaterialFromIndex", 1),
      slot<nothing>(0x144, "flushStream"),
      slot<set_timing>(0x148, "setTiming", 3),
      slot<get_timing>(0x14c, "getTiming", 4),
      slot<set_user_notify>(0x16c, "setUserNotify", 1),
      slot<get_user_notify>(0x170, "getUserNotify"),
      slot<set_contact_report>(0x19c, "setUserContactReport", 1),
      slot<get_contact_report>(0x1a0, "getUserContactReport"),
      slot<create_fluid>(0x1fc, "createFluid", 1),
      slot<release_fluid>(0x200, "releaseFluid", 1),
      slot<fluid_count>(0x204, "getNbFluids"),
      slot<create_cloth>(0x210, "createCloth", 1),
      slot<release_cloth>(0x214, "releaseCloth", 1),
      slot<cloth_count>(0x218, "getNbCloths"),
      slot<create_soft_body>(0x220, "createSoftBody", 1),
      slot<none>(0x228, "getNbSoftBodies"),
      slot<always>(0x230, "isWritable"),
      slot<simulate>(0x234, "simulate", 1),
      slot<check_results>(0x238, "checkResults", 2),
      slot<fetch_results>(0x23c, "fetchResults", 3),
  };
}

} // namespace bl2::physics
