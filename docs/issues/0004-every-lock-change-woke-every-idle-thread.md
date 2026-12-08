---
id: 0004
title: Every critical-section call woke every idle guest thread
status: resolved
symptom: the boot spends three times as long in the kernel as in user code, and the DLC search crawls
state_items: [S004, S007]
tags: [performance, win32-guest]
created: 2026-12-08
updated: 2026-12-08
---

# Every critical-section call woke every idle guest thread

**Observed.** On win32-guest d72fa07, `/proc/<pid>/task/*/stat` summed over all threads shows the
boot to its first frame at 520 s of user CPU and 1,600 s of kernel CPU (Ally, Debug tree). `strace -c
-f` over 20 s counts 2.4 million `futex` calls, 1.15 million of them failing. Stack samples
put the main thread in `LeaveCriticalSection` and 54 of 75 thread samples in `WaitForSingleObject`.
In November the DLC search opened four of 24 `Startup_SF` packages in 24 minutes.

**Cause.** `win32guest/kernel/dispatcher.hpp:Dispatcher::change` called `notify_all` on one condition
variable after every waitable state change. EnterCriticalSection, TryEnterCriticalSection and
LeaveCriticalSection all go through it, so every lock call woke the ~18 threads waiting on their
work events, each of which took the dispatcher mutex, found its wait unsatisfied and slept again.

**Fix.** win32-guest a693bba: each wait has its own condition variable and a change notifies only
the waits it satisfies. Same recipe on the Ally: kernel ticks to the first frame 2,119 against
160,000, user ticks 32,600 against about 52,000, first frame at 320 s against 550 s.

**Ruled out.** `process/guest_lock.cpp:GuestLock::unlock` also wakes every thread queued for the
guest lock, but a build that handed the lock to the next waiter alone left kernel ticks unchanged
(33,000 at 120 s against 31,000-36,000), so it was reverted.
