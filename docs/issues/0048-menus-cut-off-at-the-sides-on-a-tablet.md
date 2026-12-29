---
id: 0048
title: Menus and other panels run off the sides of a tablet's screen
status: resolved
symptom: on a 3:2 tablet the main menu and other interface elements are partly outside the picture
state_items: [S023]
tags: [android, touch, ui, display]
created: 2026-12-26
updated: 2026-12-26
---

Reported 2026-12-26 by the player, on the tablet (2800x1840).

## Cause

The game has two layouts for its menus and its panels in play: a wide one, 1280x720, fitted to the picture's height, and a narrow one
for screens less wide. It takes the wide one from 1.5 across to 1 down (`WillowGameViewportClient::IsWidescreen`). From 1.5 up to 1.6
the wide one does not fit: at the tablet's 2800x1840 (1.52) the main menu's text starts at the very edge, and the selection mark, the
list of players, the map, the ammunition and the tasks' text are cut. A screen of exactly 3:2 is not over the limit and was right
already, as were 4:3 and 16:10.

## Fixed

`title::narrow_layout_override` (`src/title/screen_shape.*`) answers for the game: the narrow layout below 1.59. The menus and the
panels in play both ask there.

The narrow layout is also what makes the game divide a shared screen only top and bottom, so on screens between 1.5 and 1.59 the choice
of side by side goes.

## Shown

On the Ally, 2026-12-26, before and after at the tablet's shape (1400x920): main menu, options, video page, loading screen, the panels
in play, pause menu, inventory and map all lie inside the picture; before, each but inventory and map lost its sides. 16:10
(1728x1080) and 3:2 (1620x1080) were whole before and take the same layouts as before. Not yet seen on the tablet itself.
