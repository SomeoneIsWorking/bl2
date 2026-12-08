---
id: 0002
title: SIGTERM did not end bl2native
status: resolved
symptom: a timed-out run left the game running
state_items: [S006]
tags: []
created: 2026-11-06
updated: 2026-12-08
---

# SIGTERM did not end bl2native (resolved)

**Observed.** `timeout N uv run ... tools/build.py --run` left the game running: orphans held RAM and
`BL2_CONTROL_PORT`, and a `timeout 640` boot ran for 6 hours.

**Cause.** DXVK's `Sdl3WsiDriver` starts SDL video at `Direct3DCreate9`, and SDL installs
`SDL_HandleSIG` for SIGTERM, which turns it into a quit event no guest reads.
`win32guest/user/host_windows.cpp:HostWindows::start` set `SDL_HINT_NO_SIGNAL_HANDLERS` only with
the first window, after that. Separately, `tools/build.py` waited in `subprocess.run`, so a signal
to the wrapper never reached the game.

**Fix.** `HostWindows` sets the hint when the process is built, before any SDL start, and
`tools/build.py` execs the game. Check: a `timeout 1200` boot returns 124 at 1200 s with no
`bl2native` left; a `kill -TERM` to `bl2native` after `bifrost_start` (SDL video running) ends it
with status 143 within half a second.
