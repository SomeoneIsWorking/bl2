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

Slots called through the three globals, from every function that reads them. Names follow the 2.8
interface order and agree with each call's arguments and context; confirm against the 2.8.4
headers or the run-time census before relying on a name.

| Interface | Slot | Name | Callers |
|---|---|---|---|
| `NxPhysicsSDK` | +0x08 | `setParameter(NxParameter, NxReal)` | `FUN_00b1da80`, `FUN_00b37940` (debug flags), `FUN_0088f7c0`, `FUN_008969c0` |
| | +0x0c | `getParameter(NxParameter)` | `FUN_00b37940`, `FUN_00c34420`, `FUN_00c51d90` (param `0x4e`) |
| | +0x10 | `createScene(desc)` | `FUN_00b3a0a0` (`Creating Primary PhysX Scene.`) |
| | +0x14 | `releaseScene` | `FUN_00b41270` |
| | +0x18, +0x1c | scene count, scene by index | `FUN_00b37940` |
| | +0x20, +0x24 | create/release triangle mesh | `FUN_00b37300`, `FUN_00b3a5a0` |
| | +0x30 | release (height field) | `FUN_00b3a5a0` |
| | +0x3c, +0x40 | create/release convex mesh | `FUN_0095a010`, `FUN_0095a240`, `FUN_0095a4c0`, `FUN_0095a840`, `FUN_00b3a5a0` |
| | +0x48, +0x4c | | `FUN_00b04480` |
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
| | +0x14, +0x18, +0x1c | | `FUN_00b10420`, `FUN_00b11220`, `FUN_00b320a0`, `FUN_00b3a5a0` |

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
was in the run, so the set grows with those scenes. Names are not assigned yet: these are offsets
in PhysXCore's own vtables, to be matched to interfaces from each caller's use (the log line gives the
return addresses and the first call's arguments).

| Module, vtable RVA | Slots called (byte offset: calls) |
|---|---|
| PhysXCore `0x29b0b0` | +0x4: 1,932, +0x24: 15,840, +0x28: 7,840, +0x30: 7,840, +0x34: 8,000, +0x54: 32, +0x74: 24,684, +0xb4: 98, +0xb8: 98, +0xbc: 98, +0xc0: 98, +0xcc: 98, +0xe8: 15,680, +0xec: 15,680, +0x140: 7,840, +0x160: 98, +0x164: 98, +0x16c: 32,008 |
| PhysXCore `0x2a2ee8` | +0x14: 3,827, +0x1c: 960, +0x20: 955, +0x24: 12, +0x28: 12, +0x90: 32, +0x98: 14, +0xa4: 12, +0xa8: 12, +0xcc: 63, +0xdc: 7, +0xe0: 7, +0xe4: 7, +0xe8: 7, +0x140: 32, +0x148: 3,827, +0x230: 7, +0x234: 3,827, +0x23c: 3,827 |
| PhysXCore `0x29bde4` | +0x8: 1,178, +0xc: 589, +0x10: 1,178, +0x14: 1,178, +0x1c: 3,894 |
| PhysXCore `0x290708` | +0x38: 7,840 |
| PhysXCore `0x2a4ed4` | +0x4: 41, +0x18: 7,654 |
| PhysXExtensions `0x1a778` | +0x14: 16, +0x18: 1,305, +0x1c: 1,304 |
| PhysXCore `0x296678` | +0x4: 1,932 |
| PhysXCore `0x29f9d0` | +0x8: 20, +0x10: 7, +0x14: 7, +0x20: 39, +0x24: 38, +0x2c: 188, +0x30: 136 |
| PhysXCore `0x29ee30` | +0x4: 32, +0x14: 32, +0x1c: 32, +0x24: 32, +0x2c: 32, +0x34: 32, +0x3c: 32, +0x44: 32, +0x48: 32, +0x4c: 32, +0x54: 32 |
| PhysXCore `0x2a3f08` | +0x40: 114 |
| PhysXCore `0x292c40` | +0x40: 32 |
| PhysXCore `0x29ccb8` | +0x20: 12, +0x60: 12 |
| PhysXCore `0x2918a8` | +0x4c: 12 |
| PhysXCooking `0x511a8` | +0x58: 1 |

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
fidelity, and its particles and deformables need CUDA. Simulation stays on the CPU: BL2's load is
rigid bodies, ragdolls and debris, the GPU is already the renderer's, and a GPU step adds a
round trip per frame. `NxFluid` particles get their own CPU solver, the one part that could later
move to a compute shader if profiling asks for it; `NxCloth` maps to Jolt soft bodies.

Staged so each step has evidence:

1. Boot G1 with the game's own `PhysXCore.dll` under the JIT: the reference for what the scenes do.
2. Add a module-boundary owner that counts every call from the exe into the PhysX modules by
   interface and slot, and reports it at run end. That census is the exact surface A must cover.
3. Implement the native Nx surface over Jolt for the census set, scene by scene. Poses will not
   match PhysXCore; each scene is judged on behaviour (stacks rest, nothing tunnels, ragdolls
   settle, vehicles drive) and on step time against the guest PhysXCore.
4. Cloth and fluids last, on their own owners.
