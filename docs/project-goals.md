# Project goals

## G1 — Boot to the main menu

The retail Windows `Borderlands2.exe` runs under x86port, from launch to a
working main menu, with no Wine or Proton, as `xmen2` does for its title.

## G2 — Fast DLC checks

The boot's DLC checks no longer cost the player time: each check is made fast,
or its answer is cached and reused while the installed DLC is unchanged.

## G3 — Physics that runs well on any hardware

The game's PhysX is replaced by a physics implementation that runs well on any
supported host: either another physics engine behind the API the game calls,
or a native clone of PhysX made fast on this hardware, substituted for the
game's own. It uses the GPU, of any vendor, and has to look decent; it does not
have to match PhysX's results.

## Constraint — menus of a PC game

The menus offer what a PC game would: display, graphics quality, sound, controls, language, extras of play, saves (decided 2026-12-29). How the
port runs the game (engine, caches, threads, accuracy, workarounds) is never a menu's matter: the port chooses, and a developer changes it
with an environment variable.
