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

To find out first: whether two regions fit in the 4 GB a 32-bit game can address, and what of the engine outside the world is made
for one region at a time (the loading map every region shares, streaming, missions, the mix of the sound).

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

## Next

1. The memory of one region, and of two.
2. A second region loaded beside the first, in one copy.
3. Both run in every frame, then both drawn.
4. A player moves from one world to the other and back.
5. The session's setting, the car of the other region, then the network.

A second copy of the game, with its picture in one half of the screen, got as far as two players in two regions on one PC (2026-12-30),
at 2.3 GB for each copy. It is set aside.

## Rules

- A Catch-A-Ride takes a player only to a car in the region they are in. While the other player drives in another region, their car
  cannot be teleported to, and the station does not offer it (2026-12-29).
- More memory than one region takes is fine (2026-12-29).
- Nothing is heard twice (2026-12-29): one music for both players, and a line of dialogue plays once.
- All of this holds for co-op over a local network too (2026-12-29): players go to different regions, a scene one starts does not hold
  up the others, a car is reached only from its own region, and no machine plays a line or the music twice. 
