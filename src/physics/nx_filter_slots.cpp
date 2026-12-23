#include "physics/nx_interfaces.hpp"

namespace bl2::physics {
namespace {

std::uint16_t group(const NxCall &call, unsigned index) {
  return static_cast<std::uint16_t>(call.arg(index));
}

void set_actor_pair(NxCall &call) {
  call.self<NxWorld>().set_pair_flags(call.object_arg<NxActor>(0), call.object_arg<NxActor>(1), call.arg(2));
}
std::uint32_t get_actor_pair(NxCall &call) {
  return call.self<NxWorld>().pair_flags(call.object_arg<NxActor>(0), call.object_arg<NxActor>(1));
}
void set_group_collision(NxCall &call) {
  call.self<NxWorld>().set_group_collision(group(call, 0), group(call, 1), call.flag(2));
}
bool get_group_collision(NxCall &call) {
  return call.self<NxWorld>().group_collision(group(call, 0), group(call, 1));
}
void set_actor_groups(NxCall &call) {
  call.self<NxWorld>().set_actor_group_flags(group(call, 0), group(call, 1), call.arg(2));
}
std::uint32_t get_actor_groups(NxCall &call) {
  return call.self<NxWorld>().actor_group_flags(group(call, 0), group(call, 1));
}
void set_ops(NxCall &call) {
  MaskFilter &filter = call.self<NxWorld>().mask_filter;
  for (unsigned i = 0; i < filter.ops.size(); ++i) {
    filter.ops.at(i) = static_cast<FilterOp>(call.arg(i));
  }
}
void set_result(NxCall &call) {
  call.self<NxWorld>().mask_filter.result = call.flag(0);
}
template <GroupsMask MaskFilter::*Constant> void set_constant(NxCall &call) {
  GroupsMask &constant = call.self<NxWorld>().mask_filter.*Constant;
  for (std::uint32_t i = 0; i < constant.size(); ++i) {
    constant.at(i) = call.guest.word(call.arg(0) + i * 4);
  }
}

} // namespace

std::vector<NxSlot> scene_filter_slots() {
  return {
      slot<set_actor_pair>(abi::NxScene_vt_setActorPairFlags, "setActorPairFlags", 3),
      slot<get_actor_pair>(abi::NxScene_vt_getActorPairFlags, "getActorPairFlags", 2),
      slot<set_group_collision>(abi::NxScene_vt_setGroupCollisionFlag, "setGroupCollisionFlag", 3),
      slot<get_group_collision>(abi::NxScene_vt_getGroupCollisionFlag, "getGroupCollisionFlag", 2),
      slot<set_actor_groups>(abi::NxScene_vt_setActorGroupPairFlags, "setActorGroupPairFlags", 3),
      slot<get_actor_groups>(abi::NxScene_vt_getActorGroupPairFlags, "getActorGroupPairFlags", 2),
      slot<set_ops>(abi::NxScene_vt_setFilterOps, "setFilterOps", 3),
      slot<set_result>(abi::NxScene_vt_setFilterBool, "setFilterBool", 1),
      slot<set_constant<&MaskFilter::constant0>>(abi::NxScene_vt_setFilterConstant0, "setFilterConstant0", 1),
      slot<set_constant<&MaskFilter::constant1>>(abi::NxScene_vt_setFilterConstant1, "setFilterConstant1", 1),
  };
}

} // namespace bl2::physics
