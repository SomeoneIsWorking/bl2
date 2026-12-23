---
id: 0021
title: A setting for players who do not enjoy Claptrap
status: done
created: 2026-12-23
---

# 0021 - "I don't think Claptrap is funny"

Asked for 2026-12-23, half as a joke and half in earnest: Claptrap's parts put the player off the game, and a setting with
that name should deal with them.

**I DON'T THINK CLAPTRAP IS FUNNY**, Off by default, is on the game's own Gameplay options page under Censor Gore. On:

- each of his lines ends as it starts, by [plan 0020](0020-skippable-in-engine-scenes.md)'s way, so what waits for the end
  of the line comes at once. He is known by his name tag, so his voice over the ECHO counts too;
- he goes at twice his pace (`Pawn.MovementSpeedModifier`). He still stops where the player has to come near;
- everyone else, and the speed of the game, stay as they are.

The choice is in the port's `settings.json` and takes effect at once, in a level too. `BL2_RETAIL_SCENES=1` takes the row and
its effect away.

The row is added as the page fills (`title::option_rows`), and its change is caught in the list's own
`OnSpinnerValueChange`, because the page ignores a row that is no setting of the game's.

## Progress

2026-12-23, done, on the host CPU engine in Windshear Waste with no key held: from the door to his house 12 s for 19, his
speech there about 7 s for 27, and "My First Gun" is given. Remembered over a restart; switched off from the pause menu his
pace is the game's again. His one camera scene is Knuckle Dragger's introduction, which stays and which a key skips. Not
tried: later missions, co-op, his parts in the DLCs.
