---
id: 0010
title: In-game bug report
status: in-progress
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
  - the run's logs, as Context: `bl2native`'s (`LUCENT_LOG_FILE`, when set) and the game's `Launch.log`;
  - facts: the build, the run configuration, the uptime, and the guest's state that bl2 can read
    (the current map, through the engine objects).
- **Reproduction:** the command line and environment that start the same run.
- **The hotkey** is F8 (`BL2_BUG_REPORT_KEY`, an SDL key name or `none`, read into `RunConfig`):
  the game's `DefaultInput.ini` and `BaseInput.ini` bind F1-F5, F7, F9, Pause, Home and Insert but no
  F8, and Steam's overlay takes F12.
- **Freezing.** win32-guest's `process::HostEventFilter` (`ProcessOptions::host_event_filters`)
  sees every host event first, on the main thread inside the guest's message retrieval, with the
  guest lock held. bl2's `report::BugReports` is one: it takes the hotkey, and while it runs its own
  event loop no guest thread runs at all (every one waits for the guest lock), so the game neither
  advances nor presents, and every key, text and mouse event is the form's. The release of a key
  pressed in the form is the form's too, so the guest never sees a release without its press.
- **The frame** is the one the game presents next after the key: the filter releases the guest
  lock only until `FrameCapture::next` hands it over (Present runs on UE3's render thread, which has
  the frame already queued), then holds it again. That frame stays on screen while the form is open.
- **Rendering the form: a popup window with its own SDL renderer**, not the back buffer. The game
  window is DXVK's Vulkan surface, so an SDL renderer cannot share it. Drawing into the back buffer
  through the DXVK device would mean calling the device from the main thread while the render
  thread is stopped at an arbitrary point of its frame (between BeginScene and EndScene, with its
  own render targets and states bound), overwriting the frame it is drawing and presenting outside
  its order: state the port would have to save and restore around the game. A popup
  (`SDL_CreatePopupWindow`, `SDL_WINDOW_POPUP_MENU`) sits over the game window's client area, takes
  the keyboard from it while shown, and touches nothing of the game's: it shows the frozen frame
  dimmed with the form in SDL's debug font, as schmidt's form does. Hidden-window runs make no popup;
  the form still runs and `LUCENT_DEBUG=bug-report` logs each state it shows.
- **The control channel** (`/bug-report?summary=S&description=D`) takes the same path: it pushes an
  SDL event the filter takes on the main thread; with no form open the filter pauses the guest,
  captures and commits with those words, and with the form open it commits the form's report with
  them. A refused commit's reason is shown on the form and returned (422).

## Progress

- Shown, bl2 on win32-guest's host event filter and Lucent 3abe31e, in one hidden run from launch
  (`BL2_CONTROL_PORT`, keys through `/key`): at the main menu F8 paused the game (`/status` frames
  1230 and still 1230 five seconds later) and opened the form; Enter with no summary showed "a
  summary is needed"; Escape discarded the draft and the game resumed (1300 frames). F8 again, then
  `/bug-report` with an empty summary was refused with Lucent's "write a one-line summary first",
  shown on the form, and `/bug-report` with words committed the form's report; `/bug-report` with no
  form open committed a second. Each folder under `~/.config/bl2/bug-reports/<stamp>-<slug>/` held
  `report.json` (`bug-report/1`), `README.md`, a 640x480 `screen.png` of the main menu, `bl2native.log`
  and `Launch.log`, the facts (game and `bl2native` SHA-256, uptime, frames presented, worlds
  `Engine, menumap` from g_Objects, 197,533 objects, the run's variables) and the reproduction command.
  Afterwards the menu moved on Down, Quit and Yes ended the process with exit code 0, and re-harness
  `feedback_inbox.py list` listed both reports (deleted after).
- Shown, on win32-guest's pausable guest clock, in one hidden run: the guest's counters stand
  still while the report holds the game (`GuestClock::Pause`, from after the frame capture to the
  form's close). `LUCENT_DEBUG=time` logged `guest clock paused at 127937 ms` and `guest clock
  resumes at 127937 ms after 16928 ms paused`, so the game measured no step across the pause; frames
  held at 147 while the form was open and went on to 183 after it, the menu answered Down, and Quit
  exited 0. The wall clock (GetSystemTime, GetLocalTime) stays the host's.
- PNGs (`/screenshot` and `screen.png`) are now compressed by SDL's own encoder (`SDL_SavePNG_IO`,
  SDL 3.4, the first release with it): 1280x720 menu frames are 0.75 to 1.6 MB, where the stored
  blocks were 2.76 MB. No deflate exists in Lucent, win32-guest or x86port; SDL writes RGBA even
  from an RGB surface.
- Not shown: the popup form a player sees. Every proof run is hidden, where no popup is made; a run
  on Xvfb (to see it without taking the desktop) ended before the menu when the X server dropped
  after DXVK's mode switch. Left: one visible run that shows the form over the menu, takes typed
  text, and saves with Enter.
