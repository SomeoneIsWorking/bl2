---
id: 0017
title: Pressing T, or sending a chat line, ends the game
status: resolved
symptom: the game closes when T (push-to-talk) is pressed in a level, or when a chat line is sent; the log says unimplemented import ISteamUser::GetAvailableVoice, or guest stopped at 0x00665283
state_items: [S009]
tags: [steam, input, chat, crash]
created: 2026-12-23
updated: 2026-12-23
---

Found 2026-12-23 on the Fedora PC while typing into the game's console.

- **T**: push-to-talk asks Steam's voice for data, and `ISteamUser::GetAvailableVoice` was not answered. It now answers
  that voice is not initialised, which is so without a Steam client, and the game stops the recording itself
  ([steam.md](../../external/bl2-decomp/docs/notes/steam.md)).
- **Chat**: before a line is shown the game looks its sender up in SHiFT's block list, which exists only once
  SHiFT has signed in, and never checks that it does. `title::chat_without_block_list_override` answers that no
  one is blocked while there is no list.

Shown: T tapped and held in Windshear Waste on the host CPU, and "hello there" sent on the JIT; the game runs on and
shows the line.
