---
id: 0036
title: The game has no icon or name on the phone's home screen
status: investigating
symptom: on the Honor phone the app is shown without an icon and without a label
state_items: [S023]
tags: [android]
created: 2026-12-25
updated: 2026-12-25
---

Reported 2026-12-25 by the player.

The manifest named the app but had no icon at all. It has one now, a drawing of our own (`res/drawable/icon_*.xml`), for the game's art cannot be in this
repository; its plate has its own shape, for the phone's launcher draws some icons without cutting them. The name and the icon are declared for the app and for
its activity.

Left: seen on the phone's home screen, the name too, which was declared before and still did not show.
