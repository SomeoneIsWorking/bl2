---
id: 0046
title: A copied game ends at its start with an unexplained error
status: resolved
symptom: on a ROG Ally the game ends at its start, the log says "unimplemented import USER32.dll!MessageBoxW called from 0x004dcead"
state_items: [S009, S026]
tags: [steam, setup]
created: 2026-12-25
updated: 2026-12-25
---

# 0046 — A copied game ends at its start with an unexplained error

Seen 2026-12-25 on a ROG Ally with the game's folder copied from a PC. The same copy fails the same way on the PC.

## Cause

Steam's record of the install, `steamapps/appmanifest_49520.acf`, was not copied. Without it `SteamAPI_Init` fails, as the
regular game fails without Steam, and the game shows its "Steam is required" message (`Errors.SteamRequired`). win32-guest
had no `MessageBoxW`, so the run ended there and the message was lost.

## Fix

- The port looks for the record first and names the file that is missing.
- win32-guest answers `MessageBoxW` with a box of the host's and writes the text to the log, so whatever the game has to say
  is seen.
- With the record beside the copy the game reaches its menu on the Ally.
