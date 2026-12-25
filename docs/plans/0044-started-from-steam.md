---
id: 0044
title: Started from Steam
status: in-progress
created: 2026-12-25
---

# 0044 — Started from Steam

Asked for 2026-12-25: Play in Steam starts the port, or else the port's changes come as a mod of the regular game
([0045](0045-the-changes-as-a-mod-of-the-regular-game.md)). Trying it through fumarole is enough.

## Design

- The port is a compatibility tool of Steam's, chosen once under the game's Properties, Compatibility. Steam then runs it
  where it would run Proton: same Play button, playing time and Steam Cloud. `tools/install_steam_tool.py` puts it there.
- Steam names the game's launcher; the port starts the game itself ([how](../steam.md#started-from-steam)).
- The characters are the player's own: the account's save folder in the game's Proton prefix, which Steam Cloud syncs. A
  copy stays beside it from before the port's first use.
- The physics on the graphics card is on.
- An error is shown in a box, as there is no terminal.

## Progress

- 2026-12-25: started with Steam's own command line and folders, the port opens the menu with a level 12 character from the
  Steam saves. Through `fumarole launch 49520 --wrapper` the cloud's saves arrive, Continue loads a level of the middle of
  the game, and the game saves into that folder. On a ROG Ally a level runs at a
  steady 60 fps in 1080p from a copy of the game.

## To do

- Not tried in the Steam client itself: the overlay, its screenshots and the upload after quitting.
- Steam's friends, invitations and online play: the port still answers the game as without a network.
- fumarole's `--stop` reaches the port as another program and does nothing; closing the window ends it.
