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

## Over a network

A copy of the game holds the regions its own players opened, for as long as anybody is in them, whoever that is. What the copies have to agree
on, and nothing more:

1. **Who belongs to the session.** Every copy knows the others by a number of its own and an address, and which players each has. A copy without
   this part, or with another version of it, is met as the original is: everybody travels together.
2. **The setting.** TRAVEL IN CO-OP is the first copy's, as it was when the session began, and holds for all.
3. **Who holds which region.** One entry a region: the copy, the port it listens on, and whether it is still loading. A region is never held
   twice. The first copy keeps the list, so two players who set out for the same new region at once get one answer: one opens it, the
   other waits and joins. Every copy has the list, and the next one in number goes on with it when the first leaves the session.
4. **A journey.** The traveller's copy asks for the region. The answer is where to join it, or that it is theirs to open. They let go of the old
   region only then, and say when they have arrived or could not.
5. **Mission steps.** An objective, by its mission's and its own name and not by an address in memory, and what it counts to. As within one copy,
   it is told to regions elsewhere and counts where the mission is at that step. Two copies in one region tell each other nothing: the
   game does that itself.
6. **Leaving.** A copy that leaves the session, or is not heard from for some seconds, is taken off the list with its regions. Whoever was in one of
   them loses it, as when a host leaves the original: the state is gone with the machine. Travelling never has that effect.

Not to be agreed on: lines and music, since each machine plays only the regions its own players are in, each once; a pause, since a region with
players of two machines goes on during a menu, as in the original; cars and enemies, which are the region's.

The copies talk beside the game's own connection, over UDP, to the addresses the game itself is connected to and to no other. Lucent's sealed and
ordered link carries it (`lucent::p2p::ReliableLink`), so nothing new is written for TCP. A guest makes the key for its link and puts it, with its
own port, into the address it joins the host at (`?bl2port=1.<port>.<key>`), where the engine passes it on to the host. The key crosses the local
network in the open, as everything the original sends there does: it keeps strays out, and does not hide the talk from somebody who listens in.
Messages are short, bounded and name things that have to exist in the receiver's game.

Each region listens on a port of its own (the engine's 7777 and up), since a copy may hold two that others are in.

In pieces that each work:

1. The host goes elsewhere, and the region runs on in their copy for the guest who stays, with nobody of that machine in it.
2. A guest goes elsewhere: the copies' talk (1 to 4), and a region opened on their own machine.
3. Joining a region another copy holds, as a guest beside the regions one holds oneself.
4. Mission steps (5), and leaving (6).
5. The PC and the Ally over the real network.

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

2026-12-31, two hidden copies on one PC over its network address:

- The host travels alone, also while the guest has a menu open. The guest plays on in the region they shared, now with nobody of the host's machine
  in it, and does not load the host's new one. The host comes back, both see each other again, and the region left empty is freed.
  Twice in a row. A guest who leaves the session while the host is away has their region freed, and the host plays on.
- Found on the way, and true in split screen too: a second region loaded cut the first one's chests, machines and mission objects off their
  missions, and freeing it could stop the game. Each region's now have numbers of their own.
- The guest travels alone: their copy asks the host's, opens the region on its own machine and lets others in at a port of its own (UDP 7778).
  The host plays on. The guest comes back beside the host at the station picked. Eleven round trips in a row, with no error in either log.
- Found on the way: a guest's return could end at a loading screen that stayed, once in three, while their copy opened the region it was
  leaving to the network again. It no longer does, and the screen has not stayed since.

- The players meet wherever one of them is, eight journeys in a row: the host joins the region a guest holds, goes home, is followed there, opens
  a region beside the one the guest stays in, and is followed into that one too. Whoever holds the region takes the other to their station.
- Found on the way: whoever joined a region opened beside another was told to load a map by the name it has only on that machine, which
  ended their game, and then was refused over files of regions they do not go to.
- With the inventory open while apart, time goes on in every region.
- Found on the way: the inventory of a player whose copy holds two regions had empty squares in place of the items. Every region
  has a list of item pictures of its own, and only the first region's was drawn. All are now, checked with the inventory open.
  In split screen it is not yet looked at.

- An objective done in the host's region counted in the guest's, on the other copy, and one from the guest's copy reached the host's. The copies name
  it by its path in the game's packages; whoever holds a region counts for it, so with both players in one region it counts once.

2026-12-31, one copy on the PC and one on the Ally, over the home network:

- The same eight journeys, a guest's return in about 20 seconds with its loading.
- One copy ended outright while apart, and in another run the line cut: the other player plays on in their own region. After 15 seconds
  the copies count each other as gone.
- With 100 ms of delay and 3 % of what the PC sends lost, the journeys take as long as without. Where packets overtake each other
  (a delay that varies by 20 ms) a guest's loading screen stays for two minutes: the engine throws late packets away.
- Found on the way: a guest whose joining took longer than 15 seconds gave up its talk with the host for good, and could no longer
  travel alone. The host answers before the guest loads now, and until its first word the guest waits a minute.

2026-12-31, split screen on the Ally:

- Whoever is alone in a region was taken for somebody who plays alone: help came as a box over both halves that stopped both. The journey that
  showed it now ends with both halves lit and each with its own health, ammo and map. The original's other stop for one player, the inventory's,
  is left out the same way.

## Next

1. The network, what is left of piece 3: joining a region of another copy beside one of one's own that somebody is still in. Until then
   that region is opened a second time, which takes three copies, or two players at one of them. Then what is left of piece 4: when the
   first copy leaves, the next one going on with the list, which also takes three.
   Not yet tried: the option in the address against an unmodified copy. While the first copy's player is in another's region, nobody new
   can join the session.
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
