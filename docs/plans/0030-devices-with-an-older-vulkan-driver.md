---
id: 0030
title: Android devices with an older Vulkan driver
status: in-progress
created: 2026-12-24
---

# 0030 - Android devices with an older Vulkan driver

Raised 2026-12-24: the game is to be tested on the tablet too, a Huawei BKY-W09 (Kirin, Maleoon 910, Android 12).

## What stood in the way

Its driver is Vulkan 1.2 and lacks much of what current DXVK requires: dynamic rendering, maintenance4 to 6, robustness2, shader
demote, `shaderInt64`, `dualSrcBlend`, BC textures, several viewports.

## Design

One DXVK for every device: our fork of the current version (`SomeoneIsWorking/dxvk`, made for the wine-android project), which has a
fallback for each missing feature and chooses it from what the driver reports. The port links it on Linux and on Android. An
older DXVK line as a second renderer is not needed.

## Progress

2026-12-24: the port links the fork (`72778a73`), and the game runs on the tablet: main menu and Windshear Waste with the right picture,
about 35 fps in the level at 1036x480. The limit is the game's render thread, as on the phone; the tablet runs its fast cores at
1.65 to 1.85 GHz of a possible 2.15 to 2.49. It takes 3.2 GB of memory there against 1.5 on the phone; that BC textures are held
decoded is the likely reason, not checked.

On Linux the level costs the same as with DXVK 3.1.1: 66 million instructions of game and DXVK code a frame either way.

Left: the settings and resolution a tablet starts with, a long session, the memory.
