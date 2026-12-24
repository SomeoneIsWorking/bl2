---
id: 0027
title: The game starts with its lowest video settings
status: resolved
symptom: ambient occlusion, bloom, lens flares, dynamic decals, depth of field and FXAA are off, anisotropic filtering is 0 and foliage is thin although the graphics card is fast; Launch.log says "detected compatibility level: Composite 0, CPU 0, GPU 0"
state_items: [S003, S020, S022]
tags: [graphics, settings]
created: 2026-12-23
updated: 2026-12-23
---

Found 2026-12-23 on the Fedora PC, when the player saw little difference between frames with and without the ink outlines: the
player's own profile and the test profiles all held the settings of the game's lowest quality level.

At its first start the game rates the processor and the graphics card from 0 to 5 and writes the video settings of that level
(`appDetectCompatibilityLevel`, `[AppCompatBucket1]` to `5` of `DefaultCompat.ini`). A card that is not in its list of 2012 is rated
by its memory, which the port reports as 0, so the rating is 0 and the lowest level is applied. The same card is rated 0 under Proton
too. In the port the processor is rated 0 as well: its measured time is about a thousand times too long. The settings stay for good:
later starts only log the rating.

## Fix

`title::first_quality_override` stands in for the rating and answers 5, the highest level, which any card that runs Vulkan passes (3 on a phone, plan 0028). A
profile whose `WillowEngine.ini` holds a graphics rating of 0 has the highest level applied once more at the next start; that start
writes the rating 5, so what the player changes afterwards stays. `BL2_RETAIL_QUALITY` keeps the game's own rating.

Shown on 2026-12-23 in Windshear Waste at 1920x1080: a profile rated 0 starts with bloom, ambient occlusion, depth of field, lens
flares, decals and FXAA on, 16x anisotropic filtering and full foliage; the player accepted the look from frames before and after.
Bloom turned off afterwards is still off at the next start, and nothing is written again. The frame rate on the host CPU engine is the
same at both levels, 54 to 55 fps.
