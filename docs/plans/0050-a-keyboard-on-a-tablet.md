---
id: 0050
title: A keyboard on a tablet takes the place of the touch buttons
status: in-progress
created: 2026-12-26
---

# 0050 — A keyboard on a tablet takes the place of the touch buttons

Asked for 2026-12-26, after playing on the tablet with a keyboard.

- When a key of an attached keyboard is pressed in play, the buttons on the screen go away, all of them; dragging on the screen still
  turns the view. A touch where a button would be does not bring them back; taking the keyboard off does.
- With auto-fire off nothing is left to shoot with, so the keyboard gets a key that fires, in the game's own key list so that it can
  be changed.
- Prompts name keys then, not a gamepad's buttons.
- Menus keep taking taps.

## Built

- `touch::TouchControls` counts the first press of an attached keyboard's key as "typing": the controls' layout is then empty but for
  the look, wherever the touch falls, until Android's `InputManager` says that the last keyboard is gone (`GameActivity`, since SDL tells
  neither arrival nor departure there). The keys the touch controls press themselves are marked and do not count.
- `title::fire_key` gives FIRE the left Alt key, which no action has, through the game's own `ApplyKeyRebinding`, so the key list shows
  it and changes it. It is not written into the profile. A player who has given FIRE another key, or Alt another action, keeps that.
- Prompts name keys while typing (`title::menus_by_touch_override`). A mouse's left button fires too.
