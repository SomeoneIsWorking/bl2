---
id: 0031
title: Touch controls do not show on the phone, and its frame turns black under a system overlay
status: investigating
symptom: on the Snapdragon phone (Adreno 722) no touch buttons are on the screen, though the same build shows them on the Kirin tablet; the game's picture goes black while Android draws over it, the volume bar for one
state_items: [S023]
tags: [android, graphics, touch]
created: 2026-12-24
updated: 2026-12-24
---

Reported 2026-12-24 by the player, on the first play by hand on the phone.

## No buttons

The controls ran: the app's memory held their layout, their 20 images, our gamepad and the last touch. Their draws used Direct3D 9's
fixed-function pipeline, which nothing else in the game uses, and the phone's driver fails to compile the shaders DXVK makes for it
(`Failed to compile pipeline: -13`, `FF VS`, `FF FS`). The draw is then dropped without an error to the caller.

Fix: `FramePainter` has a vertex and a pixel program of its own (shader model 3), as every draw of the game has. Shown with an
off-screen test of the painter on the phone's own GPU: before, no pixel changed; after, the plain and the textured squares have the
right colours. Why the driver refuses the fixed-function shaders is not known, and is DXVK's to answer if a game ever needs them.

## Black under an overlay

The game leaves alpha 0 in its finished frame. Android's surface offers inherited alpha only, and once something else is on the
screen the phone blends the app's picture by it. Fix: the painter writes alpha 1 over the whole frame before the controls; the
off-screen test reads it back as 255.

Left: the player's word that both are right on the phone.
