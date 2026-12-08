---
id: 0007
title: Story cinematics can be skipped
status: planned
created: 2026-12-08
---

The user, 2026-12-08: "You can make the story cinematics skipable too".

A story cinematic (New Game's intro movie, and the others the story plays) ends on a key press and
the game continues from where the cinematic would have left it.

## Design

Not yet worked out. To find statically: how the game plays a story cinematic (a Bink movie through
`FullScreenMovie`, or a Matinee in the level), whether it already accepts a skip and from which
input, and what the game does when one ends, so a skip reaches the same state. Shares the
UnrealScript-call work of plan 0006 step 2 if the skip has to call into script.

## Progress

Nothing shown yet.
