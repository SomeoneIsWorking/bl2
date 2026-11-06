# Startup movie draws from all-zero planes

**Observed.** `/screenshot` shows a letterboxed solid green frame, about RGB (0,135,0): the YUV to RGB
result of Y=U=V=0. Logging `LockedMemory::close` over a 6-hour run, all 7298 sampled locks of
8294400 and 2073600 bytes were entirely zero after the guest's write; every other texture lock held
data.

**Known.** Those sizes are 1920x1080x4 and 960x540x4, locked one to two like a Y, Cr, Cb plane set.
`FUN_007418c0` allocates the planes as zeroed game-heap arrays and makes textures of `PF_G8` (3).
`FUN_00746a50` runs `BinkRegisterFrameBuffers`, `BinkDoFrame`, then `FUN_00740240`, which picks the
plane set by `FrameNum` (object `+0xb8`), and `FUN_00740140` locks the whole texture and copies
width bytes per row. The upload runs, so `BinkGetRects` returns rectangles and the arrays it copies
are empty.

**Open.**
- Whether Bink writes the arrays at all: read them after `BinkDoFrame`, with `FrameNum` and the rect
  count. Its worker thread is at `0x10aac730` in `bink2w32.dll`.
- Why a `PF_G8` plane locks at four bytes a pixel: log the format `CreateTexture` receives. If it
  really is a four-byte format, the width-byte copy fills a quarter of each row even once Bink
  writes.
