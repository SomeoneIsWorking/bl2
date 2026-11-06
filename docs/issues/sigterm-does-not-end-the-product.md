# SIGTERM does not end bl2native

**Observed.** `timeout N uv run ... tools/build.py --run` does not stop the game. Three boots survived
as orphans, and a `timeout 640` boot ran for 6 hours. `/proc/<pid>/status` shows SIGTERM caught
(`SigCgt` bit 14). A leftover also holds `BL2_CONTROL_PORT`, so a new boot stops at `the control
channel cannot listen`, and `/status` answers from the old process.

**Known.** `tools/build.py` waits in `subprocess.run`, so a signal to the wrapper does not reach the
game; `os.execve` there delivered it in a test with `sleep`. Setting `SDL_HINT_NO_SIGNAL_HANDLERS`
in `HostWindows::start` did not help: the string was in the binary and the game still outlived
SIGTERM. Both changes are reverted. Nothing in win32-guest, x86port or Lucent installs a handler.

**Open.** Who owns the handler: read it from a live process with gdb (`info signals`, then the
`sigaction` caller). DXVK's SDL use is unchecked.

**Meanwhile.** Check for `build/agent/bl2native` before a boot, and after one end it with `kill -9`
on its PID.
