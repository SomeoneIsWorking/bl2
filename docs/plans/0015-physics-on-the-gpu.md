---
id: 0015
title: Physics on the GPU
status: in-progress
created: 2026-12-22
---

# 0015 - Physics on the GPU

Asked for 2026-12-22 (Fedora PC): the physics runs on the GPU. It does not have to behave exactly
like PhysX; it has to run well and look decent. Spreading the game's physics over the CPU's cores is
not wanted: others have already done that with good performance.

## Where things stand

`BL2_JOLT_PHYSICS=1` runs the game's rigid bodies and ragdolls over Jolt on the CPU
([how](../RE/physx.md#the-jolt-replacement)). Fluids, cloth, soft bodies and force fields are not
simulated. Those are the effects the original gives to an NVIDIA GPU through CUDA.

Jolt's rigid-body solver is CPU only, so that replacement is a stand-in, not the result. It gets no
further features; its Nx layer (scenes, actors, shapes, joints, meshes read from the retail SDK) is
what the GPU solver plugs into.

## Design (first proposal, nothing built)

- One solver in compute shaders, on any vendor's GPU, for everything the game's scenes simulate:
  fluid particles and cloth first, because the original gives them to the GPU, then debris, loose
  junk and ragdolls.
- PhysX 5 is ruled out: its GPU path needs CUDA. Jolt's compute layer (`Jolt/Compute`: Vulkan, Metal,
  Direct3D 12) is the first candidate to run the shaders. It is in the revision we pin and has not
  been tried here.
- The game reads poses, particles and cloth vertices back from memory. Reading the previous step's
  results avoids waiting for the GPU, at the cost of a frame of delay, which not having to match PhysX
  leaves room for.
- Static level geometry is uploaded once. Bodies the game moves itself are uploaded each step.

## Steps

1. Find what the game asks for with PhysX effects on High. Done for fluids, 2026-12-22
   ([interface](../RE/physx.md#effects-on-high)): a bullet on the ice in Claptrap's Place throws a
   burst of chips, so a test scene is one shot away. Cloth and force fields are counted, not read.
2. Fluid particles on the GPU, colliding with the level, drawn by the game.
3. Cloth.
4. Rigid bodies and ragdolls.

## Open

- Whether ragdolls and joints hold together with a frame of delay between the game and the solver.
- The GPU's share of a frame beside the renderer, to be measured from step 2 on.

## Done when

With PhysX effects set to High, a scene with fluid particles, one with cloth and a fight with ragdolls
run on an AMD GPU with no CUDA, their work shown on the GPU, their cost measured, and the frames judged by the user.
