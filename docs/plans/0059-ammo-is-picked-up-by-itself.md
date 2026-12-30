---
id: 0059
title: Ammo is picked up by itself
status: planned
created: 2026-12-30
---

# 0059 — Ammo is picked up by itself

Asked for 2026-12-30, for phones and tablets above all: ammo the player has room for comes without a button, out of opened boxes and
lockers too.

## What the game does (read in its scripts, not yet watched in play)

- A pickup whose definition says `bAutomaticallyPickup` gets a touch cylinder as wide as `PlayerInteractionDistance`
  (`UpdateTouchRadiusForAutomaticallyPickedUpInventory`). Walking into it runs `TouchedPickupable`, which takes it.
- What lies in a container is attached to it, and `AdjustPickupPhysicsAndCollisionForBeingAttached` switches its collision off. So nothing
  touches it, and it waits for the button.
- Holding the button takes everything of the kind that can be taken in bulk within `PickupRadius` of the thing looked at.
- `ServerPickupSpecific(pickup, ready)` takes one named pickup. The host does the taking, asks whether there is room, and
  shares with the other players what is shared (`CloneAndGiveToCoopPawns`).
- Something there is no room for is refused with a message on the screen, so the port has to ask first.

To read from the definitions in the running game: which of ammo, health, money and Eridium have `bAutomaticallyPickup`, and the two distances.

## Design

- A few times a second the port looks at the pickups near each player at this machine and calls `ServerPickupSpecific` for one that:
  - is used the moment it is taken (`bPlayerUseItemOnPickup`) and is ammo, health or money;
  - is of use now: `CanBeUsedBy` says yes, so nothing that is full;
  - may be taken (`Pickupable_IsEnabled`), costs nothing and belongs to no mission;
  - lies within the distance at which the game takes loose ammo, with nothing solid between it and the player's eyes. A closed box counts
    as solid.
- Weapons, shields, other gear and mission items stay with the button.
- Health and money belong with it: they come out of the same boxes, take no room in the backpack, and health obeys "not when full" like
  ammo. If the game already takes them loose by itself, they need it only in containers, as ammo does.
- A row in the game's own gameplay options, in effect at once.
- Default: on for touch play, where aiming at each box and pressing a small button is the slow part. Off elsewhere: a key press there takes
  the whole box at once, and the original's pace of looting stays until someone chooses otherwise.

## Playing together

- Only the game's own request to the host is used, so a host or guest without the option plays as before, and sharing is the host's.
- The port takes things only for a player it runs, only near them and in their sight; each is taken with the game's own animation and sound,
  so others see it go.
- Two players near one box: the host answers the first request, the second finds nothing, without a message.

## Order

1. Read the definitions and distances, and watch an opened box in play.
2. The taking, with its option.
3. Watch: a full player, a closed box, a box behind a wall, a shop, two players.
