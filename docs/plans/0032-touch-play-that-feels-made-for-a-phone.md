---
id: 0032
title: Touch play that feels made for a phone
status: in-progress
created: 2026-12-24
---

# 0032 - Touch play that feels made for a phone

From the first play by hand on the phone, 2026-12-24: the controls of plan 0028 work but are poor to play with. Asked for:

1. **Menus are touched.** A tap on a menu's entry picks it; no controller letters over menus and dialogs. The game's menus take the
   mouse, except while a gamepad is plugged in, and ours always is: find that decision and make it for touch.
2. **A lighter layout in play.** Fewer, smaller, fainter buttons. The use button only while there is something to use; no sprint button.
3. **Auto-run.** The stick pushed all the way forward runs. The game ends a run on a shot, so the run has to be started again.
4. **Crouch is a toggle.** On touch always.
5. **Auto-fire** while an enemy is in the crosshair, with a setting. The game colours its crosshair by what it points at.
6. **Something to see while the game starts**, in place of a black screen: the game's own splash picture and a bar, until its first
   picture. No buttons over the logos; a tap skips them.

7. **Schemes of controls**, asked for the same evening, as the screen was still too full: with auto-fire there need be no fire button.
   A row TOUCH CONTROLS on the gameplay page chooses.
   - *Simple*, the default: there is no shot by hand; a tap on the game's own ammunition bar reloads and a swipe across it changes
     weapons; a tap on the game's map opens it and the bag. USE shows while there is something to use, PUNCH in the same place while
     enemies are about, the action skill from the fifth level on. In a vehicle all buttons show.
     The view keeps the middle of the right side free: crouch lies by the stick, the grenade at the right edge above, USE and PUNCH by jump.
   - *All, auto-fire* and *All buttons*.
   - In all of them two taps on the view hold aiming or end it, and no button aims. While the gunzerker holds two guns there is no
     aiming: auto-fire pulls both triggers, and without it a large button fires both guns and one at each side its own.

Also from that play: the backdrop of dialogs ended at 16:9 (issue 0033), the frame rate is not good enough (plan 0028), and crouch as
a toggle on the PC too, as an option (plan 0034).

## Progress

2026-12-24, on the tablet: 1 works in the main menu, its options, the pause menu and the bag; 2, 4, 5 and 6 work; of 3 a run
starts, its start again after a shot is not seen yet; of 7 all but the change of weapons (one weapon in that save), the skill button's
return at level five and the vehicle are seen. Open: those, the player's word, moving the buttons, prompts in play that name a gamepad's
letters.

What it took: the game drops the mouse in menus while a gamepad is in use, and it reads the Windows cursor in the picture's pixels
(bl2-decomp docs/notes/look-input.md); a tap shorter than a frame is held for 80 ms, or the game does not see it.

On the sprint button: pressed while running it changes nothing; after a shot one press did not start the run and two did.
