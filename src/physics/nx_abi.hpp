#pragma once

#include <cstdint>

// The PhysX 2.8.4 binary interface: structure offsets and flags, read from PhysXCore's saveToDesc
// functions and the exe's own constructors (bl2-decomp config/layouts/physxcore.txt).
namespace bl2::physics::nx {

// What Borderlands2.exe reads directly in an Nx object: its vtable, then two words of its own.
namespace object {
inline constexpr std::uint32_t kUserData = 0x04;
} // namespace object

namespace scene_desc {
inline constexpr std::uint32_t kGravity = 0x00;
inline constexpr std::uint32_t kUserNotify = 0x0c;
inline constexpr std::uint32_t kContactReport = 0x24;
inline constexpr std::uint32_t kMaxTimestep = 0x2c;
inline constexpr std::uint32_t kMaxIterations = 0x30;
} // namespace scene_desc

namespace actor_desc {
inline constexpr std::uint32_t kPose = 0x00;
inline constexpr std::uint32_t kBody = 0x30;
inline constexpr std::uint32_t kDensity = 0x34;
inline constexpr std::uint32_t kFlags = 0x38;
inline constexpr std::uint32_t kGroup = 0x3c;
inline constexpr std::uint32_t kDominanceGroup = 0x3e;
inline constexpr std::uint32_t kContactReportFlags = 0x40;
inline constexpr std::uint32_t kForceFieldMaterial = 0x44;
inline constexpr std::uint32_t kUserData = 0x48;
inline constexpr std::uint32_t kName = 0x4c;
inline constexpr std::uint32_t kCompartment = 0x50;
// An NxArray of NxShapeDesc pointers: its first and past-the-last elements.
inline constexpr std::uint32_t kShapesBegin = 0x5c;
inline constexpr std::uint32_t kShapesEnd = 0x60;
} // namespace actor_desc

namespace body_desc {
inline constexpr std::uint32_t kMassPose = 0x00;
inline constexpr std::uint32_t kInertia = 0x30;
inline constexpr std::uint32_t kMass = 0x3c;
inline constexpr std::uint32_t kLinearVelocity = 0x40;
inline constexpr std::uint32_t kAngularVelocity = 0x4c;
inline constexpr std::uint32_t kWakeUpCounter = 0x58;
inline constexpr std::uint32_t kLinearDamping = 0x5c;
inline constexpr std::uint32_t kAngularDamping = 0x60;
inline constexpr std::uint32_t kMaxAngularVelocity = 0x64;
inline constexpr std::uint32_t kCcdThreshold = 0x68;
inline constexpr std::uint32_t kFlags = 0x6c;
inline constexpr std::uint32_t kSleepAngular = 0x70;
inline constexpr std::uint32_t kSleepLinear = 0x74;
inline constexpr std::uint32_t kSolverIterations = 0x78;
inline constexpr std::uint32_t kContactThreshold = 0x7c;
inline constexpr std::uint32_t kSleepEnergy = 0x80;
inline constexpr std::uint32_t kSleepDamping = 0x84;
} // namespace body_desc

namespace shape_desc {
inline constexpr std::uint32_t kType = 0x04;
inline constexpr std::uint32_t kLocalPose = 0x08;
inline constexpr std::uint32_t kFlags = 0x38;
inline constexpr std::uint32_t kGroup = 0x3c;
inline constexpr std::uint32_t kMaterial = 0x3e;
inline constexpr std::uint32_t kCcdSkeleton = 0x40;
inline constexpr std::uint32_t kDensity = 0x44;
inline constexpr std::uint32_t kMass = 0x48;
inline constexpr std::uint32_t kSkinWidth = 0x4c;
inline constexpr std::uint32_t kUserData = 0x50;
inline constexpr std::uint32_t kName = 0x54;
inline constexpr std::uint32_t kGroupsMask = 0x58;
// The shape's own fields follow the common ones.
inline constexpr std::uint32_t kOwn = 0x6c;
} // namespace shape_desc

namespace wheel_desc {
inline constexpr std::uint32_t kRadius = 0x6c;
inline constexpr std::uint32_t kSuspensionTravel = 0x70;
inline constexpr std::uint32_t kSuspension = 0x74; // spring, damper, target
inline constexpr std::uint32_t kLongitudinalTire = 0x80;
inline constexpr std::uint32_t kLateralTire = 0x98;
inline constexpr std::uint32_t kInverseWheelMass = 0xb0;
inline constexpr std::uint32_t kWheelFlags = 0xb4;
inline constexpr std::uint32_t kMotorTorque = 0xb8;
inline constexpr std::uint32_t kBrakeTorque = 0xbc;
inline constexpr std::uint32_t kSteerAngle = 0xc0;
} // namespace wheel_desc

namespace material_desc {
inline constexpr std::uint32_t kDynamicFriction = 0x00;
inline constexpr std::uint32_t kStaticFriction = 0x04;
inline constexpr std::uint32_t kRestitution = 0x08;
inline constexpr std::uint32_t kFlags = 0x20;
inline constexpr std::uint32_t kFrictionCombine = 0x24;
inline constexpr std::uint32_t kRestitutionCombine = 0x28;
} // namespace material_desc

namespace joint_desc {
inline constexpr std::uint32_t kType = 0x04;
inline constexpr std::uint32_t kActors = 0x08;
inline constexpr std::uint32_t kLocalNormals = 0x10;
inline constexpr std::uint32_t kLocalAxes = 0x28;
inline constexpr std::uint32_t kLocalAnchors = 0x40;
inline constexpr std::uint32_t kMaxForce = 0x58;
inline constexpr std::uint32_t kMaxTorque = 0x5c;
inline constexpr std::uint32_t kUserData = 0x68;
inline constexpr std::uint32_t kName = 0x6c;
inline constexpr std::uint32_t kJointFlags = 0x70;
} // namespace joint_desc

namespace d6_desc {
inline constexpr std::uint32_t kLinearMotion = 0x74; // x, y, z
inline constexpr std::uint32_t kSwing1Motion = 0x80;
inline constexpr std::uint32_t kSwing2Motion = 0x84;
inline constexpr std::uint32_t kTwistMotion = 0x88;
// Each soft limit: value, restitution, spring, damping.
inline constexpr std::uint32_t kLinearLimit = 0x8c;
inline constexpr std::uint32_t kSwing1Limit = 0x9c;
inline constexpr std::uint32_t kSwing2Limit = 0xac;
inline constexpr std::uint32_t kTwistLow = 0xbc;
inline constexpr std::uint32_t kTwistHigh = 0xcc;
// Each drive: type, spring, damping, force limit.
inline constexpr std::uint32_t kLinearDrive = 0xdc; // x, y, z
inline constexpr std::uint32_t kSwingDrive = 0x10c;
inline constexpr std::uint32_t kTwistDrive = 0x11c;
inline constexpr std::uint32_t kSlerpDrive = 0x12c;
inline constexpr std::uint32_t kDrivePosition = 0x13c;
inline constexpr std::uint32_t kDriveOrientation = 0x148;
inline constexpr std::uint32_t kDriveLinearVelocity = 0x158;
inline constexpr std::uint32_t kDriveAngularVelocity = 0x164;
inline constexpr std::uint32_t kFlags = 0x180;
inline constexpr std::uint32_t kEnd = 0x184;
} // namespace d6_desc

namespace pulley_desc {
inline constexpr std::uint32_t kAnchors = 0x74; // two points
inline constexpr std::uint32_t kDistance = 0x8c;
inline constexpr std::uint32_t kStiffness = 0x90;
inline constexpr std::uint32_t kRatio = 0x94;
inline constexpr std::uint32_t kFlags = 0x98;
inline constexpr std::uint32_t kEnd = 0xa8;
} // namespace pulley_desc

namespace force_field_desc {
inline constexpr std::uint32_t kPose = 0x00;
inline constexpr std::uint32_t kActor = 0x30;
inline constexpr std::uint32_t kCoordinates = 0x34;
inline constexpr std::uint32_t kGroup = 0x50;
inline constexpr std::uint32_t kGroupsMask = 0x54;
inline constexpr std::uint32_t kKernel = 0x64;
inline constexpr std::uint32_t kFluidType = 0x6c;
inline constexpr std::uint32_t kClothType = 0x70;
inline constexpr std::uint32_t kBodyType = 0x78;
inline constexpr std::uint32_t kUserData = 0x84;
} // namespace force_field_desc

// NxForceFieldCoordinates, those the game's fields use.
inline constexpr std::uint32_t kFieldCartesian = 0;
inline constexpr std::uint32_t kFieldSpherical = 1;
// NxForceFieldType: the kind of thing is left alone.
inline constexpr std::uint32_t kFieldNoInteraction = 4;

namespace force_field_shape_desc {
inline constexpr std::uint32_t kType = 0x04; // a ShapeType
inline constexpr std::uint32_t kPose = 0x08; // in the field's frame
inline constexpr std::uint32_t kOwn = 0x40;
} // namespace force_field_shape_desc

// The game's own kernel for its radial fields: a push outwards inside a radius.
namespace radial_kernel {
inline constexpr std::uint32_t kVtable = 0x017442e4;
inline constexpr std::uint32_t kStrength = 0x0c;
inline constexpr std::uint32_t kRadius = 0x10;
inline constexpr std::uint32_t kFade = 0x18;  // one over the radius
inline constexpr std::uint32_t kFades = 0x1c; // whether it weakens towards the radius
} // namespace radial_kernel

namespace fluid_desc {
inline constexpr std::uint32_t kMaxParticles = 0x40;
inline constexpr std::uint32_t kReserve = 0x44;
inline constexpr std::uint32_t kRestParticlesPerMeter = 0x48;
inline constexpr std::uint32_t kRestDensity = 0x4c;
// These two are multiples of the rest distance; the first is for one step.
inline constexpr std::uint32_t kMotionLimit = 0x54;
inline constexpr std::uint32_t kCollisionDistance = 0x58;
inline constexpr std::uint32_t kViscosity = 0x64;
inline constexpr std::uint32_t kDamping = 0x6c;
inline constexpr std::uint32_t kAcceleration = 0x74;
// Against static shapes; the same three against dynamic ones follow at 0xa0.
inline constexpr std::uint32_t kRestitution = 0x90;
inline constexpr std::uint32_t kDynamicFriction = 0x94;
inline constexpr std::uint32_t kStaticFriction = 0x98;
inline constexpr std::uint32_t kSimulationMethod = 0xb4;
inline constexpr std::uint32_t kCollisionMethod = 0xb8;
inline constexpr std::uint32_t kGroup = 0xbc;
inline constexpr std::uint32_t kGroupsMask = 0xc0;
inline constexpr std::uint32_t kParticles = 0xd4; // an NxParticleData the SDK writes
inline constexpr std::uint32_t kDeletedCount = 0x114;
inline constexpr std::uint32_t kDeletedIds = 0x118;
inline constexpr std::uint32_t kDeletedStride = 0x11c;
inline constexpr std::uint32_t kCreatedCount = 0x124;
inline constexpr std::uint32_t kCreatedIds = 0x128;
inline constexpr std::uint32_t kCreatedStride = 0x12c;
inline constexpr std::uint32_t kPackets = 0x134;
inline constexpr std::uint32_t kPacketCount = 0x138;
inline constexpr std::uint32_t kFlags = 0x13c;
inline constexpr std::uint32_t kUserData = 0x140;
} // namespace fluid_desc

// NxParticleData: where the count is, the arrays, then their strides.
namespace particle_data {
inline constexpr std::uint32_t kCount = 0x00;
inline constexpr std::uint32_t kPosition = 0x04;
inline constexpr std::uint32_t kVelocity = 0x08;
inline constexpr std::uint32_t kLife = 0x0c;
inline constexpr std::uint32_t kDensity = 0x10;
inline constexpr std::uint32_t kId = 0x14;
inline constexpr std::uint32_t kFlags = 0x18;
inline constexpr std::uint32_t kNormal = 0x1c;
inline constexpr std::uint32_t kPositionStride = 0x20;
inline constexpr std::uint32_t kVelocityStride = 0x24;
inline constexpr std::uint32_t kLifeStride = 0x28;
inline constexpr std::uint32_t kDensityStride = 0x2c;
inline constexpr std::uint32_t kIdStride = 0x30;
inline constexpr std::uint32_t kFlagsStride = 0x34;
inline constexpr std::uint32_t kNormalStride = 0x38;
} // namespace particle_data

namespace particle_update {
inline constexpr std::uint32_t kCount = 0x04;
inline constexpr std::uint32_t kForces = 0x08;
inline constexpr std::uint32_t kFlags = 0x0c;
inline constexpr std::uint32_t kIds = 0x10;
inline constexpr std::uint32_t kFlagsStride = 0x18;
inline constexpr std::uint32_t kIdsStride = 0x1c;
} // namespace particle_update

// What the game sets through NxCloth's own methods right after is left out.
namespace cloth_desc {
inline constexpr std::uint32_t kMesh = 0x00;
inline constexpr std::uint32_t kPose = 0x04;
inline constexpr std::uint32_t kDensity = 0x3c;
inline constexpr std::uint32_t kMeshData = 0xa4; // an NxMeshData the SDK writes
inline constexpr std::uint32_t kGroupsMask = 0xfc;
inline constexpr std::uint32_t kGroup = 0x128;
inline constexpr std::uint32_t kFlags = 0x12c;
inline constexpr std::uint32_t kUserData = 0x130;
} // namespace cloth_desc

// NxMeshData: each array with its stride.
namespace mesh_data {
inline constexpr std::uint32_t kPositions = 0x00;
inline constexpr std::uint32_t kNormals = 0x04;
inline constexpr std::uint32_t kPositionStride = 0x08;
inline constexpr std::uint32_t kNormalStride = 0x0c;
inline constexpr std::uint32_t kMaxVertices = 0x10;
inline constexpr std::uint32_t kVertexCount = 0x14;
inline constexpr std::uint32_t kIndices = 0x18;
inline constexpr std::uint32_t kIndexStride = 0x1c;
inline constexpr std::uint32_t kMaxIndices = 0x20;
inline constexpr std::uint32_t kIndexCount = 0x24;
inline constexpr std::uint32_t kParents = 0x28;
inline constexpr std::uint32_t kParentStride = 0x2c;
inline constexpr std::uint32_t kMaxParents = 0x30;
inline constexpr std::uint32_t kParentCount = 0x34;
inline constexpr std::uint32_t kDirtyFlags = 0x38;
} // namespace mesh_data

// NxClothMeshDesc, as NxClothMesh::saveToDesc fills it.
namespace cloth_mesh_desc {
inline constexpr std::uint32_t kVertices = 0x00;
inline constexpr std::uint32_t kTriangles = 0x04;
inline constexpr std::uint32_t kPointStride = 0x08;
inline constexpr std::uint32_t kTriangleStride = 0x0c;
inline constexpr std::uint32_t kPoints = 0x10;
inline constexpr std::uint32_t kIndices = 0x14;
inline constexpr std::uint32_t kFlags = 0x18;
inline constexpr std::uint32_t kEnd = 0x34;
} // namespace cloth_mesh_desc

// NxContactPair, handed to NxUserContactReport::onContactNotify.
namespace contact_pair {
inline constexpr std::uint32_t kActors = 0x00;
inline constexpr std::uint32_t kStream = 0x08;
inline constexpr std::uint32_t kNormalForce = 0x0c;
inline constexpr std::uint32_t kFrictionForce = 0x18;
inline constexpr std::uint32_t kDeleted = 0x24;
inline constexpr std::uint32_t kBytes = 0x28;
} // namespace contact_pair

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
