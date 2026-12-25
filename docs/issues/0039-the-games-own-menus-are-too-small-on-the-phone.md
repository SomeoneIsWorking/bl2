---
id: 0039
title: The game's own menus and HUD are too small on the phone
status: investigating
symptom: on the phone the game's menu rows and other elements are hard to hit with a finger and to read
state_items: [S023]
tags: [android, touch, ui]
created: 2026-12-25
updated: 2026-12-25
---

Reported 2026-12-25 by the player, on the phone. It is the game's own interface that is meant, not the buttons the port draws over it.

The Flash movies are laid out for 1280x720 and fitted to the screen's height, so a menu row is about 4 mm high on a 6.8 inch screen.

## Fix

By how small the screen is: from 1 on a tablet to 1.5 on a phone (`TouchControls::menu_scale`).

- Main menu, pause menu, options and dialogs: `title::with_larger_menus` rewrites the movies' files as the game opens them. The list, its
  heading and the whole dialog grow; the rest of each page is set back. A list keeps its height and shows fewer rows.
- In play: health, ammunition, level and map through the game's own size for its panels (`HUDScaleE` of the player's controller, which the
  PC's options do not offer), by less, as they share the screen; the task under the map grows with it through its movie.

- The first tap in a menu opened in play did nothing: such a menu is a gamepad's until the mouse stirs, and forgets what the mouse is over as
  it turns. `touch::MenuTouch` moves the mouse twice, two frames apart, before it clicks.

- The round back button lay over "Continue" on a 3:2 screen, where menus begin at the very edge; it is at the bottom left now.

Seen on the tablet at the phone's screen shape, 2026-12-25; waits for the player's word.

Still as small as before: the status menu (inventory, skills, missions, map), which already fills the screen's height, and the list of keys.
