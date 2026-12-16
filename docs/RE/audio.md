# Audio output

Which Windows audio API the game's sound reaches, from the exe (Ghidra, `Bl2Query.java`) and run
logs. Addresses are `Borderlands2.exe` virtual addresses.

## Wwise owns the game's sound, and its only device sink is DirectSound 8

The game's sound engine is Audiokinetic Wwise, linked into the exe. Its RTTI names three sink
classes and no others: `CAkSink` (the base), `CAkSinkDummy` and `CAkSinkDirectSound`. This Wwise
build has no XAudio2 or WASAPI sink.

- Sink selection, `FUN_012ec760`, runs every audio frame (PerformOneFrame). While its retry counter
  (`0x01ad35c0`) is non-zero it tries `FUN_01314330`, which builds a `CAkSinkDirectSound`
  (`FUN_013260e0`, vtable `0x018d19f4`) and opens it (`FUN_01326950`). On success it replaces the
  current sink. If the current sink's slot 0x1c (IsDataNeeded) fails, or a device change was
  flagged (`0x01ad35b1`), it falls back to the dummy sink (`FUN_01314390`, vtable `0x018d0aa0`) and
  resets the counter to 10 retries.
- The dummy sink's IsDataNeeded, `FUN_013142e0`, is `(GetTickCount() - last) / 21`: one buffer per
  21 ms of wall time, however far behind ([0012](../issues/0012-quit-waits-for-wwise-backlog.md)).
- `FUN_012ecaa0` asks for `CLSID_MMDeviceEnumerator` (`{BCDE0395-…}`, IID `IMMDeviceEnumerator`)
  only to register for device-change notifications. When that fails it registers
  `RegisterDeviceNotificationW` on the game window and subclasses it (`0x012ec6e0`). It is not an
  output path.

### What `CAkSinkDirectSound` calls

Open, `FUN_01326950`:

1. `CoCreateInstance(CLSID_DirectSound8 {3901CC3F-84B5-4FA4-BA35-AA8172B8A09B}, NULL,
   CLSCTX_INPROC_SERVER, IID_IDirectSound8 {C50A7E93-F395-4834-9EF6-7FA99DE50966})`, the object kept
   at `0x01ad3ef0`. No `DirectSoundCreate8` import: `DSOUND.DLL` is not imported by the exe.
2. `IDirectSound8::Initialize(NULL)` (slot 0x28), `SetCooperativeLevel(hwnd, level)` (0x18),
   `CreateSoundBuffer` (0x0c) for the primary buffer (`DSBCAPS_PRIMARYBUFFER`), and
   `GetSpeakerConfig` (0x20) when the init settings name no channel mask. The channel mask becomes 3
   (stereo) unless it is 0x3f (5.1).
3. `FUN_013263d0`: primary `Stop` (0x48), `SetFormat` (0x38) with `FUN_01314190`'s format, primary
   `Play(0, 0, DSBPLAY_LOOPING)` (0x30), then a trial `CreateSoundBuffer` of the secondary buffer,
   released at once. If 5.1 fails it retries in stereo.

The format (`FUN_01314190`): 16-bit PCM at 48000 Hz (`0x019d3b8c`); `WAVE_FORMAT_PCM` in stereo, or
`WAVE_FORMAT_EXTENSIBLE` with mask 0x3f and the PCM subtype in 5.1.

Start (vtable slot 1, `FUN_013261d0`): `CreateSoundBuffer` with a `DSBUFFERDESC` of size 0x24,
flags `DSBCAPS_GETCURRENTPOSITION2 | DSBCAPS_CTRLVOLUME` (0x10080), plus `DSBCAPS_GLOBALFOCUS`
(0x18080) when `0x01ad3578` is set, and `refills * channels * 2048` bytes (`0x01ad356c`), that many 1024-frame buffers. A run
logs 16384 bytes in stereo: four buffers, 85 ms. `QueryInterface(IID_IDirectSoundBuffer8 {6825A449-…})` (`0x018ecbb4`), then
`Lock(0, size, …, DSBLOCK_FROMWRITECURSOR)`, zero fill, `Unlock`, `SetVolume(0)` (0x3c). Slot 2
(`FUN_013263b0`) is `Play(0, 0, DSBPLAY_LOOPING)`. Term (slot 3, `FUN_01326180`) is `Stop` and
`Release` on the buffer, then `Release` on the device.

Each frame:

- IsDataNeeded (slot 7, `FUN_01326a60` → `FUN_01326890`): `GetCurrentPosition(&play, &write)`
  (0x10). Free bytes are `play - writeOffset` around the ring; the number of 1024-frame buffers to
  render is `free / blockAlign >> 10`. So with a device, a frame renders at most the ring's buffer
  count, paced by how fast the device moves the play cursor.
- PassData (slot 8, `FUN_01326a90`) and PassSilence (slot 9, `FUN_01326b30`): `Lock` at the write
  offset (`FUN_01326540`), convert float to 16-bit (`FUN_013265c0`), `Unlock` (`FUN_01326580`).

## UE3's XAudio2 device is never created

The ini's `AudioDeviceClass=XAudio2.XAudio2Device` names UE3's own `UXAudio2Device`. Its init
(`FUN_00f27eb0`, through vtable `0x017d7390`) creates XAudio2 2.7 through an inlined
`XAudio2Create` (`FUN_00f25800`: `CLSID_XAudio2 {5A508685-A254-4FBA-9B82-9A24B00306AF}`, or the
debug CLSID `{DB05EA35-…}` with flag 1, `IID_IXAudio2 {8BCF1F58-…}`, then `Initialize` at slot 5).
It then reads `GetDeviceCount`, `GetDeviceDetails` and `CreateMasteringVoice`. No CLSID_XAudio2
request appears in any of 30 run logs (boots, menu walks, New Game, Quit) under
`scratch/lock/` and the job directories, though every unregistered `CoCreateInstance` is logged.
The game's sound goes through Wwise, so `UXAudio2Device` is not created. `X3DAudio1_7.dll` and
`XAPOFX1_5.dll` (UE3's 3D panning and effects for XAudio2) stay guest DLLs from the redistributables
and bind, but nothing calls them on these paths.

## Bink

`bink2w32.dll` (`0x10009b3c`) loads `DSOUND.DLL` and takes `DirectSoundCreate` when the exe calls
`BinkOpenDirectSound` (imported as `_BinkOpenDirectSound@4`, with `_BinkSetSoundSystem@8`). If
either is missing it returns 0 and movies play without sound. Before win32-guest exported it, this
was the boot's `LoadLibrary(DSOUND.DLL) found nothing`.

With the export, Bink opens its own device, apart from Wwise's:

- `0x10009680` calls `DirectSoundCreate(NULL, …)` at boot. It then calls `SetCooperativeLevel` with
  `DSSCL_PRIORITY` and its process's top-level window. `0x10008c40` finds that window: it walks
  `GetTopWindow(NULL)` and `GetWindow(…, GW_HWNDNEXT)`, matching `GetWindowThreadProcessId`,
  `GetWindowLongA(GWL_HINSTANCE)` and no `WS_CHILD`. If it finds none, it falls back to
  `GetActiveWindow` and then `GetDesktopWindow`, and sets a flag to search again.
- It calls `IDirectSound8::GetCaps` and keeps only `DSCAPS_EMULDRIVER` (bit 5), which picks a
  longer latency for waveOut emulation. win32-guest reports a software mixer with the bit clear.
- For each movie it makes one secondary buffer per audio track. MegaIntro has two tracks, each
  44.1 kHz 16-bit stereo, with 106496 bytes and flags `0x180e0`
  (GETCURRENTPOSITION2, GLOBALFOCUS, CTRLVOLUME, CTRLPAN, CTRLFREQUENCY). Both buffers loop.
- `0x10008ee4` sets each track's frequency, pan and volume (slots `0x44`, `0x40` and `0x3c`).
- When decoding falls behind the movie's rate it stops and restarts both buffers to resynchronise.
  At 12 decoded frames a second against the movie's 29.97, that happened 24 times in 25 s.

## The port's answer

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
