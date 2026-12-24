---
id: 0030
title: Android devices with an older Vulkan driver
status: planned
created: 2026-12-24
---

# 0030 - Android devices with an older Vulkan driver

Raised 2026-12-24: the game is to be tested on the tablet too, a Huawei BKY-W09 (Kirin, Maleoon 910, Android 12).

## What stands in the way

Read from the driver's own feature list and DXVK's sources; nothing has been run there yet.

- The driver is Vulkan 1.2. DXVK 3.1.1, which the port renders through, requires 1.3 and refuses it: dynamic rendering,
  maintenance4 to 6, robustness2, shader demote, `shaderInt64`, `dualSrcBlend` and more are absent.
- DXVK 1.10.3 requires Vulkan 1.1. Of what its Direct3D 9 device asks for, the tablet lacks two features:
  `textureCompressionBC` and `multiViewport`.
- The CPU has no FEAT_AFP, so SSE loops keep the NaN checks there.

## Design

1. DXVK's 1.10 line as a second renderer, chosen when the driver is below what 3.x requires. It draws with one viewport.
2. The game's BC1, BC3 and BC5 textures decoded as they are uploaded, to a format the driver samples. ASTC and ETC2 are both
   there; uncompressed RGBA8 is the first step, at four to eight times the memory.
3. Then the level, measured there as on the phone (plan 0028).
