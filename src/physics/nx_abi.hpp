#pragma once

#include "borderlands2_symbols.hpp"
#include "physxcore_symbols.hpp"

#include <cstdint>

namespace bl2::physics {
// Structure offsets, vtable slots and addresses, generated from bl2-decomp's maps.
namespace abi = symbols::physxcore;
namespace exe = symbols::borderlands2;
} // namespace bl2::physics

// The types and flags of the PhysX 2.8.4 binary interface (bl2-decomp docs/notes/physx-flags.md).
namespace bl2::physics::nx {

// NxForceFieldCoordinates, those the game's fields use.
inline constexpr std::uint32_t kFieldCartesian = 0;
inline constexpr std::uint32_t kFieldSpherical = 1;
// NxForceFieldType: the kind of thing is left alone.
inline constexpr std::uint32_t kFieldNoInteraction = 4;

// The enumerations below are 32 bits wide in the game's structures.
enum class ShapeType : std::uint8_t {
  kPlane,
  kSphere,
  kBox,
  kCapsule,
  kWheel,
  kConvex,
  kMesh,
  kHeightField,
};

enum class JointType : std::uint8_t {
  kPrismatic,
  kRevolute,
  kCylindrical,
  kSpherical,
  kPointOnLine,
  kPointInPlane,
  kDistance,
  kPulley,
  kFixed,
  kD6,
};

enum class Combine : std::uint8_t { kAverage, kMin, kMultiply, kMax };

enum class ForceMode : std::uint8_t {
  kForce,
  kImpulse,
  kVelocityChange,
  kSmoothImpulse,
  kSmoothVelocityChange,
  kAcceleration,
};

enum class Motion : std::uint8_t { kLocked, kLimited, kFree };

inline constexpr std::uint32_t kActorNoCollision = 0x1u;
inline constexpr std::uint32_t kActorNoResponse = 0x2u;

inline constexpr std::uint32_t kBodyNoGravity = 0x1u;
inline constexpr std::uint32_t kBodyFrozen = 0x7eu; // positions x, y, z, then rotations x, y, z
inline constexpr std::uint32_t kBodyKinematic = 0x80u;
inline constexpr std::uint32_t kBodyEnergySleep = 0x800u; // rests by its energy, not its velocities

inline constexpr std::uint32_t kShapeTrigger = 0x7u;
inline constexpr std::uint32_t kShapeNoCollision = 0x10u;
inline constexpr std::uint32_t kShapeNoResponse = 0x1000u;

inline constexpr std::uint32_t kWheelPushesAlongAxis = 0x1u; // not along the ground's normal
inline constexpr std::uint32_t kWheelLateralBySpeed = 0x2u;  // the slip is a speed, not an angle
inline constexpr std::uint32_t kWheelLongitudinalBySpeed = 0x4u;
inline constexpr std::uint32_t kWheelAxleSpeedGiven = 0x10u; // by the game
inline constexpr std::uint32_t kWheelClampedFriction = 0x40u;

inline constexpr std::uint32_t kPairIgnore = 0x1u;
inline constexpr std::uint32_t kPairStartTouch = 0x2u;
inline constexpr std::uint32_t kPairTouch = 0x8u;
inline constexpr std::uint32_t kPairStartThreshold = 0x100u;
inline constexpr std::uint32_t kPairTouchThreshold = 0x400u;

inline constexpr std::uint32_t kJointCollides = 0x1u;

inline constexpr std::uint32_t kDrivePositionType = 0x1u;
inline constexpr std::uint32_t kDriveVelocityType = 0x2u;
inline constexpr std::uint32_t kD6SlerpDrive = 0x1u;

inline constexpr std::uint32_t kFluidNoGravity = 0x2u;
inline constexpr std::uint32_t kFluidPriority = 0x20u;
inline constexpr std::uint32_t kFluidNoInteraction = 2; // the simulation method; the others are SPH and mixed
inline constexpr std::uint32_t kFluidMeetsStatic = 0x1u;
inline constexpr std::uint32_t kParticleTouchesStatic = 0x1u;
inline constexpr std::uint32_t kParticleDelete = 0x1u; // in an update

inline constexpr std::uint32_t kClothStatic = 0x2u;
inline constexpr std::uint32_t kClothNoCollision = 0x4u;
inline constexpr std::uint32_t kClothGravity = 0x20u;
inline constexpr std::uint32_t kClothBending = 0xc0u; // by distance, or by angle
inline constexpr std::uint32_t kClothDamping = 0x100u;
inline constexpr std::uint32_t kClothTearable = 0x1000u;
inline constexpr std::uint32_t kPositionsDirty = 0x1u;
inline constexpr std::uint32_t kNormalsDirty = 0x2u;
inline constexpr std::uint32_t kIndicesDirty = 0x4u;
inline constexpr std::uint32_t kParentsDirty = 0x8u;

// NxInterfaces' "software" device code.
inline constexpr std::uint32_t kDeviceCpu = 0xffff0000;

} // namespace bl2::physics::nx
