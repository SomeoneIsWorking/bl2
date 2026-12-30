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

One machine:

- Together, the two play in one copy of the game with its own split screen ([0029](0029-split-screen.md)), as now: one world, one
  sound, one copy's cost.
- When one of them goes elsewhere, the port asks whether both go or one alone. Alone, the second player leaves the split screen
  and a second copy of the game, without a window, loads that region with their character. The first copy shows its picture in their half
  and hands it their input. The picture goes through memory both processes share, one half of the screen a frame.
- Is it the first player who goes, the first copy keeps the region as it is, enemies and loot included, for the one who stays, and
  the second copy takes the first player to the new region. The two halves show each player's picture where it was before. The first
  player's character is out of the first copy's world until they come back.
- Back in the same region, the second copy saves and ends, and its player joins the split screen again.
- The second copy plays no music. Its dialogue and sounds are heard: apart, the two never have the same line at the same time.

A network:

- Every copy keeps its region open to the others and tells them which region it is in. Whoever travels joins the player who has that region
  open, or opens it themselves when nobody has.
- When the one who has a region open leaves it and others stay, their machine keeps that copy running for them, without a picture, and
  a second copy takes the player to the new region. It ends once nobody is left in its region.

Together or alone is asked there too. A scene one player starts runs in their own region; in a shared region either player ends it for
both.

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
  Loading the region again is ruled out (2026-12-30): nobody who stays may lose the state of their region because another left. Hence
  the design above, where the copy stays and its player goes on in another one.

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

1. The guest arrives in its region and comes back to the host's.
2. The second copy's picture in half of the first one's screen, and its input.
3. Leaving the split screen into the second copy and coming back, for either player. To find out: whether a copy runs on with its
   first player's character gone, and the second player's or the guests' game undisturbed.
4. The question, the music, the car of the other region, then the network's rule for who opens a region.

## Rules

- A Catch-A-Ride takes a player only to a car in the region they are in. While the other player drives in another region, their car
  cannot be teleported to, and the station does not offer it (2026-12-29).
- Two copies of the game may take the memory they need (2026-12-29).
- Nothing is heard twice (2026-12-29): one music for both players, and a line of dialogue both copies speak plays once. The design above has
  no two copies in one region at one machine.
- All of this holds for co-op over a local network too (2026-12-29): players go to different regions, a scene one starts does not hold
  up the others, a car is reached only from its own region, and no machine plays a line or the music twice. 
