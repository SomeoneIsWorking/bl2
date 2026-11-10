# Loading movie draws green and blocky

**Observed.** The logos (`2K_logo_4K.bik`, `Gearbox_logo_4K.bik`, Bink 1, `binkw32.dll`) play
correctly. `Loading_4K.bik` (Bink 2 `KB2j`, 3840x2160, `bink2w32.dll`) shows the picture's edges in
green, with blocky luma: `/screenshot` about 16 minutes into a loaded boot.

**Fixed.** `x86port` `cpu.c:x86p_cpu_set_eflags` dropped EFLAGS.ID, so the probe in `bink2w32`
`FUN_1002ed30` (pushfd, flip ID, popfd, pushfd) found no CPUID and set no SSE2 flag; Bink 2 then
skips video decode for `KB2f`-`KB2m` (`FUN_10006310`, `FUN_1002c360`) and the planes stayed zero.
x86port 085bce6 keeps AC and ID.

**Open.** Chroma still reads as zero and luma has block errors on Bink 2's SSE2 path
(`DAT_100462fc` = MMX|SSE|SSE2; no SSE3 is reported). Copy path: `FUN_00740240` picks the plane set,
`FUN_00740140` copies rows from the frame buffers into the locked `D3DFMT_L8` textures. Next: the
SSE2 instructions `bink2w32` executes in its slice decode (`FUN_1002bfd0`), checked against the
host.
