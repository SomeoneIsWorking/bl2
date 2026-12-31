---
id: 0053
title: Co-op players in different regions, at one machine or over a network
status: in-progress
created: 2026-12-29
---

# 0053 — Co-op players in different regions

Asked for 2026-12-29 with split screen ([0029](0029-split-screen.md)): each player goes where they like, also to another region, and a
scene one of them starts need not stop the other. Scenes matter less, since they are skipped.

## Design

One copy of the game holds every region somebody is in (decided 2026-12-30, in place of a second copy of the game per region):

- The engine works on one current world. The port keeps one world for each region and makes each the current one in turn: a frame runs
  every world, then draws each player's part of the screen from the world they are in. The engine's editor does the same to play a map
  beside the one being edited.
- A region is loaded beside the others: the engine takes the old world down only when there is a current one, so there is none while it loads.
- Whoever leaves takes only themselves along. The region they leave stays as it is for those in it, and goes once nobody is.
- One copy means one sound, one music, one profile, one set of saves and one picture.

Whether players may part is a setting of the session, chosen as it starts (decided 2026-12-30): travel together, as the original game
does it, or each player goes where they like. Nothing is asked when somebody sets off.

On a network each copy holds the regions of its own players, and whoever travels joins the player who has that region open, or opens it when
nobody has. When they leave and others stay, their copy keeps that world running.

How the pieces fit (`src/title/worlds.*`, `region_sound.*`, `shared_halves.*`, `stations.*`, `loading_half.*`,
`shared_missions.*`):

- Every journey goes through one function of the game, `TravelToStation`, which knows who asked. That player's character is saved and set to
  start at the station; then their region is loaded beside the others, or they join whoever is there already.
- A region with nobody left in it is taken down the way the engine does it before it loads the next map.
- A HUD or menu asks the current world who and what is around, so it is kept up to date in its own player's.
- A pause is everybody's: its menu covers the whole screen.
- What the engine keeps in lists for one world is entered and left in the right one: the pieces of a level's paths, a pickup's name with the
  HUDs that show it, sounds. Going away, a region has every reference to it cleared, as for a level streamed out.
- Whoever is alone in a region plays with their own character's story, as in a game of their own; back with the other player, the
  region's story counts again. An objective done, or a mission completed, in one region is told to the other's tracker, which takes it when
  its own mission is at that step. A mission taken on is only for those who are there.
- Each region has the ears of its own players, so nothing in one is heard in the other.
- Both players keep their half of the picture while one of them loads or watches a scene.
- The setting is TRAVEL IN CO-OP on the gameplay page: Together, or Each their own way (the default). It counts from the next journey on.
- The way back to the main menu ends every other region first, with its players' characters saved.

## Found so far (read in the game's scripts, 2026-12-29)

- A shared game over a network has one region too. A player who picks a Fast Travel station asks the host (`ServerTeleportPlayerToStation`),
  the host counts down for everyone (`InitiateTravel`, `TravelCountdown`) and sends every player on (`ProcessServerTravel`,
  `ProcessClientTravel`). So different regions mean different games running, on a network as at one machine.
- Every player of a shared game has their own mission list next to the host's (`ClientReceiveMissionData`), which a player who goes on
  alone needs.
- Leaving is easy for a player who is not the host: their copy starts its own game in the new region, with the loading screen it has
  anyway, and the one who stays notices nothing but the leaving.
- The host is the hard case: the region lives in the host's game, so when the host leaves, the one who stays would have to load
  the region again as its new host, with its enemies and loot afresh. That is ruled out (2026-12-30): nobody who stays may lose the state
  of their region because another left. Hence the design above.

## Shown

2026-12-30, two hidden copies on one PC, over its own network address, each with its own profile and characters:

- The first opens its game to the network (`AttemptSystemLinkTransition`, `EnableListenServer`: UDP port 7777), the second connects
  (`open <address>`), stops in the game's lobby, picks its character and plays. Each sees the other in the level, with name,
  level and health.
- The main menu listens on the same port, and the port lets two copies share it. A copy has to stop listening before it joins another at
  the same machine.
- The guest goes elsewhere (`openl <map>`): the host stays where it is and plays on. The guest's own region was not seen to finish
  loading: the PC had run out of memory for two copies next to other work, and a second command had come in between.

2026-12-30, one copy on one PC, split screen, hidden:

- Player 2 opened the game's own Fast Travel at the dam, picked Frostburn Canyon and was there alone, with no countdown, while player 1 stood in
  the dam and that region ran on. Each half shows its own region with the right HUD.
- Seven journeys in a row by either player: apart, on to a third region while apart, and to where the other is. Each region left empty was freed.
- The pause menu stops both regions and both go on after it.
- One region takes 1.95 GB of the game's addresses, so the guest has all 4 GB of them (win32-guest), as Windows gives the original.

2026-12-31, the same way:

- A level door takes one player, as Fast Travel does. The setting on Together sends both. The way back to the main menu while apart ends
  every region, and Continue goes on from there.
- Player 2 walks, shoots and opens the pause menu in a region of their own, and can leave the game there: player 1 gets the whole screen and plays on.
- Roland's introduction plays for the player who meets him, a key of theirs skips it, and the other walks on throughout.
- One music plays, that of the first player's region, across the seven journeys.
- A region's Catch-A-Ride has cars of that region only. A driver travels alone and the car stays, three times there and back.
- What a leaving player carries is not dropped where they stood, and the one who stays is not told that they gave up.
- The half of a player on the way says where they go and that it loads, in the game's own words and font.
- An objective done in one region counts in the other where the mission is at the same step, and is left alone where the player there does
  not have it. A line of dialogue that both regions begin is heard once.

## Next

1. The network.
2. The other player's picture stands still less while a region loads ([caveats](../caveats.md)).

A second copy of the game, with its picture in one half of the screen, got as far as two players in two regions on one PC (2026-12-30),
at 2.3 GB for each copy. It is set aside.

## Rules

- A Catch-A-Ride takes a player only to a car in the region they are in. While the other player drives in another region, their car
  cannot be teleported to, and the station does not offer it (2026-12-29).
- More memory than one region takes is fine (2026-12-29).
- Nothing is heard twice (2026-12-29): one music for both players, and a line of dialogue plays once.
- All of this holds for co-op over a local network too (2026-12-29): players go to different regions, a scene one starts does not hold
  up the others, a car is reached only from its own region, and no machine plays a line or the music twice.
