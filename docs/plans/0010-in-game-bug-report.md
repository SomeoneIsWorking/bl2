---
id: 0010
title: In-game bug report
status: planned
created: 2026-12-15
---

The user, 2026-12-15, asked for Lucent's feedback module, the bug report, to be added to bl2 as
well.

A player presses a key in the game, the game freezes, and a form lets them describe what is wrong.
The report is saved as a `bug-report/1` folder under `~/.config/bl2/bug-reports/`, where
re-harness `tools/feedback_inbox.py` lists it.

## Design

- **Lucent owns the report.** `lucent::bug_report::Draft` (lucent `include/lucent/bug_report.h`)
  owns the folder, `report.json` and `README.md`, and the draft's lifecycle. bl2 calls
  `Draft::prune_abandoned` once at startup.
- **The root** is `user_data_directory("bl2") / "bug-reports"`, beside `guest-profile`.
- **Capture**, the moment the key is pressed:
  - the last presented frame, as `screen.png` (Screenshot);
  - the run's log, as Context;
  - facts: the build, the run configuration, the uptime, and the guest's state that bl2 can read
    (the current map, through the engine objects).
- **Reproduction:** the command line and environment that start the same run.
- **Freezing and the form.** The game draws through DXVK native into the SDL window, so an RmlUi
  form cannot share that window's renderer. While a report is open, the guest stops presenting and
  receives no input, and the form takes the host's keyboard. Its rendering is the host's own,
  following the debug-text form schmidt uses: a summary line, a description, Tab, Enter and
  Escape.

## Progress

Not started.
