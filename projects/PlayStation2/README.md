# raylib on PlayStation 2

`PLATFORM=PS2` builds raylib with the OpenGL 1.1 backend on top of
[ps2br/ps2-gl](https://github.com/ps2br/ps2-gl) (gsKit).

## Requirements
- [ps2dev](https://github.com/ps2dev/ps2dev) toolchain (`PS2DEV`/`PS2SDK` set)
- [ps2br/ps2-gl](https://github.com/ps2br/ps2-gl) installed
- [ps2br/ps2-kit](https://github.com/ps2br/ps2-kit) for the CMake toolchain file
- ps2sdk-ports with `ps2_drivers` (included in the ps2dev toolchain/docker image)

## Build
```sh
cmake -B build \
    -DCMAKE_TOOLCHAIN_FILE=<ps2-kit>/cmake/ps2.toolchain.cmake \
    -DPS2GL_ROOT=<ps2-gl install prefix>
cmake --build build
```
Prefer installing ps2-gl into its own prefix and passing it as `PS2GL_ROOT`:
ps2sdk-ports already ships [ps2dev/ps2gl](https://github.com/ps2dev/ps2gl) as
`libps2gl.a` with headers in `include/ps2gl/` (including `matrix.h` and `texture.h`),
so installing ps2-gl on top of it overwrites files of the other library.
With `PS2GL_ROOT` the ps2-gl headers come first and the library is linked by full path.

The result, `build/raylib_ps2.elf`, runs on PCSX2 or on a real console (uLaunchELF, ps2link).

## Files
raylib file functions work with the PS2 devices through fileXio. The IOP modules
come from [ps2_drivers](https://github.com/fjtrujy/ps2_drivers) (ps2sdk-ports) and are
loaded by `InitWindow()` after an IOP reset:

| Device | Path | Notes |
|---|---|---|
| USB drive | `mass:/...` | when the ELF is started from it, `InitWindow()` waits up to 5 s for the drive |
| Memory cards | `mc0:/...`, `mc1:/...` | |
| CD/DVD | `cdrom0:\...` | |
| PC (ps2link, PCSX2 with Host filesystem) | `host:...` | |

The working directory is the folder of the ELF, so relative paths such as
`resources/ps2_logo.png` work wherever the game is started from: copy `resources/`
next to the ELF (the build does it into the build folder).

## Audio
raudio works through a miniaudio custom backend (`src/platforms/raudio_playstation2.c`)
that sends 16-bit stereo PCM at 48 kHz to the SPU2 with
[audsrv](https://github.com/ps2dev/ps2sdk/tree/master/ee/rpc/audsrv).
`libsd.irx` and `audsrv.irx` come embedded in ps2_drivers and are loaded by
`InitAudioDevice()`, so no module has to be shipped next to the ELF.

The EE kernel does not time slice threads of the same priority: `InitAudioDevice()`
moves the calling thread from priority 1 to 2 and the audio thread runs at 1.
It spends most of its time blocked waiting for room in the audsrv buffer.

## Benchmark
`raylib_ps2_bench.elf` (`benchmark.c`) runs a few scenes with a fixed load and prints
`BENCH` lines with the FPS and the EE time per frame (update + drawing until every
primitive is a GS command). The results stay on screen at the end, so they can be read
on a console without ps2link. The CI runs it on PCSX2 and puts a table in the run summary.

Scenes: 1000 sprites, 150 cubes, 40 lines of text, and an OGG and an MP3 music stream
(44.1 kHz stereo 128 kbps, `resources/music.*`). For the music scenes, `cpu` includes
the decoding done by `UpdateMusicStream()` and `audio` is the time of the audio thread
(mixing + resampling to 48 kHz) per frame.

Music streams use 2048 frame sub-buffers on PS2 (~46 ms): `UpdateMusicStream()` decodes
a whole sub-buffer at once, the raylib default size took ~30 ms to decode and dropped
frames. Call it every frame; `SetAudioStreamBufferSizeDefault()` still overrides it.
Music at 48 kHz (the SPU2 rate) saves the resampling in the audio thread.
`LoadMusicStream()` reads wav/ogg/mp3/qoa/flac files to RAM on PS2: reading a USB drive
while the music plays stalled the game for 30-90 ms on real hardware.

## Status
- Works: 2D shapes, textures, default font, 3D shapes and meshes, render textures, gamepads (DualShock 2), audio, files
- Video mode comes from gsKit (640x448 NTSC / 640x512 PAL); the size passed to `InitWindow()` is ignored
- Render textures (`LoadRenderTexture()`) live in VRAM while loaded: a 640x448 screen leaves ~0.8 MB
  for them and the textures being drawn (a 256x256 target takes 256 KB)
- Not available yet: keyboard/mouse, `TakeScreenshot()`, shaders
