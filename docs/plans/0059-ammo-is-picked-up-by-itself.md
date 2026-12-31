---
id: 0059
title: Ammo is picked up by itself
status: in-progress
created: 2026-12-30
---

# 0059 — Ammo is picked up by itself

Asked for 2026-12-30, for phones and tablets above all: ammo the player has room for comes without a button, out of opened boxes and
lockers too.

## What the game does

Loose ammo, health and money are taken by touch already. What lies in an opened box has no collision, so nothing touches it and it waits for
the button (bl2-decomp `docs/notes/look-input.md`).

## Built

`title::pickups_by_themselves` looks five times a second at the pickups near each player at this machine and asks the game to take
(`ServerPickupSpecific`, as the button does) each that

- is of the kind the game takes off the ground: ammo, health, money. Weapons, gear, shield boosters, Eridium and mission items stay;
- is not for sale in a machine;
- is of use to this player. In co-op the game itself takes ammo with everybody full, since each gets a share; here such ammo stays;
- lies within the reach of the use button, with only its own box before the player's eyes;
- has lain there for half a second, so the box is seen to open.

The row is AUTOMATIC PICKUP on the gameplay page, in effect at once. By touch it is on, where aiming at each box and pressing a small button is
the slow part. Elsewhere it is off: holding the button takes the whole box there, and the original's pace of looting stays until someone
chooses otherwise.

Only the game's own request to the host is used, so someone without the option plays as before, and the host shares ammo and money with the
others as it does for the button.

## Shown, 2026-12-31, two players in Bloodshot Stronghold

- A box's ammo of every kind there was room for went into the pools, and the other player got their share; grenades stayed with three of three.
- With everybody full all of it stayed, and once pistol ammo was short only that went.
- From behind the wall and beneath the floor nothing was in sight; before the box and to its side it was.
- Money in a locker stayed with the option off and while the menu was open, and was taken as the game went on after the row was set to On.
- A weapon in a cooler stayed.

Not seen in play: health in a box, a shop's shelf, and a guest over a network.
