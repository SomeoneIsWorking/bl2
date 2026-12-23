---
id: 0018
title: The right stick keeps up with enemies while a scope is up
status: in-progress
created: 2026-12-23
---

# 0018 - Scoped aiming with the stick

Asked for 2026-12-23: with a sniper's scope up the right stick aims too slowly at any sensitivity setting, too slowly
to follow most enemies.

## Why it is slow

Zoomed, the game uses another law for the stick ([look input](../../external/bl2-decomp/docs/notes/look-input.md)): a
lower rate, no view acceleration, and the zoom on top. A stick held at the edge turns at a fifth of
the hip's speed against what is on the screen. The sensitivity setting multiplies both, so it cannot close
the gap.

## Design

`title::scoped_stick_override`: zoomed, the hip's own law runs, scaled by the zoom, so a target crosses the
screen at one speed scoped or not. Small stick movements stay as fine as the zoom makes them, View
Acceleration and the sensitivity settings count as they do from the hip, and the mouse keeps the game's scale. On by default;
`BL2_RETAIL_SCOPED_STICK=1` gives the game's own rate.

The game's own controller page has a SCOPE SENSITIVITY slider under SENSITIVITY Y, 1 to 10
(`title::controller_options`). It scales the zoomed rate alone: 5 is the rate above, 10 twice it. It applies at once
and is kept in the port's `settings.json`.

Known limit: while buttons are being swapped the page puts its cursor on row 7, a wrong row in retail too
([options menu](../../external/bl2-decomp/docs/notes/options-menu.md)); with the slider that row is Aim Assist.

## Progress

2026-12-23, down the pistol's sights (field of view about 0.65 of the hip's), the control channel's virtual gamepad
holding the stick, degrees a second:

| stick | hip | zoomed, retail | zoomed, mod | zoomed, mod, on the JIT |
|---|---|---|---|---|
| at the edge | 531 to 575 | 77 | 379 | 383 |
| 60 % | 71 to 72 | 38 | 46 | 48 |

The slider, moved from the pause menu (JIT, stick at the edge, the same sights): 751 at 10, 383 at 5.

Down a level 30 Dahl sniper rifle's scope (18.85 of the hip's 70 degrees), JIT, slider at 5:

| stick | hip | scoped, retail | scoped, mod |
|---|---|---|---|
| at the edge | 578 to 591 | 24 | 149 |
| 60 % | 71 to 72 | 12 | 18 |

The mod now also undoes the slowdown `PlayerInput` puts on a narrow view after the look axes; without that the same
scope turned at 123. The pistol figures above are from before that.

Left: the user's own hands on it.
