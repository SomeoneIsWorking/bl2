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
      slot<actor_of>(0x04, "getActor"),
      slot<set_half<&NxShape::group>>(0x08, "setGroup", 1),
      slot<get_half<&NxShape::group>>(0x0c, "getGroup"),
      slot<world_bounds>(0x10, "getWorldBounds", 1),
      slot<set_flag>(0x14, "setFlag", 2),
      slot<get_flag>(0x18, "getFlag", 1),
      slot<set_local_pose>(0x1c, "setLocalPose", 1),
      slot<set_local_position>(0x20, "setLocalPosition", 1),
      slot<set_local_orientation>(0x24, "setLocalOrientation", 1),
      slot<get_local_pose>(0x28, "getLocalPose", 1),
      slot<get_local_position>(0x2c, "getLocalPosition", 1),
      slot<get_local_orientation>(0x30, "getLocalOrientation", 1),
      slot<set_global_pose>(0x34, "setGlobalPose", 1),
      slot<set_global_position>(0x38, "setGlobalPosition", 1),
      slot<set_global_orientation>(0x3c, "setGlobalOrientation", 1),
      slot<get_global_pose>(0x40, "getGlobalPose", 1),
      slot<get_global_position>(0x44, "getGlobalPosition", 1),
      slot<get_global_orientation>(0x48, "getGlobalOrientation", 1),
      slot<set_half<&NxShape::material>>(0x4c, "setMaterial", 1),
      slot<get_half<&NxShape::material>>(0x50, "getMaterial"),
      slot<set_skin_width>(0x54, "setSkinWidth", 1),
      slot<get_skin_width>(0x58, "getSkinWidth"),
      slot<get_type>(0x5c, "getType"),
      slot<set_ccd_skeleton>(0x60, "setCCDSkeleton", 1),
      slot<get_ccd_skeleton>(0x64, "getCCDSkeleton"),
      slot<is>(0x68, "is", 1),
      slot<is>(0x6c, "is (const)", 1),
      slot<set_name>(0x70, "setName", 1),
      slot<get_name>(0x74, "getName"),
      slot<set_mask>(0x8c, "setGroupsMask", 1),
      slot<get_mask>(0x90, "getGroupsMask", 1),
  };
}

std::vector<NxSlot> box_slots() {
  return {slot<set_box>(0x9c, "setDimensions", 1), slot<get_box>(0xa0, "getDimensions", 1)};
}
std::vector<NxSlot> sphere_slots() {
  return {slot<set_radius>(0x9c, "setRadius", 1), slot<get_radius>(0xa0, "getRadius")};
}
std::vector<NxSlot> capsule_slots() {
  return {slot<set_capsule>(0x9c, "setDimensions", 2),
          slot<set_radius>(0xa0, "setRadius", 1),
          slot<get_radius>(0xa4, "getRadius"),
          slot<set_height>(0xa8, "setHeight", 1),
          slot<get_height>(0xac, "getHeight")};
}
std::vector<NxSlot> convex_slots() {
  return {slot<get_mesh>(0xa0, "getConvexMesh"), slot<get_mesh>(0xa4, "getConvexMesh (const)")};
}
std::vector<NxSlot> mesh_slots() {
  return {slot<get_mesh>(0xa0, "getTriangleMesh"), slot<get_mesh>(0xa4, "getTriangleMesh (const)")};
}
std::vector<NxSlot> height_field_slots() {
  return {slot<get_mesh>(0xa0, "getHeightField"),
          slot<get_scale<0>>(0xa4, "getHeightScale"),
          slot<get_scale<1>>(0xa8, "getRowScale"),
          slot<get_scale<2>>(0xac, "getColumnScale")};
}

} // namespace bl2::physics
