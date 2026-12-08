---
id: 0006
title: Boot directly to the main menu
status: in-progress
created: 2026-12-08
---

The user, 2026-12-08: "Why don't you skip the intro? One of the goals is to boot directly to the
main menu anyway."

The product starts on the main menu: no logo movies, no press-start screen, no attract movie
(G1). The New Game intro cinematic is not part of the boot; only the agent's key presses reached
it.

## Design

1. The logo movies: the exe reads UE3's own `-nostartupmovies` switch.
2. The press-start screen (`WillowGFxMoviePressStart`): to find statically how it hands over to the
   main menu, and enter that path without a key.

## Progress

Nothing shown yet.
