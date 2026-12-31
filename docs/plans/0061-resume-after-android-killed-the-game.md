---
id: 0061
title: A game Android killed resumes where it was
status: planned
created: 2026-12-31
---

# 0061 — A game Android killed resumes where it was

Asked for 2026-12-31, for every port on phones and tablets: when Android has ended the game in the background, opening it again goes on where the
player left it, as if it had only been away.

## What can be kept

Not the whole state. The game's memory is about 2 GB, and with it go what the graphics driver, the sound engine and the port's own threads
hold, which no file brings back. Android gives no notice of the kill, so everything has to be on disk before the call that reports the
leave returns, and that is far too much for it.

The nearest is to start straight into the same region and put the player back. The character is saved on leaving already
([0040](../issues/0040-closing-from-outside-loses-progress.md)): level, missions, what they carry, money. Beside that save, never in it:

- the region, the place in it and where the player looks, on foot or in a car;
- health, shield, what is loaded in each weapon, and the weapon in hand;
- which character it is, so that no menu comes in between;
- the build that wrote it. One that cannot be read is dropped, and the game starts as usual.

It is a file of its own, written anew and renamed over the old one, and quitting from the game's menu removes it.

## What is lost

- Enemies stand where the region begins with them, also those already beaten, and what lay on the ground is gone.
- Chests, doors and machines are as after coming into the region anew.
- A scene or a line of dialogue does not go on, nor what has a time limit: a skill in use, a fight for one's life, an arena's round.
- Co-op: the session. The player goes on alone.

A place that enemies stand at after the reload may be a bad one to come back to. To be tried: the player's own place, or the nearest station
when something is close.

## Next

1. What the character's save brings back by itself, tried by killing the game in the middle of a region.
2. The file, and the start past the menu into the region ([0053](0053-two-players-in-different-regions.md) starts players at a place too).
3. The check on a device: leave with Home, `adb shell am kill` the app, open it from the launcher. Several times, with a picture after each.
4. In the same check: sound stops at once on leaving, with what is already in the device's buffer, and comes back on return.
