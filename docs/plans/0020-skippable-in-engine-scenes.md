---
id: 0020
title: In-engine scenes can be skipped
status: done
created: 2026-12-23
---

# 0020 - Skipping the scenes the engine draws

Asked for 2026-12-23: a way to skip scenes, character introductions first, and if it can be done the ones that make the
player wait for Claptrap. The Bink movies are [0007](0007-skippable-story-cinematics.md).

## Step 1: scenes that hold the camera

An introduction is a [camera scene](../../external/bl2-decomp/docs/notes/scenes.md) with the player's controls off.
`title::skippable_scenes`:

- Escape, Space, or the gamepad's A, Back or Start ends the one that is on, from half a second into it. The game does not
  see that press, so it opens no menu and makes no jump. Without such a scene the keys are the game's.
- The scene takes the rest of its length in one step of the engine's own, so its events still happen in order and the
  mission goes on. Voices already speaking go on too.
- A scene that does not end at the first press never takes a second one, so the pause menu stays in reach.
- `BL2_RETAIL_SCENES=1` leaves them as the game has them.

It covers every such scene, the DLCs' cutscenes included. Known limit: only the two below have been skipped so far; a longer
one that the level times by other means could come out of step, Roland's death (55 s) and the DLCs' chained cutscenes
being the ones to try first.

## Step 2: waiting for Claptrap

He walks, talks and opens doors as a character in the level, with the player free to move: there is no scene to end. What
holds the player up is mostly his speech, since the level's next step hangs on the
[end of the line](../../external/bl2-decomp/docs/notes/scenes.md#speech-and-waiting-for-claptrap).
`title::skippable_speech`:

- while Backspace, or both of the gamepad's sticks pressed in, is held, every line being spoken is cut short, whoever
  speaks. Only its sound is stopped; the game takes that as the line's end and does what follows it.
- The game sees these keys too: Backspace does nothing in it, the sticks sprint and melee.
- `BL2_RETAIL_SCENES=1` turns this off as well.

His walk stays at the game's pace. Running the whole game faster would shorten it, but the player and the enemies would
run faster too, so it is left out.

## Progress

2026-12-23, step 1 done:

| scene | engine | key | pressed at | view back after |
|---|---|---|---|---|
| Claptrap with Knuckle Dragger, 12 s | host CPU | Space | 2.5 s | 0.19 s |
| the same | JIT | gamepad A | 2.6 s | 0.57 s, on a loaded machine |
| Knuckle Dragger's introduction, 10.4 s, started from the console | host CPU | Escape | 3.6 s | 0.16 s |

After Claptrap's scene the mission goes on: the cabinet opens, the gun is collected and the next mission starts. Outside a
scene Space and A jump, and Escape and Start open the pause menu. Not tried: a co-op game, where the host's scene is not the
guest's to end.

2026-12-23, step 2 done. In Windshear Waste, from the player reaching Claptrap's house to the scene there:

| engine | held | seconds |
|---|---|---|
| host CPU | nothing | about 27, taken with the world's time at 4, which leaves the voices alone |
| host CPU | Backspace | 8 |
| JIT | both sticks | 9 |

Each cut line is followed by the next as usual, the scene starts by itself and "My First Gun" is given; letting go stops the
cutting. While he waits for the player the keys only cut his reminders. Missions past that one have not been played with
it; the first to doubt is one where something moves in time with a line rather than after it.
