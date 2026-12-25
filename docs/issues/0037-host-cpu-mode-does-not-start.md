---
id: 0037
title: The host-CPU mode ends at the start
status: open
symptom: with BL2_HOST_CPU=1 the program ends with "the function at 0x00f1acf0 has no padding before it for a jump to host code"
state_items: []
tags: [host-cpu, input]
created: 2026-12-25
updated: 2026-12-25
---

Found 2026-12-25 while filming on the Fedora PC. The mouse position's overrides (`display_overrides.cpp`: `Viewport_GetMouseX` and its two
neighbours, 0x00f1acf0) and at least one more (0x00e7c4f0) replace functions the compiler put directly behind one another, and the
host-CPU mode puts its jump in the padding before a function. The JIT, which players run, is not affected.

To fix: enter host code from the function's first bytes when there is no padding (win32-guest, `take_over` in `host_code.cpp`).
