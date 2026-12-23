---
id: 0023
title: The menus warn that SHiFT is lost and advertise each time they open
status: resolved
symptom: a "SHiFT Connection Lost" dialog at the main menu and the pause menu; messages with news and content for sale slide in at the main menu
state_items: [S018]
tags: [menu, shift, online]
created: 2026-12-23
updated: 2026-12-23
---

Reported 2026-12-23.

- **Warning**: SHiFT signs in with a ticket from Steam's client, which the port does without (it answers Steam's interface
  itself), so the game never signs in and, some minutes into a run, says so each time a menu opens. It says so only when the machine has a network;
  `title::menus_without_network_notices_override` answers "no network" to that one question (`NotifyAtMainMenu`).
- **Borderlands 3 banner and advert**: every way to them asks the same question (`CanAcessOakUpsell`) and gets the same answer.
- **Messages**: news from Gearbox's feed, content for sale and SHiFT rewards share one box, which a timer slides in
  (`ShowMOTD`). `title::menus_without_messages` does not let that function run.

`BL2_RETAIL_MENU_NOTICES=1` leaves the menus as the game has them. The network answers everyone else as before.

Shown 2026-12-23 in Windshear Waste and at the main menu: with the game's own menus the warning came up in the pause menu after a few minutes, and a
message put in the menu's queue slid in; without them neither did, over repeated pauses. The Borderlands 3 advert never
came up in a test run, with or without the change, so its silence rests on the script.
