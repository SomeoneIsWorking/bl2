#include "physics/nx_interfaces.hpp"

namespace bl2::physics {
namespace {

std::uint32_t actor_of(NxCall &call) {
  return call.self<NxShape>().actor->address;
}
template <std::uint16_t NxShape::*Field> void set_half(NxCall &call) {
  call.self<NxShape>().*Field = static_cast<std::uint16_t>(call.arg(0));
}
template <std::uint16_t NxShape::*Field> std::uint32_t get_half(NxCall &call) {
  return call.self<NxShape>().*Field;
}
// NxBounds3: the least corner, then the greatest.
void world_bounds(NxCall &call) {
  const auto &shape = call.self<NxShape>();
  const Pose pose = shape.actor->pose() * shape.local;
  JPH::AABox bounds(pose.position, pose.position);
  if (shape.geometry != nullptr) {
    const JPH::Mat44 center =
        JPH::Mat44::sRotationTranslation(pose.rotation, pose.apply(shape.geometry->GetCenterOfMass()));
    bounds = shape.geometry->GetWorldSpaceBounds(center, JPH::Vec3::sOne());
  }
  call.guest.put_vec3(call.arg(0), bounds.mMin);
  call.guest.put_vec3(call.arg(0) + 12, bounds.mMax);
}
void set_flag(NxCall &call) {
  auto &shape = call.self<NxShape>();
  shape.flags = call.flag(1) ? shape.flags | call.arg(0) : shape.flags & ~call.arg(0);
}
bool get_flag(NxCall &call) {
  return (call.self<NxShape>().flags & call.arg(0)) != 0;
}

void place(NxShape &shape, const Pose &local) {
  shape.local = local;
  shape.actor->world->refresh_shapes(*shape.actor);
}
Pose global_pose(const NxShape &shape) {
  return shape.actor->pose() * shape.local;
}
void place_globally(NxShape &shape, const Pose &global) {
  place(shape, shape.actor->pose().inverse() * global);
}
void set_local_pose(NxCall &call) {
  place(call.self<NxShape>(), call.guest.pose(call.arg(0)));
}
void set_local_position(NxCall &call) {
  auto &shape = call.self<NxShape>();
  place(shape, {shape.local.rotation, call.guest.vec3(call.arg(0))});
}
void set_local_orientation(NxCall &call) {
  auto &shape = call.self<NxShape>();
  place(shape, {call.guest.rotation(call.arg(0)), shape.local.position});
}
std::uint32_t get_local_pose(NxCall &call) {
  return call.give(call.self<NxShape>().local);
}
std::uint32_t get_local_position(NxCall &call) {
  return call.give(call.self<NxShape>().local.position);
}
std::uint32_t get_local_orientation(NxCall &call) {
  return call.give_rotation(call.self<NxShape>().local.rotation);
}
void set_global_pose(NxCall &call) {
  place_globally(call.self<NxShape>(), call.guest.pose(call.arg(0)));
}
void set_global_position(NxCall &call) {
  auto &shape = call.self<NxShape>();
  place_globally(shape, {global_pose(shape).rotation, call.guest.vec3(call.arg(0))});
}
void set_global_orientation(NxCall &call) {
  auto &shape = call.self<NxShape>();
  place_globally(shape, {call.guest.rotation(call.arg(0)), global_pose(shape).position});
}
std::uint32_t get_global_pose(NxCall &call) {
  return call.give(global_pose(call.self<NxShape>()));
}
std::uint32_t get_global_position(NxCall &call) {
  return call.give(global_pose(call.self<NxShape>()).position);
}
std::uint32_t get_global_orientation(NxCall &call) {
  return call.give_rotation(global_pose(call.self<NxShape>()).rotation);
}

void set_skin_width(NxCall &call) {
  call.self<NxShape>().skin_width = call.real(0);
}
float get_skin_width(NxCall &call) {
  return call.self<NxShape>().skin_width;
}
std::uint32_t get_type(NxCall &call) {
  return static_cast<std::uint32_t>(call.self<NxShape>().type);
}
std::uint32_t is(NxCall &call) {
  const auto &shape = call.self<NxShape>();
  return static_cast<std::uint32_t>(shape.type) == call.arg(0) ? shape.address : 0;
}
void set_ccd_skeleton(NxCall &call) {
  call.self<NxShape>().ccd_skeleton = call.arg(0);
}
std::uint32_t get_ccd_skeleton(NxCall &call) {
  return call.self<NxShape>().ccd_skeleton;
}
void set_name(NxCall &call) {
  call.self<NxShape>().name = call.arg(0);
}
std::uint32_t get_name(NxCall &call) {
  return call.self<NxShape>().name;
}
void set_mask(NxCall &call) {
  auto &shape = call.self<NxShape>();
  for (std::uint32_t i = 0; i < shape.mask.size(); ++i) {
    shape.mask.at(i) = call.guest.word(call.arg(0) + i * 4);
  }
}
std::uint32_t get_mask(NxCall &call) {
  const auto &shape = call.self<NxShape>();
  for (std::uint32_t i = 0; i < shape.mask.size(); ++i) {
    call.guest.put_word(call.arg(0) + i * 4, shape.mask.at(i));
  }
  return call.arg(0);
}

// --- each type's own

void resized(NxCall &call, NxShape &shape) {
  call.module.reshape(call, shape);
}
void set_box(NxCall &call) {
  auto &shape = call.self<NxShape>();
  shape.size = call.guest.vec3(call.arg(0));
  resized(call, shape);
}
std::uint32_t get_box(NxCall &call) {
  return call.give(call.self<NxShape>().size);
}
void set_radius(NxCall &call) {
  auto &shape = call.self<NxShape>();
  shape.size = JPH::Vec3::sReplicate(call.real(0));
  resized(call, shape);
}
float get_radius(NxCall &call) {
  return call.self<NxShape>().size.GetX();
}
void set_capsule(NxCall &call) {
  auto &shape = call.self<NxShape>();
  shape.size = JPH::Vec3::sReplicate(call.real(0));
  shape.height = call.real(1);
  resized(call, shape);
}
void set_height(NxCall &call) {
  auto &shape = call.self<NxShape>();
  shape.height = call.real(0);
  resized(call, shape);
}
float get_height(NxCall &call) {
  return call.self<NxShape>().height;
}
std::uint32_t get_mesh(NxCall &call) {
  return call.self<NxShape>().mesh;
}
template <int Axis> float get_scale(NxCall &call) {
  return call.self<NxShape>().size[Axis];
}

} // namespace

std::vector<NxSlot> shape_slots() {
  return {
      slot<actor_of>(abi::NxShape_vt_getActor, "getActor"),
      slot<set_half<&NxShape::group>>(abi::NxShape_vt_setGroup, "setGroup", 1),
      slot<get_half<&NxShape::group>>(abi::NxShape_vt_getGroup, "getGroup"),
      slot<world_bounds>(abi::NxShape_vt_getWorldBounds, "getWorldBounds", 1),
      slot<set_flag>(abi::NxShape_vt_setFlag, "setFlag", 2),
      slot<get_flag>(abi::NxShape_vt_getFlag, "getFlag", 1),
      slot<set_local_pose>(abi::NxShape_vt_setLocalPose, "setLocalPose", 1),
      slot<set_local_position>(abi::NxShape_vt_setLocalPosition, "setLocalPosition", 1),
      slot<set_local_orientation>(abi::NxShape_vt_setLocalOrientation, "setLocalOrientation", 1),
      slot<get_local_pose>(abi::NxShape_vt_getLocalPose, "getLocalPose", 1),
      slot<get_local_position>(abi::NxShape_vt_getLocalPosition, "getLocalPosition", 1),
      slot<get_local_orientation>(abi::NxShape_vt_getLocalOrientation, "getLocalOrientation", 1),
      slot<set_global_pose>(abi::NxShape_vt_setGlobalPose, "setGlobalPose", 1),
      slot<set_global_position>(abi::NxShape_vt_setGlobalPosition, "setGlobalPosition", 1),
      slot<set_global_orientation>(abi::NxShape_vt_setGlobalOrientation, "setGlobalOrientation", 1),
      slot<get_global_pose>(abi::NxShape_vt_getGlobalPose, "getGlobalPose", 1),
      slot<get_global_position>(abi::NxShape_vt_getGlobalPosition, "getGlobalPosition", 1),
      slot<get_global_orientation>(abi::NxShape_vt_getGlobalOrientation, "getGlobalOrientation", 1),
      slot<set_half<&NxShape::material>>(abi::NxShape_vt_setMaterial, "setMaterial", 1),
      slot<get_half<&NxShape::material>>(abi::NxShape_vt_getMaterial, "getMaterial"),
      slot<set_skin_width>(abi::NxShape_vt_setSkinWidth, "setSkinWidth", 1),
      slot<get_skin_width>(abi::NxShape_vt_getSkinWidth, "getSkinWidth"),
      slot<get_type>(abi::NxShape_vt_getType, "getType"),
      slot<set_ccd_skeleton>(abi::NxShape_vt_setCCDSkeleton, "setCCDSkeleton", 1),
      slot<get_ccd_skeleton>(abi::NxShape_vt_getCCDSkeleton, "getCCDSkeleton"),
      slot<is>(abi::NxShape_vt_is, "is", 1),
      slot<is>(abi::NxShape_vt_is_const, "is (const)", 1),
      slot<set_name>(abi::NxShape_vt_setName, "setName", 1),
      slot<get_name>(abi::NxShape_vt_getName, "getName"),
      slot<set_mask>(abi::NxShape_vt_setGroupsMask, "setGroupsMask", 1),
      slot<get_mask>(abi::NxShape_vt_getGroupsMask, "getGroupsMask", 1),
  };
}

std::vector<NxSlot> box_slots() {
  return {slot<set_box>(abi::NxBoxShape_vt_setDimensions, "setDimensions", 1),
          slot<get_box>(abi::NxBoxShape_vt_getDimensions, "getDimensions", 1)};
}
std::vector<NxSlot> sphere_slots() {
  return {slot<set_radius>(abi::NxSphereShape_vt_setRadius, "setRadius", 1),
          slot<get_radius>(abi::NxSphereShape_vt_getRadius, "getRadius")};
}
std::vector<NxSlot> capsule_slots() {
  return {slot<set_capsule>(abi::NxCapsuleShape_vt_setDimensions, "setDimensions", 2),
          slot<set_radius>(abi::NxCapsuleShape_vt_setRadius, "setRadius", 1),
          slot<get_radius>(abi::NxCapsuleShape_vt_getRadius, "getRadius"),
          slot<set_height>(abi::NxCapsuleShape_vt_setHeight, "setHeight", 1),
          slot<get_height>(abi::NxCapsuleShape_vt_getHeight, "getHeight")};
}
std::vector<NxSlot> convex_slots() {
  return {slot<get_mesh>(abi::NxConvexShape_vt_getConvexMesh, "getConvexMesh"),
          slot<get_mesh>(abi::NxConvexShape_vt_getConvexMesh_const, "getConvexMesh (const)")};
}
std::vector<NxSlot> mesh_slots() {
  return {slot<get_mesh>(abi::NxTriangleMeshShape_vt_getTriangleMesh, "getTriangleMesh"),
          slot<get_mesh>(abi::NxTriangleMeshShape_vt_getTriangleMesh_const, "getTriangleMesh (const)")};
}
std::vector<NxSlot> height_field_slots() {
  return {slot<get_mesh>(abi::NxHeightFieldShape_vt_getHeightField, "getHeightField"),
          slot<get_scale<0>>(abi::NxHeightFieldShape_vt_getHeightScale, "getHeightScale"),
          slot<get_scale<1>>(abi::NxHeightFieldShape_vt_getRowScale, "getRowScale"),
          slot<get_scale<2>>(abi::NxHeightFieldShape_vt_getColumnScale, "getColumnScale")};
}

} // namespace bl2::physics
