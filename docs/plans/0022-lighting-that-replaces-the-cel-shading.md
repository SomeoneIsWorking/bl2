---
id: 0022
title: Better lighting and less cel shading
status: in-progress
created: 2026-12-23
---

# 0022 - Better lighting, less cel shading

Raised 2026-12-23 as a maybe: the original leans on its ink outlines and drawn-on shading to cover low-resolution textures.
With high-resolution textures it need not, so the picture could have better lighting and lighter outlines, closer to how
Borderlands 4 looks.

## What is to be found out first

- Which passes draw the look: the outline is likely a post-process over depth and normals; the hatching is likely painted into
  the textures themselves, and no pass can take that out.
- What the renderer has at hand per frame for new lighting: depth, normals, the sun's direction, the baked light maps.
- What the game's own Ultra HD texture pack, the one the player uses, still has painted in. The port loads it.

## Order

1. Outline strength as a setting, down to none: the smallest step that shows the direction.
2. Ambient occlusion and contact shadows from depth, then the sun's shadows, bloom and tone mapping.
3. Material response (roughness, highlights) guessed from the textures: the largest step and the least certain.

Each is an option, compared in still pictures of the same place for the player to judge before the next is begun.

## Progress

2026-12-23, step 1: an Outlines slider on the Video options page, 10 (the default, the game's own) to 0 (none), at once and kept
(`title::outline_strength_override`). The outline is the engine's edge-detection post-process, and the slider scales its four filter
coefficients. Seen in Windshear Waste at 10, 6, 3 and 0: at 0 no line is left around things, and the black scratches and
seams that stay are painted into the textures.

The player's judgement: hardly any difference between the four, so the outline is a small part of the drawn look. The default stays at
10 and step 2, the lighting, is what has to change the picture. The 10 and 6 frames were also taken before the weapon's sharp textures
had streamed in: comparison frames wait until the textures are in, and are taken from the same moment.
