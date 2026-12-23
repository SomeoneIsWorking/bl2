#include "physics/nx_interfaces.hpp"

#include <algorithm>

namespace bl2::physics {
namespace {

std::uint32_t scene_of(NxCall &call) {
  return call.self<NxActor>().world->address;
}
void set_name(NxCall &call) {
  call.self<NxActor>().name = call.arg(0);
}
std::uint32_t get_name(NxCall &call) {
  return call.self<NxActor>().name;
}

// --- pose

void set_pose(NxCall &call) {
  auto &actor = call.self<NxActor>();
  actor.world->teleport(actor, call.guest.pose(call.arg(0)));
}
void set_position(NxCall &call) {
  auto &actor = call.self<NxActor>();
  actor.world->teleport(actor, {actor.pose().rotation, call.guest.vec3(call.arg(0))});
}
void set_orientation(NxCall &call) {
  auto &actor = call.self<NxActor>();
  actor.world->teleport(actor, {call.guest.rotation(call.arg(0)), actor.pose().position});
}
void set_orientation_quat(NxCall &call) {
  auto &actor = call.self<NxActor>();
  actor.world->teleport(actor, {call.guest.quat(call.arg(0)), actor.pose().position});
}
std::uint32_t get_pose(NxCall &call) {
  return call.give(call.self<NxActor>().pose());
}
std::uint32_t get_position(NxCall &call) {
  return call.give(call.self<NxActor>().pose().position);
}
std::uint32_t get_orientation(NxCall &call) {
  return call.give_rotation(call.self<NxActor>().pose().rotation);
}
std::uint32_t get_orientation_quat(NxCall &call) {
  return call.give(call.self<NxActor>().pose().rotation);
}

// Where the next step takes a kinematic actor; position and orientation may be asked for one at a time.
void aim(NxActor &actor, const Pose &target) {
  if (actor.kinematic()) {
    actor.target = target;
    actor.has_target = true;
  }
}
Pose aimed(const NxActor &actor) {
  return actor.has_target ? actor.target : actor.pose();
}
void move_pose(NxCall &call) {
  aim(call.self<NxActor>(), call.guest.pose(call.arg(0)));
}
void move_position(NxCall &call) {
  auto &actor = call.self<NxActor>();
  aim(actor, {aimed(actor).rotation, call.guest.vec3(call.arg(0))});
}
void move_orientation(NxCall &call) {
  auto &actor = call.self<NxActor>();
  aim(actor, {call.guest.rotation(call.arg(0)), aimed(actor).position});
}
void move_orientation_quat(NxCall &call) {
  auto &actor = call.self<NxActor>();
  aim(actor, {call.guest.quat(call.arg(0)), aimed(actor).position});
}

// --- shapes

std::uint32_t create_shape(NxCall &call) {
  auto &actor = call.self<NxActor>();
  const NxShape &shape = call.module.make_shape(call, actor, call.arg(0));
  actor.world->refresh_shapes(actor);
  return shape.address;
}
void release_shape(NxCall &call) {
  auto &actor = call.self<NxActor>();
  auto &shape = call.object_arg<NxShape>(0);
  std::erase(actor.shapes, &shape);
  actor.world->refresh_shapes(actor);
  call.module.release_shape(call.process, shape);
}
std::uint32_t shape_count(NxCall &call) {
  return static_cast<std::uint32_t>(call.self<NxActor>().shapes.size());
}
std::uint32_t shape_array(NxCall &call) {
  auto &actor = call.self<NxActor>();
  win32guest::memory::GuestHeaps &heaps = call.process.heaps();
  const std::uint32_t heap = heaps.process_heap();
  const auto bytes = static_cast<std::uint32_t>(std::max<std::size_t>(actor.shapes.size(), 1) * 4);
  if (actor.shape_array == 0 || heaps.size(heap, actor.shape_array).value_or(0) < bytes) {
    if (actor.shape_array != 0) {
      (void)heaps.free(heap, actor.shape_array);
    }
    const auto block = heaps.allocate(heap, bytes, true);
    if (!block) {
      throw std::runtime_error("no guest room for an actor's shapes");
    }
    actor.shape_array = *block;
  }
  for (std::uint32_t i = 0; i < actor.shapes.size(); ++i) {
    call.guest.put_word(actor.shape_array + i * 4, actor.shapes[i]->address);
  }
  return actor.shape_array;
}

// --- groups and flags

template <std::uint16_t NxActor::*Field> void set_half(NxCall &call) {
  call.self<NxActor>().*Field = static_cast<std::uint16_t>(call.arg(0));
}
template <std::uint16_t NxActor::*Field> std::uint32_t get_half(NxCall &call) {
  return call.self<NxActor>().*Field;
}
void raise_flag(NxCall &call) {
  call.self<NxActor>().flags |= call.arg(0);
}
void clear_flag(NxCall &call) {
  call.self<NxActor>().flags &= ~call.arg(0);
}
bool read_flag(NxCall &call) {
  return (call.self<NxActor>().flags & call.arg(0)) != 0;
}
void reset_pair_filtering(NxCall & /*call*/) {} // every step asks the filter again
bool is_dynamic(NxCall &call) {
  return call.self<NxActor>().dynamic;
}
std::uint32_t compartment_of(NxCall &call) {
  const NxCompartment *compartment = call.self<NxActor>().compartment;
  return compartment == nullptr ? 0 : compartment->address;
}
void set_report_flags(NxCall &call) {
  call.self<NxActor>().contact_report_flags = call.arg(0);
}
std::uint32_t get_report_flags(NxCall &call) {
  return call.self<NxActor>().contact_report_flags;
}

} // namespace

std::vector<NxSlot> actor_slots() {
  return {
      slot<scene_of>(abi::NxActor_vt_getScene, "getScene"),
      slot<set_name>(abi::NxActor_vt_setName, "setName", 1),
      slot<get_name>(abi::NxActor_vt_getName, "getName"),
      slot<set_pose>(abi::NxActor_vt_setGlobalPose, "setGlobalPose", 1),
      slot<set_position>(abi::NxActor_vt_setGlobalPosition, "setGlobalPosition", 1),
      slot<set_orientation>(abi::NxActor_vt_setGlobalOrientation, "setGlobalOrientation", 1),
      slot<set_orientation_quat>(abi::NxActor_vt_setGlobalOrientationQuat, "setGlobalOrientationQuat", 1),
      slot<get_pose>(abi::NxActor_vt_getGlobalPose, "getGlobalPose", 1),
      slot<get_position>(abi::NxActor_vt_getGlobalPosition, "getGlobalPosition", 1),
      slot<get_orientation>(abi::NxActor_vt_getGlobalOrientation, "getGlobalOrientation", 1),
      slot<get_orientation_quat>(abi::NxActor_vt_getGlobalOrientationQuat, "getGlobalOrientationQuat", 1),
      slot<move_pose>(abi::NxActor_vt_moveGlobalPose, "moveGlobalPose", 1),
      slot<move_position>(abi::NxActor_vt_moveGlobalPosition, "moveGlobalPosition", 1),
      slot<move_orientation>(abi::NxActor_vt_moveGlobalOrientation, "moveGlobalOrientation", 1),
      slot<move_orientation_quat>(abi::NxActor_vt_moveGlobalOrientationQuat, "moveGlobalOrientationQuat", 1),
      slot<create_shape>(abi::NxActor_vt_createShape, "createShape", 1),
      slot<release_shape>(abi::NxActor_vt_releaseShape, "releaseShape", 1),
      slot<shape_count>(abi::NxActor_vt_getNbShapes, "getNbShapes"),
      slot<shape_array>(abi::NxActor_vt_getShapes, "getShapes"),
      slot<set_half<&NxActor::group>>(abi::NxActor_vt_setGroup, "setGroup", 1),
      slot<get_half<&NxActor::group>>(abi::NxActor_vt_getGroup, "getGroup"),
      slot<set_half<&NxActor::dominance_group>>(abi::NxActor_vt_setDominanceGroup, "setDominanceGroup", 1),
      slot<get_half<&NxActor::dominance_group>>(abi::NxActor_vt_getDominanceGroup, "getDominanceGroup"),
      slot<raise_flag>(abi::NxActor_vt_raiseActorFlag, "raiseActorFlag", 1),
      slot<clear_flag>(abi::NxActor_vt_clearActorFlag, "clearActorFlag", 1),
      slot<read_flag>(abi::NxActor_vt_readActorFlag, "readActorFlag", 1),
      slot<reset_pair_filtering>(abi::NxActor_vt_resetUserActorPairFiltering, "resetUserActorPairFiltering"),
      slot<is_dynamic>(abi::NxActor_vt_isDynamic, "isDynamic"),
      slot<get_report_flags>(abi::NxActor_vt_getContactReportFlags, "getContactReportFlags"),
      slot<set_report_flags>(abi::NxActor_vt_setContactReportFlags, "setContactReportFlags", 1),
      slot<compartment_of>(abi::NxActor_vt_getCompartment, "getCompartment"),
      slot<get_half<&NxActor::force_field_material>>(abi::NxActor_vt_getForceFieldMaterial, "getForceFieldMaterial"),
      slot<set_half<&NxActor::force_field_material>>(abi::NxActor_vt_setForceFieldMaterial, "setForceFieldMaterial", 1),
  };
}

} // namespace bl2::physics
