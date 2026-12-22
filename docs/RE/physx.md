# PhysX (G3)

What the game needs from PhysX, and how to replace it. Static evidence from `Borderlands2.exe`
(Ghidra, `tools/ghidra/Bl2Query.java`) and the Linux build's RTTI; and, below, a run-time census.

## SDK version: 2.8.4

`FUN_00b1da80` (PhysX init) passes `0x02080400` (`NX_PHYSICS_SDK_VERSION` for 2.8.4) to both
`NxGetCookingLib` and `NxCreatePhysicsSDK`, and to the extension's post-create call. This matches
the forum report of 2.8.4.8 DLLs.

## Modules

| Module | How the exe reaches it | Exports used |
|---|---|---|
| `PhysXLoader.dll` | `LoadLibraryW` in `FUN_00b1da80`, then six delay-load thunks (IAT `0x019dfc7c..0x019dfc90`) | `NxCreatePhysicsSDK`, `NxGetCookingLib`, `NxReleasePhysicsSDK`, `NxGetPhysicsSDK`, `NxGetUtilLib`, `NxGetPhysicsSDKAllocator` |
| `PhysXExtensions.dll` | ordinary import (`0x016176e8`) | `NxCreateExtension` |
| `PhysXDevice.dll` | `LoadLibrary` + `GetProcAddress` in `FUN_00d6b0e0` | `physxDevInit`, `physxDevGetHwSelection`, `physxDevClose` (GPU detection) |
| `PhysXCore.dll`, `PhysXCooking.dll` | loaded by `PhysXLoader.dll`; the exe never names them | through the returned interfaces |

No `NxCharacter`, `cudart` or APEX module name appears in the exe. UE3's APEX classes are present
(`UApexDestructibleAsset`, `UApexClothingAsset`, `ApexDummy`, shader define `NO_APEX`) but nothing
loads an APEX runtime, so APEX looks compiled out; confirm at run time.

`NxGetPhysicsSDKAllocator` has 141 call sites: every Nx container and descriptor the exe allocates
goes through the SDK allocator. A replacement must keep that export cheap.

## Initialisation (`FUN_00b1da80`)

```text
clamp 0x01a9bc08 to 0..2                     // nonzero enables PhysX GPU; consistent with PhysXLevel, unconfirmed
LoadLibraryW("PhysXLoader.dll")              // failure only logs
cooking = NxGetCookingLib(0x02080400)        // null -> "drivers out of date" box, exit(1)
desc    = { hwPageSize 0x10000, hwPageMax 0x100, hwConvexMax 0x800, cookerThreadMask 0,
            flags 3, gpuHeapSize 0x20, meshCacheSize -1 }
          // GPU off: gpuHeapSize 0; GPU on: flags &= ~1, heap and cache from
          // [Engine.Engine] PhysXGpuHeapSize / PhysXMeshCacheSize
ext     = NxCreateExtension(2)
alloc   = ext->vtbl[+0x0c](userAllocator, 1, 4)
sdk     = NxCreatePhysicsSDK(0x02080400, alloc, outputStream, &desc, &error,
                             "26097F37-C68B-4fc0-AA37-6FE164B5308A")
cooking->vtbl[+0x0c](sdk->vtbl[+0x88]()->vtbl[+0x14](outputStream))   // NxInitCooking
ext->vtbl[+0x10](sdk, 0x02080400)
sdk->setParameter(1, 0.025)                  // NX_SKIN_WIDTH
sdk->setParameter(0x60, 1.0); setParameter(0x44, 0); setParameter(0x62, 0); setParameter(0x63, 1.0)
cooking->NxSetCookingParams(cooking->NxGetCookingParams() with one field changed)
```

Globals: SDK `0x01aae060`, extension `0x01aae064`, cooking `0x01aae068`. Shutdown is `FUN_00b41220`
(`NxCloseCooking`, `NxReleasePhysicsSDK`).

## Call surface the exe uses directly

Slots called through the three globals, from every function that reads them. The SDK's names are
PhysXCore's own ([slot names](#slot-names)); the cooking names follow the 2.8 interface order.

| Interface | Slot | Name | Callers |
|---|---|---|---|
| `NxPhysicsSDK` | +0x08 | `setParameter(NxParameter, NxReal)` | `FUN_00b1da80`, `FUN_00b37940` (debug flags), `FUN_0088f7c0`, `FUN_008969c0` |
| | +0x0c | `getParameter(NxParameter)` | `FUN_00b37940`, `FUN_00c34420`, `FUN_00c51d90` (param `0x4e`) |
| | +0x10 | `createScene(desc)` | `FUN_00b3a0a0` (`Creating Primary PhysX Scene.`) |
| | +0x14 | `releaseScene` | `FUN_00b41270` |
| | +0x18, +0x1c | scene count, scene by index | `FUN_00b37940` |
| | +0x20, +0x24 | create/release triangle mesh | `FUN_00b37300`, `FUN_00b3a5a0` |
| | +0x2c, +0x30 | create/release height field | the call at `0x00b07cac`, `FUN_00b3a5a0` |
| | +0x3c, +0x40 | create (from a stream)/release CCD skeleton | `FUN_0095a010`, `FUN_0095a240`, `FUN_0095a4c0`, `FUN_0095a840`, `FUN_00b3a5a0` |
| | +0x48, +0x4c | create/release convex mesh | `FUN_00b04480` |
| | +0x54, +0x58 | create/release cloth mesh | `FUN_00a81720`, `FUN_00b3a5a0` |
| | +0x64, +0x68 | create/release soft-body mesh | `FUN_00b26be0`, `FUN_00b3a5a0` |
| | +0x7c | | `FUN_00ab9f00` |
| | +0x88 | `getFoundationSDK` | `FUN_00b1da80`, `FUN_00b37940` |
| `NxCookingInterface` | +0x00, +0x04 | `NxSetCookingParams`, `NxGetCookingParams` | `FUN_00b1da80`, `FUN_00b04140`, `FUN_00b31050` |
| | +0x0c, +0x10 | `NxInitCooking`, `NxCloseCooking` | `FUN_00b1da80`, `FUN_00b41220` |
| | +0x14 | `NxCookTriangleMesh(desc, stream)` | `FUN_00b04140`, `FUN_00b31050` |
| | +0x18 | `NxCookConvexMesh` | `FUN_00b04480` |
| | +0x1c | `NxCookClothMesh` | `FUN_00a81720` |
| | +0x20 | `NxCookSoftBodyMesh` | `FUN_00b26be0` |
| `NxExtension` (type 2) | +0x0c, +0x10 | allocator wrapper, post-create | `FUN_00b1da80` |
| | +0x14, +0x18, +0x1c | cook, create, release convex mesh | `FUN_00b10420`, `FUN_00b11220`, `FUN_00b320a0`, `FUN_00b3a5a0` |

The Linux build's PhysXExtensions sources include `ExtensionQuickLoad.cpp` and the RTTI name
`NxExtensionQuickLoad`, so type 2 is likely the quick-load extension.

## Scene and object surface: the Nxd layer

The exe statically links NVIDIA's 2.8 double-buffering layer (`..\..\src\NxdScene.cpp`,
`NxdActor.cpp`, `NxdJointShared.cpp`, code at `0x014c8000..0x014e0000`; it is also where most
`NxGetPhysicsSDKAllocator` calls are). UE3 creates either a plain or a double-buffered primary scene
(`Creating Double Buffered Primary PhysX Scene.`, `FUN_00b3a0a0`). The Nxd wrappers implement the Nx
interfaces themselves and forward to PhysXCore. The exe's MSVC RTTI therefore names every
interface the game drives:

- Scene and callbacks: `NxScene`, `NxUserNotify`, `NxUserContactReport`, `NxUserTriggerReport`,
  `NxUserContactModify`, `NxUserActorPairFiltering`.
- Rigid bodies: `NxActor`, `NxMaterial`; shapes `NxBoxShape`, `NxSphereShape`, `NxCapsuleShape`,
  `NxPlaneShape`, `NxConvexShape`, `NxTriangleMeshShape`, `NxHeightFieldShape`, `NxWheelShape`
  (with `NxTireFunctionDesc`).
- Joints: `NxD6Joint`, `NxFixedJoint`, `NxSphericalJoint`, `NxRevoluteJoint`, `NxDistanceJoint`,
  `NxPulleyJoint`; effector `NxSpringAndDamperEffector`.
- Deformables and particles: `NxCloth`, `NxSoftBody`, `NxFluid`, `NxFluidEmitter`.

The Linux build adds force fields (`NxForceField*`, kernels including tornado), `NxSweepCache`,
`NxSceneQuery` and the remaining joint types; whether the Windows exe calls those is a run-time
question.

Game features on top of this: rigid bodies (`ForceComplexRigidBodyCollisionPhysX`),
vehicles (wheel shapes), PhysX particle systems (`UPhysXParticleSystem`, `FPhysXParticleSet*`,
`FParticleMeshPhysXEmitterInstance` over `NxFluid`), cloth props (`Prop_Tarps_Px`, `Prop_Flags_Px`
meshes), and the `PhysXLevel` setting (0/1/2, `WillowEngine.ini`; read by `FUN_006949b0`,
`FUN_006954a0`, `FUN_006a4c00`).

## Run-time census

`BL2_NX_CENSUS=1` (`physics::NxCensus`) points every slot of every vtable PhysXCore, PhysXCooking and
PhysXExtensions construct (10,358 slots) at a counting thunk and logs the ones Borderlands2.exe
itself calls. Counting starts at the first scene creation, so `FUN_00b1da80`'s SDK and cooking calls
come before it.

2026-12-22, on the host CPU: boot, main menu, Continue into Windshear Waste's opening with Claptrap,
twice, Save and Quit each time. The exe called 73 slots. No fight, ragdoll, vehicle, cloth or fluid
was in the run, so the set grows with those scenes. The names come from the DLL (below); the log
line also gives the return addresses and the first call's arguments.

| PhysXCore vtable | Interface | Slots the exe called: calls |
|---|---|---|
| `0x29f9d0` | `NxPhysicsSDK` | setParameter +0x8: 20, createScene +0x10: 7, releaseScene +0x14: 7, createTriangleMesh +0x20: 39, releaseTriangleMesh +0x24: 38, createHeightField +0x2c: 188, releaseHeightField +0x30: 136 |
| `0x2a2ee8` | `NxScene` | setGravity +0x14: 3,827, createActor +0x1c: 960, releaseActor +0x20: 955, createJoint +0x24: 12, releaseJoint +0x28: 12, createMaterial +0x90: 32, createCompartment +0x98: 14, setActorPairFlags +0xa4: 12, getActorPairFlags +0xa8: 12, setActorGroupPairFlags +0xcc: 63, setFilterOps +0xdc: 7, setFilterBool +0xe0: 7, setFilterConstant0/1 +0xe4/+0xe8: 7, getMaterialFromIndex +0x140: 32, setTiming +0x148: 3,827, isWritable +0x230: 7, simulate +0x234: 3,827, fetchResults +0x23c: 3,827 |
| `0x29b0b0` | `NxActor` | getScene +0x4: 1,932, getGlobalPose +0x24: 15,840, getGlobalPosition +0x28: 7,840, getGlobalOrientationQuat +0x30: 7,840, moveGlobalPose +0x34: 8,000, setGroup +0x54: 32, isDynamic +0x74: 24,684, setMass +0xb4: 98, getMass +0xb8: 98, setMassSpaceInertiaTensor +0xbc: 98, getMassSpaceInertiaTensor +0xc0: 98, updateMassFromShapes +0xcc: 98, getLinearVelocity +0xe8: 15,680, getAngularVelocity +0xec: 15,680, isSleeping +0x140: 7,840, putToSleep +0x160: 98, raiseBodyFlag +0x164: 98, readBodyFlag +0x16c: 32,008 |
| `0x29ee30` | `NxMaterial` | getMaterialIndex +0x4, setDynamicFriction +0x14, setStaticFriction +0x1c, setRestitution +0x24, setDynamicFrictionV +0x2c, setStaticFrictionV +0x34, setDirOfAnisotropy +0x3c, setFlags +0x44, getFlags +0x48, setFrictionCombineMode +0x4c, setRestitutionCombineMode +0x54: 32 each |
| `0x29ccb8` | `NxD6Joint` | getBreakable +0x20: 12, getScene +0x60: 12 |
| `0x29bde4` | `NxConvexMesh` | getCount +0x8: 1,178, getFormat +0xc: 589, getBase +0x10: 1,178, getStride +0x14: 1,178, getReferenceCount +0x1c: 3,894 |
| `0x2a3f08` | `NxTriangleMesh` | getReferenceCount +0x40: 114 |
| `0x2a4ed4` | `NxCompartment` | getDeviceCode +0x4: 41, setTiming +0x18: 7,654 |
| PhysXExtensions `0x1a778` | `NxExtensionQuickLoad` | cookConvexMesh +0x14: 16, createConvexMesh +0x18: 1,305, releaseConvexMesh +0x1c: 1,304 |

Six more rows of the log (`0x290708`, `0x2918a8`, `0x292c40`, `0x296678`, and PhysXCooking `0x511a8`)
are PhysXCore's inner objects, reached by a tail jump from the slots above, so the return address is
still the exe's.

The frozen-axis flags are `0x7e` and the kinematic flag `0x80`: `raiseBodyFlag(0x7e)` is what UE3 does
to a dynamic actor queued for release, and the bones' update asks for `0x80` before it chooses
between `moveGlobalPose` and `setGlobalPose` (`FUN_00ac46e0`).

### Slot names

PhysXCore hands its own method name (`NpActor::setMass`) to each write-lock check, and its getters are
one or two instructions, so the DLL names its interfaces:
`python3 tools/nx_slots.py PhysXCore.dll --vtable 0x29b0b0` lists any vtable. Without `--vtable` it
lists every table; those of the `Np` classes are the interfaces the exe sees: `NxActor`, the shapes, the joints,
`NxCloth` `0x2a6000`, `NxSoftBody` `0x2a6f58`, `NxFluid` `0x2a82a8`, `NxFluidEmitter` `0x2a8760`.
UE3's own source order of calls agrees with every slot matched above.

## Effects on High

`PhysXLevel=2` in `WillowEngine.ini` is the menu's High. Retail PhysX accepts it with no NVIDIA GPU and
simulates on the CPU. On the host CPU in Claptrap's Place, every bullet that hits the ice throws a
burst of ice chips, and one cloth is created.

2026-12-22, census of a run with 7 shots, Save and Quit: beyond the scene and actor calls above, the
exe used these.

| Interface | Slots the exe called: calls |
|---|---|
| `NxScene` | createFluid +0x1fc: 2, releaseFluid +0x200: 2, createCloth +0x210: 1, releaseCloth +0x214: 1, createForceField +0x38: 13, releaseForceField +0x3c: 13, +0x48 and +0x4c (create and release, on `0x29da50`): 4 each |
| `NxFluid` `0x2a82a8` | addParticles +0x14: 15, +0x18 (no arguments, before release; meaning not read): 1, getScene +0xe8: 2 |
| `NxCloth` `0x2a6000` | its parameter setters once each; each frame +0x88 (four times), +0xe0, +0xe8, +0xf0, +0x100, +0x164 and +0x194 |

The names of createForceField, addParticles and getScene follow the 2.8 headers' order and the call's
shape; PhysXCore does not name those slots.

### The fluid's descriptor and buffers

The exe's fluid object (`FUN_00c51d90`) owns the buffers and fills an `NxFluidDesc` (`FUN_00c50020`)
from its `UPhysXParticleSystem` (at fluid +0x4c). Particles belong to PhysX and results come back
only through these buffers, so there is no per-particle call.

| Descriptor | Field | Source, or buffer |
|---|---|---|
| +0x40, +0x44 | maxParticles, numReserveParticles | system +0x44 plus +0x48, and +0x48 |
| +0x48, +0x4c, +0x50 | restParticlesPerMeter, restDensity, kernelRadiusMultiplier | +0x88 (inverse, scaled), +0x8c, +0x90 |
| +0x54, +0x58 | motionLimit and collisionDistance multipliers | +0x74 and +0x54, over +0x88 |
| +0x60, +0x64, +0x6c | stiffness, viscosity, damping | +0x94, +0x98, +0x78 |
| +0x74 | externalAcceleration | +0x7c |
| +0x90, +0x94, +0x98 | restitution, dynamic and static friction on static shapes | +0x58, +0x60, +0x68 |
| +0xa0, +0xa4, +0xa8 | the same on dynamic shapes | +0x5c, +0x64, +0x6c |
| +0xb4, +0xb8 | simulation method (1 SPH, 2 no interaction, 4 mixed), collision method (1 static, 2 dynamic) | +0x4d, +0x70 |
| +0xc0 | collision groups mask | +0x4c, +0x50 |
| +0xd4 | particles write data | count at fluid +0x28; 0x24-byte records at fluid +8: position +0, velocity +0xc, density +0x18, ID +0x1c; collision normals, 12 bytes each, at fluid +0x18 |
| +0x114, +0x124 | deleted and created IDs, 4 bytes each | counts at fluid +0x30 and +0x2c, lists at +0x20 and +0x1c |
| +0x134 | packet data | count at fluid +0x34, 0x24-byte records at +0x24 |
| +0x13c, +0x148 | flags, compartment | |

After addParticles the exe reads the created count and IDs at once (`FUN_00c522a0`), so a replacement
must fill those inside the call. They are also read as already
appended to the particles write data, at the old count. `removeAllParticles` is +0x18. `updateParticles`
(+0x44) takes the force mode, the count, then the arrays of forces, flags and IDs with their strides; the
exe deletes a particle with flag 1 (`0x00c3d5a0`).

The exe does not check what createForceField returns, so with effects on High the force field, its
include shape group (`0x29e04c`) and the linear kernel (`0x29da50`) must exist.

### Force fields

Read 2026-12-22 from the 13 fields of Windshear Waste, the exe and PhysXCore.

| `NxForceFieldDesc` | Field |
|---|---|
| +0x00, +0x30 | pose, actor it follows (null in all 13) |
| +0x34 | coordinates: 0 cartesian, 1 spherical, 2 cylindrical, 3 toroidal |
| +0x50, +0x54 | collision group, groups mask |
| +0x64 | kernel |
| +0x6c, +0x70, +0x74, +0x78 | how it acts on fluids, cloth, soft bodies, rigid bodies: 4 is not at all. The game always gives 2, 3, 3, 3 |
| +0x7c | flags, always `0x1e0` |

A shape for createShape (+0x04 of the group) has its type at +0x04 (the `NxShapeType` numbers), its pose in the
field's frame at +0x08 and its sizes at +0x40. The exe accepts null for the shape.

- **Linear kernel** (`0x10132700` evaluates it): the constant, plus the position matrix times (target minus
  position), plus the velocity matrix times (target minus velocity), plus noise, over 1 + the sum over the axes of
  (linear + quadratic · r) · r, with r the distance to the position target. The game's boxes use the constant only.
- **The game's own kernels** are guest objects whose third slot evaluates them. The radial one (vtable
  `0x017442e4`, `FUN_00b1ebb0`) pushes outwards by +0x0c inside the radius +0x10, less by +0x18 for each metre when
  the byte at +0x1c is set. Three more (`0x00b1ead0`, `0x00b1ecc0`, `0x00b1fce0`) are not read.
- **Units**: with the types and flags above the result is an acceleration on fluids, and is divided by the
  density on cloth and on bodies (`FUN_101362d0`).
- **Bodies**: a dynamic body, not a kinematic one, is pushed when its centre of mass is inside the field and one of
  its shapes passes the group and mask test; the push wakes it. `push_bodies` does the same on Jolt. The radial
  kernel's torque (+0x14) is not applied.

Each character carries two spheres of 0.4 m that push outwards with 200 m/s2 and are moved every frame: they kick
the ice chips lying about.

### The cloth interface

Read 2026-12-22 from the exe and PhysXCore. The game makes a cloth only once it comes into view
(`FUN_00b11dd0`), and each has a mesh cooked by the retail SDK.

| `NxClothDesc` | Field |
|---|---|
| +0x00, +0x04 | mesh, global pose |
| +0x34, +0x3c, +0x48 | thickness, density, hard stretch limitation |
| +0xa4 | mesh data: where results go |
| +0xfc, +0x128 | groups mask, collision group |
| +0x110 | valid bounds |
| +0x12c, +0x130, +0x138 | flags, user data, compartment |

`NxMeshData`, the buffers the game reads vertices from:

| Array | Pointer | Stride | Capacity | Count (pointer) |
|---|---|---|---|---|
| positions | +0x00 | +0x08 | +0x10 | +0x14 |
| normals | +0x04 | +0x0c | +0x10 | +0x14 |
| indices | +0x18 | +0x1c | +0x20 | +0x24 |
| parent indices | +0x28 | +0x2c | +0x30 | +0x34 |

+0x38 points at the dirty flags. The capacities leave room for the vertices tearing adds.

The cooked mesh (`NxClothMesh`, vtable `0x29fd00`) gives its contents through saveToDesc (+0x04):
vertices +0x00 with stride +0x08 and count +0x10, triangles +0x04 with stride +0x0c and count +0x14,
flags +0x18; indices are 32-bit.

| Exe function | What it does with a cloth |
|---|---|
| `FUN_00b09dd0` | wind, each frame: reads the velocities, adds to them, writes them back |
| `FUN_00b05c50` | moves the attached vertices, each frame |
| `FUN_00b10870` | attaches vertices to a ragdoll's bones |
| `FUN_00b05f60` | teleport: writes the positions |
| `0x00ac2d3e` | a bullet's raycast (+0xa8); the hit vertex is kept at component +0x524 |
| `FUN_00afcf80` | a bullet's impulse: addDirectedForceAtPos (+0x18c), then tearVertex (+0xa4) twice where the bone may tear |

The pennants in Claptrap's Place: 464 vertices with room for 592, 682 triangles, 4 held vertices,
flags `0x9070`, 0.1 m thick, tearing at 4.5 times their length.

### What the ice chips cost the original

2026-12-22, `BL2_HOST_CPU=1`, effects on High: PhysX runs 24.0 M user instructions a second standing
still. Nine shots at the ice in 20 s, three at a time, take it to a mean of 121 M and a peak of 172 M, 92 M
of the mean on one fluid thread. Most chips settle within a second; the settled ones stay and pile up from
shot to shot.

### Particles on the GPU

With `BL2_JOLT_PHYSICS=1` the scene's fluids are ours. `NxParticles` keeps which particles there are and
answers the game; `GpuSolver` moves them in Vulkan compute shaders (`src/physics/shaders`) through
Jolt's compute layer, on a thread of its own. The game gets the last step that has come back and never
waits for the GPU.

- **Level**: `LevelBricks` cuts the fixed shapes into 1 m cubes of triangles, each made when a particle
  comes near it. A particle in a cube the GPU does not have yet is held where it is.
- **Contact**: the path of each step is tested against the cube's triangles, then the particle keeps its
  radius from them. Restitution and friction are the descriptor's.
- **Rest**: when every particle lies still, no step is run.
- **Interacting fluids** (methods 1 and 4) push each other by their crowding, not by PhysX's own formula.
  No scene in the game has shown one yet.
- **Force fields** near a particle or a cloth are uploaded each step with their shapes (`fields.glsl`): linear ones,
  and the game's radial ones. Walking through settled ice chips kicks them apart, as in the original. A field
  pushing cloth has not been seen in the game.
- **Not done**: forces given to updateParticles are ignored.
- `gpu_solver_test` runs the solver against scenes with known answers.

The same nine shots, one run each on a machine shared with other work: all physics, rigid bodies included,
takes a mean of 14 M user instructions a second on the CPU. The process kept the GPU busy for 120 ms of
each second, and for 152 ms with the original, so the solver's own share is below what this
measurement can show. A step comes back 2.3 ms after it is handed over.

### Cloth on the GPU

`NxCloths` answers the game and keeps each cloth's topology, tears and normals on the CPU;
`GpuSolver` moves the vertices, in the same submission as the particles.

- Each cloth is one dispatch of one workgroup (`cloth_step.comp`), which cuts the step into parts of
  1/480 s. In each part the vertices move freely, the edges are pulled back to length, and the
  vertices are cleared from the level and from moving shapes, with friction. The edges are sorted
  into runs in which no vertex appears twice, so a run is solved in parallel.
- A dispatch for each of those passes took 1.5 to 1.9 ms a step for one cloth of 441 vertices; one
  workgroup takes 0.3 to 0.4 ms (`gpu_solver_test`, round trip less an empty step's 0.45 ms, RX 6700 XT).
- The game's wind is sent as the difference between the velocities it read and those it wrote, since
  the solver has moved on in between.
- An edge stretched past the tear factor splits its vertex. A cloth that lies still is not stepped.
- **Moving bodies**: spheres, capsules, boxes and hulls of dynamic actors near a cloth or a particle
  are uploaded each step and push both. Nothing pushes back on the body. Moving triangle meshes are
  left out.
- **Seen in the game**: the pennants hang and blow in the wind like the original's, and take bullets.
  Three banners tear when shot or walked through; they hang in the wrecked carriage at 20296 14401 6414
  (`place_player.py PID 20440 14545 6400 225` stands in front of the middle one), and `LUCENT_DEBUG=physics` logs
  where each tear is. **Shown only by `gpu_solver_test`**: a moving body against a particle.

Standing beside the pennants for 15 s, one run each, `BL2_HOST_CPU=1`: all physics takes 41 M user
instructions a second on the CPU, and retail PhysX 249 M.

## The Jolt replacement

`BL2_JOLT_PHYSICS=1` (`physics::NxModule`) keeps the retail SDK object, cooking and meshes and
replaces what `NxPhysicsSDK::createScene` returns: just before the exe makes its first scene
(`0x00b3a0a0`) the SDK's vtable slots `+0x10` and `+0x14` are pointed at host services. The SDK is
`*(0x01aae060)`. Everything in the scene is ours: a guest object is its vtable, the two words the
game keeps for itself and a spare one. A slot nothing implements ends the run naming the interface
and the offset.

- **Meshes** are read through the retail objects' own accessors, so no cooked format is parsed.
  `NxConvexMesh` and `NxTriangleMesh` share getCount `+0x8`, getBase `+0x10`, getStride `+0x14`, each
  taking (submesh, array) with array 0 the triangles and 1 the vertices. The game polls
  getReferenceCount before it releases a mesh, height fields included, and that count is the word at
  mesh `+0x4`, which our shapes raise and lower.
- **Height fields** (188 terrain patches in Windshear Waste) have 4-byte samples: height as i16,
  then a material for each of the cell's triangles, the first one's top bit choosing the diagonal.
  A hidden patch is one whose every sample carries the shape's hole material (2). The samples'
  materials, with the shape descriptor's high bits (`+0x10` past its own fields' start), are the
  ground's: the shape's own index is 0, the scene's default material, which has no friction.
- **Sleep**: every body asks for PhysX's energy test (body flag `0x800`, limit 0.2, both velocity
  limits -1 for the default). `NxWorld` lets a body sleep once its kinetic energy over its mass has
  stayed under the limit for 0.4 s, PhysX's sleep interval; Jolt then rests an island whose bodies
  all may. The energy's exact form is taken from the SDK's description, not from the DLL.
- `LUCENT_DEBUG=physics` logs each dynamic body's sleep and damping settings and, once a second, the
  speed of every body awake.
- **Collision filter**: each scene combines the two shapes' 128-bit masks with OR, OR and SWAP_AND
  and collides when any bit is left, so one side listing the other's channel is enough.
- **Joint drives**: when an enemy is hit the game reads a D6 joint's descriptor (saveToDesc, `+0x68`), switches the
  swing, twist and slerp drives on or off in it and loads it back (loadFromDesc, `+0x64`; `FUN_00af6640`).
- **Floats** come back in ST(0), which a host service cannot set on the host CPU, so a getter that
  returns one goes through a few bytes of guest code that load it from EAX.
- **Not simulated**, logged once when asked for: wheel shapes and soft bodies. [Fluids](#particles-on-the-gpu) and [cloth](#cloth-on-the-gpu) are, on the GPU. **Differs from PhysX**: soft angular limits are hard, a compartment steps with its scene
  (its bodies still ignore the other compartments' dynamic ones), anisotropic friction is not
  applied, contact forces are estimated before the solver runs.

### Cost against retail PhysX

2026-12-22, `BL2_HOST_CPU=1`, one build with and without `BL2_JOLT_PHYSICS=1`, millions of user
instructions a second over all threads:

| Scene in Windshear Waste | Retail PhysX | Jolt |
|---|---|---|
| Claptrap's Place, standing still, 10 s mean, one run each | 14.0 | 5.8 |
| First bullymong wave, busiest second, two runs each | 187 and 218 | 60 and 43 |

`perf record -c 200003 -e instructions:u` sampled the process. PhysX is the samples inside
PhysXCore's mapped range; Jolt is those in `JPH::` and `bl2::physics::` functions, our Nx layer
included. Limits:

- libc and unnamed code is left out of the Jolt figure; it was a fifth of the samples on Jolt's
  worker threads. Kernel time is left out of both.
- The fights are scripted but not identical: kills land at different times, so the busiest second is
  compared and not the mean.
- After a kill the cost stayed up for about 4 to 8 s on retail and 3 to 4 s on Jolt. If that is our
  ragdolls resting sooner, it is a possible visible difference from retail, not a saving. The bodies
  awake on retail were not counted, so it is unconfirmed.
- PhysX runs its solver on one thread (`guest-10ac` in these runs). Jolt spreads its share over the
  game thread and four workers.

## Why it is slow today

Forum reports say PhysX 2.8.4's CPU path runs the scene simulation on one thread; measure it in
Phase 2. Without an NVIDIA GPU (and always
under x86port, which has no CUDA), `PhysXLevel` 2 puts all fluid and cloth work on that thread.

## G3 options

The cut point for either option is the same boundary xmen2 used for Direct3D 8: the exports of
`PhysXLoader.dll` and `PhysXExtensions.dll`. A host module answers `NxCreatePhysicsSDK` with a guest
object whose vtable entries are native-call thunks into host code.

### A. Another engine behind the 2.8.4 API

Implement `NxPhysicsSDK`, `NxScene`, `NxActor`, shapes, joints, cooking and the deformable and
particle interfaces natively, over a modern multi-threaded CPU engine.

- **PhysX 5 (BSD-3, NVIDIA-Omniverse/PhysX)**: the direct descendant of 2.8. Skin width maps to
  contact offset, `NxD6Joint` to `PxD6Joint`, materials, filtering and sleeping use the same model,
  so rigid-body behaviour stays closest to the original. CPU simulation is multi-threaded. Its
  particles and deformables are GPU-only, so `NxFluid`, `NxCloth` and `NxSoftBody` need another
  owner (NvCloth for cloth, licence to verify; a native CPU particle solver for fluids).
- **Jolt (MIT)**: multi-threaded, has soft bodies (usable for cloth) and vehicles. Its contact,
  friction-combine and sleep models differ from 2.8, so feel will drift more and needs tuning.

Costs: the full vtable layout of every interface the census finds, and the 2.8 cooked-mesh format,
because UE3 packages carry pre-cooked convex and triangle data that `createConvexMesh` and
`createTriangleMesh` must read.

### B. Keep PhysX 2.8.4 and make it fast here

PhysX 2.8.4 is closed source; a native clone means reimplementing PhysXCore from disassembly, which
is not a realistic target. The practical form of B is to run NVIDIA's own `PhysXCore.dll` as guest
code under the x86port JIT (needed for G1 anyway) and add native overrides for its hot functions as
profiling finds them. Behaviour stays exact, but the guest simulation stays single-threaded, so the
gain is bounded by JIT quality and the share of time a few hot functions take.

### Decision

A, over **Jolt**. Matching the original's feel is not a goal; running well on any CPU is. Jolt is
MIT, multi-threaded, deterministic and portable to x86-64 and ARM64; PhysX 5's only advantage was
fidelity, and its particles and deformables need CUDA.

Changed 2026-12-22: the physics is to run on the GPU, which this decision had ruled out. What goes
there and how is [plan 0015](../plans/0015-physics-on-the-gpu.md).

Staged so each step has evidence:

1. Boot G1 with the game's own `PhysXCore.dll` under the JIT: the reference for what the scenes do.
2. Add a module-boundary owner that counts every call from the exe into the PhysX modules by
   interface and slot, and reports it at run end. That census is the exact surface A must cover.
3. Implement the native Nx surface over Jolt for the census set, scene by scene. Poses will not
   match PhysXCore; each scene is judged on behaviour (stacks rest, nothing tunnels, ragdolls
   settle, vehicles drive) and on step time against the guest PhysXCore.
4. Cloth and fluids last, on their own owners.
