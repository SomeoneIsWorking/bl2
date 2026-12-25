---
id: 0047
title: Some menus name the other player's buttons
status: open
symptom: with keyboard and mouse against one controller, the map's prompts show A and B to the keyboard player and Fast Travel shows Enter and Escape to the controller player
state_items: [S024]
tags: [split-screen, menus]
created: 2026-12-26
updated: 2026-12-26
---

# 0047 — Some menus name the other player's buttons

Seen 2026-12-26 on the Ally with two players, the first on the keyboard. Every button works; only the names are wrong. The
main menu, the pause menu and the options name the right ones. The "Confirm Character(s)" window is shared, and shows the
first player's.

## What is known

Prompts are looked up by the `StringAliasMap` data store (0x01236420), which asks whose `PlayerInput.bUsingGamepad` is
set. The menus that are right resolve their text in a script, through their own movie's player. Likely, not checked: the
others leave it to the Flash player, which has no player to ask for.
