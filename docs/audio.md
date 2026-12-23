# Host audio

What the game's sound asks of Windows is in the decomp:
[notes/audio.md](../external/bl2-decomp/docs/notes/audio.md).

win32-guest implements DirectSound 8 over SDL3 audio (`dsound/`, `services/dsound`):
`CoCreateInstance` makes the two DirectSound classes. A secondary buffer's bytes live in guest
memory. Its play cursor moves as SDL's audio thread takes data for the device, so Wwise's
IsDataNeeded counts real free buffers. Hidden runs use SDL's dummy driver
(`ProcessOptions::silent_audio`), which takes data at the device's real-time rate.
`dsound.dll` also exports `DirectSoundCreate` and `DirectSoundCreate8` over the same objects, so
Bink's movies play with sound. `BL2_SILENT_MOVIES=1` makes it fail with `DSERR_NODRIVER`, as on a
host with no sound device, which is how the movie sound's cost was measured (issue 0011).

SDL's dummy driver sleeps one device period between requests and does not catch up. At load 40 to
70 it took 155 s of audio in 190 s of wall time. At load 15 to 45 it took 2016 s in 2010 s. A slow
device only slows Wwise's mixing. It cannot build a backlog.
