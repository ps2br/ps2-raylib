# raylib on PlayStation 2

`PLATFORM=PS2` builds raylib with the OpenGL 1.1 backend on top of
[ps2br/ps2-gl](https://github.com/ps2br/ps2-gl) (gsKit).

## Requirements
- [ps2dev](https://github.com/ps2dev/ps2dev) toolchain (`PS2DEV`/`PS2SDK` set)
- [ps2br/ps2-gl](https://github.com/ps2br/ps2-gl) installed
- [ps2br/ps2-kit](https://github.com/ps2br/ps2-kit) for the CMake toolchain file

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

## Audio
raudio works through a miniaudio custom backend (`src/platforms/raudio_playstation2.c`)
that sends 16-bit stereo PCM at 48 kHz to the SPU2 with
[audsrv](https://github.com/ps2dev/ps2sdk/tree/master/ee/rpc/audsrv).
`audsrv.irx` is embedded in the library and loaded by `InitAudioDevice()` together
with `rom0:LIBSD`, so nothing has to be shipped next to the ELF.

The EE kernel does not time slice threads of the same priority: `InitAudioDevice()`
moves the calling thread from priority 1 to 2 and the audio thread runs at 1.
It spends most of its time blocked waiting for room in the audsrv buffer.

## Status
- Works: 2D shapes, textures, default font, 3D shapes and meshes, gamepads (DualShock 2), audio
- Video mode comes from gsKit (640x448 NTSC / 640x512 PAL); the size passed to `InitWindow()` is ignored
- Not available yet: keyboard/mouse, `TakeScreenshot()`, render textures
