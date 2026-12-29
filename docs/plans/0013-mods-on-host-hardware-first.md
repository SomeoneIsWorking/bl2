---
id: 0013
title: Prove the mods on host hardware before more emulation work
status: done
created: 2026-12-21
---

# 0013 — Prove the mods on host hardware before more emulation work

Asked for 2026-12-21 (Fedora PC): test the port's mods first in the retail game running on the
host's own CPU, without x86port's emulation: booting straight to the main menu (0006, S005, S007)
and faster physics in place of PhysX (S008, G3). Emulation stays the goal and resumes afterwards;
its work had stalled on problems such as movie playback (0003, 0011), and the mods are to be shown
working on real hardware before those emulation fixes continue.

## Design

- The retail `Borderlands2.exe` runs on the host CPU directly instead of on x86port's emulation,
  over the same layer the emulated build uses: the exe and its DLLs mapped and bound as S002 does,
  its imports answered by win32-guest's Win32, CRT and DirectX services (S003), Steam answered as
  S009 does. Only execution changes: guest code runs as host instructions, not through the JIT.
  No Proton or Wine.
- Each mod has one implementation, shared by both hosts: the same code that x86port's overrides
  call (`bl2::title::startup_without_press_start` on `UObject_RunFunction`
  `0x00592bd0`, the DLC install mode, the PhysX replacement on Jolt) is reached here through hooks
  on the same addresses in the natively running exe. No second copy for the host route.
- Boot to menu: `-nostartupmovies` and `BeginStartupProcess()` called once the title screen raises
  `extBeginWait`, as on x86port.
- Physics: the game's PhysX 2.8.4 (`PhysXCore`, `PhysXCooking` loaded through `PhysXLoader`) is
  replaced by the Jolt-backed implementation of the `Nx` API the game calls, measured against
  retail PhysX on the same scenes.

## Progress

- 2026-12-22, boot to menu: `BL2_HOST_CPU=1` runs the game's code on the host processor
  (win32-guest's `Execution::kHostCpu`, f7b840a). Hidden, with no key pressed, the retail game reaches
  the main menu, Options and the Quit dialog draw, and Quit ends with the run-end report:
  `UObject_RunFunction`'s override, the same code the JIT calls, ran 64,364 times. The menu
  presented 231 frames in 5.0 s with the machine at load 35. The JIT boot on the same build still
  reaches the menu and quits. Not yet judged on screen by the user.
- 2026-12-22, a level: New Game plays its intro movie at speed, two Escapes a second apart end it,
  Class Select opens, and Windshear Waste runs (270 frames in 8.0 s at load 25). Save and Quit
  writes the save and Continue returns to the level.
- Physics: the census of the exe's PhysX calls runs ([PhysX](../../external/bl2-decomp/docs/notes/physx.md#run-time-census)): 73
  slots from boot to the first level, each named from PhysXCore's own method strings.
- 2026-12-22, physics over Jolt: our physics (since 2026-12-26 the default, `BL2_RETAIL_PHYSICS=1` turns it off) replaces every scene the game makes
  ([how](../physics.md#the-jolt-replacement)). On the host CPU the retail game reaches the main menu,
  continues into Windshear Waste, and the player walks the glacier to Claptrap's Place, where the
  Knuckle Dragger scene plays, the "My First Gun" cabinet opens and its junk flies out and falls.
  25,913 steps cost 1.392 s, 0.054 ms each with at most 14 bodies awake.
- 2026-12-22, the first fight over Jolt, host CPU: the mouse fires, aims and clicks (win32-guest
  10b1899 posts its button messages), monglets die into 24-body ragdolls that rest within about a
  second, and the player's own ragdoll and respawn run. 19,095 steps, 0.116 ms each, at most 41
  bodies awake, 48 rests over 59 bodies. The JIT engine loads the level with Jolt and returns to
  the menu, at about 7 fps on a loaded machine; its quit was not seen through. Not shown yet:
  vehicles.
- 2026-12-22, cost against retail PhysX, host CPU, same route and scripted play
  ([numbers](../physics.md#cost-against-retail-physx)): Jolt takes under half of PhysX's
  instructions standing still and a fifth to a third in the busiest second of ragdolls. PhysX
  itself peaks at 4% and 10% of what the game executes in its two runs, so no frame-rate gain is
  claimed.
- 2026-12-22, closed on that fight. The evidence is one wave with a few ragdolls at once, two runs
  each, and the bodies awake on retail were not counted. Vehicles, cloth, fluids and a heavier scene
  stay open under S008. Physics on the CPU turned out not to be what is wanted, so the replacement
  continues on the GPU as [0015](0015-physics-on-the-gpu.md).

## Done when

On the host, the game reaches a working main menu with no logo, press-start or attract movie, and
a physics-heavy scene runs with the replacement, its cost compared with retail PhysX in the same
run conditions. Then work returns to x86port (S004) with the mods already proven.
