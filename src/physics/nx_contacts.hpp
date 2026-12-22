#pragma once

#include "physics/nx_slots.hpp"

#include <cstdint>

namespace bl2::physics {

// Tells the game's NxUserContactReport of the last step's contacts, one call a pair of actors.
void report_contacts(const NxCall &call, NxWorld &world);

// Asks the game's NxUserNotify about each joint the last step broke, and releases those it lets go.
void report_broken_joints(const NxCall &call, NxWorld &world);

// `joint`'s fields from the NxJointDesc of its type at `desc`.
void read_joint(const NxCall &call, NxJoint &joint, std::uint32_t desc);

} // namespace bl2::physics
