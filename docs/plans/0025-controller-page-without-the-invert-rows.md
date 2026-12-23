---
id: 0025
title: The controller page has no invert rows
status: done
created: 2026-12-23
---

# 0025 - No invert rows on the controller page

Asked for 2026-12-23: the four rows that invert the gamepad's look, turn, move and strafe clutter the controller page and
are to go.

They are the game's own, one for each direction of each stick, all off by default. `title::option_rows` leaves each out as the
page is filled, and moves the cursor's row for swapping buttons to match; the game had that one row too high.

Known limit: a setting that was turned on before stays on, with no row to turn it off.

Shown 2026-12-23 in the main menu on the JIT. Not tried: the swapping of buttons, whose cursor row moved.
