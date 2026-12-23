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
([how](../physics.md#the-jolt-replacement)). Fluid particles run
[on the GPU](../physics.md#particles-on-the-gpu), on any vendor's, and so does
[cloth](../physics.md#cloth-on-the-gpu). Soft bodies are not simulated.

Rigid bodies and ragdolls stay in Jolt on the CPU, decided 2026-12-22 (the user left the choice open).
The original divides the work the same way: its GPU gets the particles and cloth. In a quiet level with at
most 42 bodies awake they cost 0.045 ms a step; in the first bullymong wave, with up to 187 awake, 0.19 to
0.27 ms (two runs, machine load 19 to 28). A round trip to the GPU takes about 1.6 ms. One of those runs had a
single frame of 421 ms in the physics, cause not found; the other's longest was 15.6 ms.

## Design

- One solver in compute shaders, on any vendor's GPU, for what the original gives to the GPU: fluid
  particles and cloth, pushed by the bodies and force fields around them.
- PhysX 5 is ruled out: its GPU path needs CUDA. Jolt's compute layer (`Jolt/Compute`) runs the shaders,
  through Vulkan.
- The game reads poses, particles and cloth vertices back from memory. Reading the previous step's
  results avoids waiting for the GPU, at the cost of a frame of delay, which not having to match PhysX
  leaves room for.
- Static level geometry is uploaded where particles go, as they get there. Bodies the game moves itself are uploaded each step.

## Steps

1. Find what the game asks for with PhysX effects on High. Done for fluids, 2026-12-22
   ([interface](../../external/bl2-decomp/docs/notes/physx.md#effects-on-high)): a bullet on the ice in Claptrap's Place throws a
   burst of chips, so a test scene is one shot away. Cloth is read too
   ([interface](../../external/bl2-decomp/docs/notes/physx.md#the-cloth-interface)); force fields as well
   ([interface](../../external/bl2-decomp/docs/notes/physx.md#force-fields)).
2. Fluid particles on the GPU, colliding with the level, drawn by the game. Done 2026-12-22: the ice chips in
   Claptrap's Place, beside the original's, on an RX 6700 XT, at an eighth of the original's CPU work; and
   blood, whose particles act on each other, in the first bullymong fight: it runs over the snow, pools
   and parts around stones. Moving bodies push particles, shown by the solver's test only.
3. Cloth. Done 2026-12-22: the pennants in Claptrap's Place, beside the original's, hang, blow in the wind
   and take bullets, at a sixth of the original's CPU work, and on the JIT engine too. The three banners in the
   wrecked carriage by the first fight (tear factor 1.5) split where they are shot and hang by the strips, and
   the character pushes them ahead when walking through, tearing them (107 tears in one run).
4. Force fields pushing particles and cloth. Shown for particles 2026-12-22: the fields at a character's feet kick
   the ice chips it walks through. They push rigid bodies too, as the original's do, but none was
   pushed in the fight: the masks of the fields at the feet leave those bodies out. For cloth, `gpu_solver_test`
   shows a field pushing it (2026-12-23). The game cannot show it in Windshear Waste: the masks of its ten
   cloths and of the fields leave each other out, even with the character inside a banner. Left: a field
   pushing a rigid body, seen in the game. The packages place such fields in two later levels (read 2026-12-23): in Three Horns
   (`Ice_P`) a radial one for cloth only, 24 m in radius at -35811 45849 881, which the bridge's explosion switches on
   ("PhysX Bridge Boom") beside two banners; in Sawtooth Cauldron (`CraterLake_P`) a box for loose bodies
   only, always on, over a conveyor belt at 24051 25713 10065. Both levels run over Jolt with their cloths. The port logs the
   first one's sphere as 4 m, not 24 m: to be explained first.

## Open

- What the one 421 ms frame in a fight was. A later fight's longest was 125 ms, a walk to the same place 2.3 ms.
  `LUCENT_DEBUG=physics` now names every frame over 20 ms, and every frame that spends over 4 ms building shapes.
  The machine's paging is the likely cause: a level load's 933 shapes took 76 to 113 ms with memory free and 0.7 to
  1.7 s with 12 GB in swap, where most of the slow ones were under 1 ms of CPU and the rest major page faults.
- The GPU's share of a frame beside the renderer, to be measured from step 2 on.

## Done when

With PhysX effects set to High, a scene with fluid particles, one with cloth and a fight with ragdolls (on the CPU)
run on an AMD GPU with no CUDA, the particles' and cloth's work shown on the GPU, their cost measured, and the frames judged by the user.
