---
id: 0053
title: Co-op players in different regions, at one machine or over a network
status: planned
created: 2026-12-29
---

# 0053 — Co-op players in different regions

Asked for 2026-12-29 with split screen ([0029](0029-split-screen.md)): each player goes where they like, also to another region, and a
scene one of them starts need not stop the other. Scenes matter less, since they are skipped.

## To find out first

- Whether two copies of the game, each with half of the screen and its own player, can be one shared game while both are in the same
  region and two games while they are not: who hosts, how one leaves and joins without a loading screen for the other, and whose
  story, enemies and loot count.
- What two copies cost in time per frame on the PC and the Ally.
- Whose music plays while the players are in different regions, and how the same line in both copies is recognised.
- Either player can end a scene for both.

## Found so far (read in the game's scripts, 2026-12-29)

- A shared game over a network has one region too. A player who picks a Fast Travel station asks the host (`ServerTeleportPlayerToStation`),
  the host counts down for everyone (`InitiateTravel`, `TravelCountdown`) and sends every player on (`ProcessServerTravel`,
  `ProcessClientTravel`). So different regions mean different games running, on a network as at one machine.
- Every player of a shared game has their own mission list next to the host's (`ClientReceiveMissionData`), which a player who goes on
  alone needs.
- Leaving is easy for a player who is not the host: their copy starts its own game in the new region, with the loading screen it has
  anyway, and the one who stays notices nothing but the leaving.
- The host is the hard case: the region lives in the host's game, so when the host leaves, the one who stays has to load the region
  again as its new host, and its enemies and loot start afresh. The way around it is a copy without a player for each region, both
  players being guests in it; that is a third copy's memory and time while they are together, and up to four while apart.

First step: two copies at one machine, joined over the local network, and a guest who leaves for another region and comes back.

## Rules

- A Catch-A-Ride takes a player only to a car in the region they are in. While the other player drives in another region, their car
  cannot be teleported to, and the station does not offer it (2026-12-29).
- Two copies of the game may take the memory they need (2026-12-29).
- Nothing is heard twice (2026-12-29): one music for both players, and a line of dialogue both copies speak plays once. The port mixes the
  sound of both copies, or keeps one of them silent for what the other plays already.
- All of this holds for co-op over a local network too (2026-12-29): players go to different regions, a scene one starts does not hold
  up the others, a car is reached only from its own region, and no machine plays a line or the music twice. The two copies at one
  machine are then the same case as two machines, with one screen and one sound between them.
