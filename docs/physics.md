# Physics

How the port replaces PhysX, what that costs, and why Jolt. What the game asks of PhysX, with the
interfaces, descriptors and buffers, is in the decomp:
[notes/physx.md](../external/bl2-decomp/docs/notes/physx.md) and
[config/layouts/physxcore.txt](../external/bl2-decomp/config/layouts/physxcore.txt).

## The Jolt replacement

The port runs the game's physics itself, on every platform (`physics::NxModule`); `BL2_RETAIL_PHYSICS=1` leaves it to the
game's PhysXCore. It keeps the retail SDK object, cooking and meshes and replaces what `NxPhysicsSDK::createScene` returns: just before the exe makes its first scene
(`0x00b3a0a0`) the SDK's vtable slots `+0x10` and `+0x14` are pointed at host services. The SDK is
`*(0x01aae060)`. Everything in the scene is ours: a guest object is its vtable, the two words the
game keeps for itself and a spare one. A slot nothing implements ends the run naming the interface
and the offset.

- **Meshes** are read through the retail objects' own accessors, so no cooked format is parsed. Our
  shapes raise and lower the reference count the game polls before it releases a mesh.
- **Sleep**: `NxWorld` lets a body sleep once its kinetic energy over its mass has stayed under the
  game's limit for 0.4 s, PhysX's sleep interval; Jolt then rests an island whose bodies all may. The
  energy's exact form is taken from the SDK's description, not from the DLL.
- `LUCENT_DEBUG=physics` logs each dynamic body's sleep and damping settings and, once a second, the
  speed of every body awake.
- **Floats** come back in ST(0), which a host service cannot set on the host CPU, so a getter that
  returns one goes through a few bytes of guest code that load it from EAX.
- **Wheels** (`NxWheels`): PhysXCore's own wheel, a ray, a spring and a tyre, [as read from it](../external/bl2-decomp/docs/notes/physx.md#the-wheel-shape),
  worked out before each step of Jolt's as pushes on the car.
- **Not simulated**, logged once when asked for: soft bodies. [Fluids](#particles-on-the-gpu) and [cloth](#cloth-on-the-gpu) are, on the GPU. **Differs from PhysX**: soft angular limits are hard, a compartment steps with its scene
  (its bodies still ignore the other compartments' dynamic ones), anisotropic friction is not
  applied, contact forces are estimated before the solver runs.

### Cost against retail PhysX

2026-12-22, `BL2_HOST_CPU=1`, one build with our physics and with the game's, millions of user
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

## Effects on High

### Particles on the GPU

The scene's fluids are ours. `NxParticles` keeps which particles there are and
answers the game; `GpuSolver` moves them in Vulkan compute shaders (`src/physics/shaders`) through
Jolt's compute layer, on a thread of its own. The game gets the last step that has come back and never
waits for the GPU.

- **Level**: `LevelBricks` cuts the fixed shapes into 1 m cubes of triangles, each made when a particle
  comes near it. A particle in a cube the GPU does not have yet is held where it is.
- **Contact**: the path of each step is tested against the cube's triangles, then the particle keeps its
  radius from them. Restitution and friction are the descriptor's, with a
  floor under the friction of loose pieces, which the game gives as little as 0.05.
- **Rest**: when every particle lies still, no step is run.
- **Interacting fluids** (methods 1 and 4) push each other by their crowding, not by PhysX's own formula.
  No scene in the game has shown one yet.
- **Force fields** near a particle or a cloth are uploaded each step with their shapes (`fields.glsl`): linear ones,
  and the game's radial ones. Walking through settled ice chips kicks them apart, as in the original. A field
  pushing cloth is shown by `gpu_solver_test`: in Windshear Waste the game's masks keep every field off its cloths. The radial kernel's torque is not applied to bodies.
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

### What the ice chips cost the original

2026-12-22, `BL2_HOST_CPU=1`, effects on High: PhysX runs 24.0 M user instructions a second standing
still. Nine shots at the ice in 20 s, three at a time, take it to a mean of 121 M and a peak of 172 M, 92 M
of the mean on one fluid thread. Most chips settle within a second; the settled ones stay and pile up from
shot to shot.

## Why it is slow today

Forum reports say PhysX 2.8.4's CPU path runs the scene simulation on one thread; measure it in
Phase 2. Without an NVIDIA GPU (and always
under x86port, which has no CUDA), `PhysXLevel` 2 puts all fluid and cloth work on that thread.

## Options for G3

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
there and how is [plan 0015](plans/0015-physics-on-the-gpu.md).

Staged so each step has evidence:

1. Boot G1 with the game's own `PhysXCore.dll` under the JIT: the reference for what the scenes do.
2. Add a module-boundary owner that counts every call from the exe into the PhysX modules by
   interface and slot, and reports it at run end. That census is the exact surface A must cover.
3. Implement the native Nx surface over Jolt for the census set, scene by scene. Poses will not
   match PhysXCore; each scene is judged on behaviour (stacks rest, nothing tunnels, ragdolls
   settle, vehicles drive) and on step time against the guest PhysXCore.
4. Cloth and fluids last, on their own owners.
