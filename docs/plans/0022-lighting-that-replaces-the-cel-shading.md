---
id: 0022
title: Better lighting and less cel shading
status: planned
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
- Which high-resolution textures the player uses, and how they reach the game.

## Order

1. Outline strength as a setting, down to none: the smallest step that shows the direction.
2. Ambient occlusion and contact shadows from depth, then the sun's shadows, bloom and tone mapping.
3. Material response (roughness, highlights) guessed from the textures: the largest step and the least certain.

Each is an option, compared in still pictures of the same place for the player to judge before the next is begun.
