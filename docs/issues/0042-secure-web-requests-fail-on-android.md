---
id: 0042
title: Every secure web request fails on Android, and now and then that ends the game
status: resolved
symptom: the app closes by itself around the title screen; the log has "SSL peer certificate ... was not OK" just before
state_items: [S023]
tags: [android, network, crash]
created: 2026-12-25
updated: 2026-12-25
---

Found 2026-12-25 on the tablet: of three starts, the third ended half a minute in with the engine's own error.

## Cause

libcurl was never told where Android keeps the certificates it trusts, so the game's one request, for its menu's news, always failed its check.
WinHTTP then calls the game back and the call it made fails as well, and the game takes each for the end of the request: its own thread may have
let go of the request in between. On Windows this needs a server with a bad certificate.

## Fix

win32-guest hands libcurl the device's certificates (`net/http_transfer.cpp`). The request was answered on the tablet in the next start.
A network that intercepts secure connections can still bring the game's own fault out.
