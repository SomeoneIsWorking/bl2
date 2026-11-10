# Startup movie draws a solid green frame

**Observed.** `/screenshot` shows a letterboxed solid green frame, about RGB (0,135,0): the YUV to
RGB result of Y=U=V=0.

**Known.** Bink decodes and the planes reach Direct3D 9. `FUN_007418c0` makes `D3DFMT_L8` plane
textures (1920x1088 Y and alpha, 960x544 Cr and Cb, pitch equal to the width) and game-heap arrays
for two plane sets. `FUN_00746a50` runs `BinkRegisterFrameBuffers` and `BinkDoFrame`, then
`FUN_00740240` picks the set by `FrameNum` (object `+0xb8`) and `FUN_00740140` locks each whole
texture and copies width bytes per row. Reading the arrays at those locks shows every byte of the
set being uploaded is written, and the locked blocks carry it to the textures.

**Not the cause.** Locks of 8294400 and 2073600 bytes (1920x1080 and 960x540 at four bytes a
pixel) are all zero; they are other textures, not the movie's planes.

**Open.** What samples the planes: the movie draw's textures, sampler state and pixel shader
(YUV to RGB constants), read from the D3D9 calls around the draw that follows the upload.
