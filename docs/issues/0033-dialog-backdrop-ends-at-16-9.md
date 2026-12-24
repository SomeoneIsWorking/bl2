---
id: 0033
title: The dark backdrop behind dialogs covers only the 16:9 middle of a wider screen
status: investigating
symptom: on a phone's 2.16:1 screen the Level Up dialog's darkening leaves a bright strip of the game at each side; the pause menu leaves thin ones
state_items: [S023]
tags: [graphics, menus, widescreen]
created: 2026-12-24
updated: 2026-12-24
---

Reported 2026-12-24 by the player on the phone. The backdrop is a shape of fixed width in the dialog's Flash movie; the movie is
fitted to the screen's height. Any screen wider than 16:9 should show it, the PC's included.

## Cause and fix

The backdrop is a plain rectangle as wide as the movie's 16:9 stage, and the movie is fitted to the screen's height. As the game reads
a menu movie, `title::wide_backdrops_override` hands it a copy in which every such rectangle reaches as far as a 4:1 screen shows; the
screen cuts off the rest.

Seen 2026-12-24 on the tablet at 2.16:1: the pause menu darkens the full width. In the dialog's movie only its backdrop differs from the
game's. Open: a dialog on the screen.
