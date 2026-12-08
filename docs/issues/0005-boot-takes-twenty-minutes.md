---
id: 0005
title: The boot takes twenty minutes of guest CPU before the DLC search ends
status: investigating
symptom: about 20 minutes and one core busy from launch to the DLC search's Steam stats request; Windows reaches the main menu in under a minute
state_items: [S004, S007]
tags: [performance, boot, jit]
created: 2026-12-08
updated: 2026-12-08
---

The user, 2026-12-08: "Fix 20 minutes boot first please".

On a693bba + df12d4a the boot keeps one core busy (about 1,320 CPU-seconds in 1,410 s) and draws
frames while it opens packages slowly. Whether that time is the JIT running real work slowly or the
guest polling something the port never completes is not yet known; the profile decides it.
