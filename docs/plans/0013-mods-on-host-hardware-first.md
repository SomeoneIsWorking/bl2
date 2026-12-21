---
id: 0013
title: Prove the mods on host hardware before more emulation work
status: planned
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
  call (`bl2::title::startup_without_press_start_override` on `UObject::ProcessEvent`
  `0x00592bd0`, the DLC install mode, the PhysX replacement on Jolt) is reached here through hooks
  on the same addresses in the natively running exe. No second copy for the host route.
- Boot to menu: `-nostartupmovies` and `BeginStartupProcess()` called once the title screen raises
  `extBeginWait`, as on x86port.
- Physics: the game's PhysX 2.8.4 (`PhysXCore`, `PhysXCooking` loaded through `PhysXLoader`) is
  replaced by the Jolt-backed implementation of the `Nx` API the game calls, measured against
  retail PhysX on the same scenes.

## Done when

On the host, the game reaches a working main menu with no logo, press-start or attract movie, and
a physics-heavy scene runs with the replacement, its cost compared with retail PhysX in the same
run conditions. Then work returns to x86port (S004) with the mods already proven.
