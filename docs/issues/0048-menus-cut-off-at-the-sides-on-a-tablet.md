---
id: 0048
title: Menus and other panels run off the sides of a tablet's screen
status: open
symptom: on a 3:2 tablet the main menu and other interface elements are partly outside the picture
state_items: [S023]
tags: [android, touch, ui, display]
created: 2026-12-26
updated: 2026-12-26
---

Reported 2026-12-26 by the player, on the tablet (2800x1840).

The game's Flash movies are laid out for 1280x720 and fitted to the screen's height ([0039](0039-the-games-own-menus-are-too-small-on-the-phone.md)).
At 3:2 that shows 1096 of the 1280 pixels across, so 92 are lost at each side. Any screen less wide than 16:9 has this, a 16:10 one
included.

## To do

Fit a movie to the width where the screen is less wide than 16:9: main menu, pause menu, options, dialogs, status menu, the panels in
play, loading screens and subtitles. Check at 3:2, 16:10 and 4:3, and that 16:9 and wider stay as they are.
