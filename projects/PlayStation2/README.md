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

## 3D camera FPS example
`raylib_ps2_camera_fps.elf` (`camera_fps.c`) is `examples/core/core_3d_camera_fps.c` at
640x448 with a DualShock 2 added to the keyboard and mouse: left stick or D-pad moves,
right stick looks around, X jumps, R1/L1 crouches. It runs at 60 FPS on PCSX2.

## Benchmark
`raylib_ps2_bench.elf` (`benchmark.c`) runs a few scenes with a fixed load and prints
`BENCH` lines with the FPS and the EE time per frame (update + drawing until every
primitive is a GS command). The results stay on screen at the end, so they can be read
on a console without ps2link. The CI runs it on PCSX2 and puts a table in the run summary.

Scenes: 1000 sprites, 150 cubes, 40 lines of text, `gs_fill` (48 translucent full
screen layers between 1000 sprites: GS work while the EE writes, see the ps2-gl
queue kick in its DEVELOPMENT.md), and an OGG and an MP3 music stream
(44.1 kHz stereo 128 kbps, `resources/music.*`). For the music scenes, `cpu` includes
the decoding done by `UpdateMusicStream()` and `audio` is the time of the audio thread
(mixing + resampling to 48 kHz) per frame.

Music streams use 2048 frame sub-buffers on PS2 (~46 ms): `UpdateMusicStream()` decodes
a whole sub-buffer at once, the raylib default size took ~30 ms to decode and dropped
frames. Call it every frame; `SetAudioStreamBufferSizeDefault()` still overrides it.
Music at 48 kHz (the SPU2 rate) saves the resampling in the audio thread.
`LoadMusicStream()` reads wav/ogg/mp3/qoa/flac files to RAM on PS2: reading a USB drive
while the music plays stalled the game for 30-90 ms on real hardware.

## Shaders
The PS2 has no programmable pixel shaders, the GS only draws (textured) primitives
with fixed blending. Shaders are still loaded and used with the normal raylib calls
(`LoadShader()`, `BeginShaderMode()`, `SetShaderValue()`...), so the same game code runs
on desktop and PS2: only the shader file changes. A file in the folder for PS2
names an effect built from GS operations instead of holding GLSL code:

```c
#if defined(PLATFORM_PLAYSTATION2)
    #define SHADER_DIR "ps2"
#else
    #define SHADER_DIR "glsl330"
#endif
Shader bloom = LoadShader(0, "resources/shaders/" SHADER_DIR "/bloom.fs");
```

```
// resources/shaders/ps2/bloom.fs
ps2-effect bloom
param intensity 1.0
```

After the `//` comments, the first word must be `ps2-effect` followed by the effect name; `param <name> <value>`
lines set the default of a uniform (`GetShaderLocation()` + `SetShaderValue()` change it).
The vertex shader is ignored. Everything drawn between `BeginShaderMode()` and
`EndShaderMode()` is tracked (the rectangle it covers) and the effect is applied to that
rectangle of the screen or render texture at `EndShaderMode()`.

| Effect | Params | What it does |
|---|---|---|
| `bloom` | `intensity` (1.0) | adds a blur made at 1/4 of the size (5 taps) |
| `blur` | | filters down to 1/2 of the size and back |
| `pixelizer` | `pixelWidth`, `pixelHeight` (5) | one color per big pixel |
| `grayscale` | | NTSC gray (as `grayscale.fs`) |
| `posterization` | `numColors` (8), `gamma` (0.6) | fewer levels per channel (as `posterization.fs`) |
| `predator` | | blue-yellow-red heat colors from the luminance (as `predator.fs`) |

The color effects run each channel of the image through a table of 256 colors and add
the results (`table_red[R] + table_green[G] + table_blue[B]`, ps2-gl `GL_PS2_channel_lut`):
the GS reads the image as an 8-bit indexed texture, one byte per texel. Any sum of
per-channel functions fits (color matrices, curves); the result is opaque, like the
GLSL versions. Cost measured on PCSX2: ~1.3 ms of EE time for a 160x224 rectangle
(grayscale, predator twice that), the GS draws one small sprite per 4-8 pixels per
channel, so a full-screen color effect is expensive. To check on hardware.

`raylib_ps2_effects.elf` (`effects.c`) draws a scene with each effect (D-pad up/down
changes the pixel size), plus grayscale drawn inside a render texture; the same source
builds on desktop with the GLSL shaders of `examples/shaders`. The effects use small
render targets in VRAM (bloom: 3, at 1/2 and 1/4 of the size; color effects: two strips
32 rows high), freed when the last effect is unloaded.

Not available: effects that read other pixels with per-pixel math (sobel, fisheye...)
or mix the channels non-linearly (`color_correction` saturation).

## Blend modes
`BeginBlendMode()` works with `BLEND_ALPHA`, `BLEND_ADDITIVE`, `BLEND_ADD_COLORS`,
`BLEND_SUBTRACT_COLORS` and `BLEND_CUSTOM` / `BLEND_CUSTOM_SEPARATE` with the factors the
GS can do (see the ps2-gl README; `BLEND_CUSTOM_SEPARATE` uses the RGB factors).
The GS scales colors by an alpha only, so `BLEND_MULTIPLIED` and `BLEND_ALPHA_PREMULTIPLY`
are drawn with alpha blending.

## Reading the screen
`TakeScreenshot()`, `LoadImageFromScreen()` and `rlReadScreenPixels()` read the frame being
drawn back from the GS (`LoadImageFromTexture()` too, for a render texture; other textures
come from their copy in RAM) (ps2-gl `glReadPixels`, a GS to EE transfer). The drawing queued so far
is drawn first, so it stalls the frame: take screenshots, don't read the screen every frame.
`TakeScreenshot("name.png")` saves into the working directory (`host:` from PCSX2/ps2link, else
where the ELF was started). Colors drawn with a texture (raylib shapes use the font texture)
can be 1 off: the GS computes texel * color / 128.

## Keyboard and mouse
USB keyboards and mice work through the PS2SDK `ps2kbd`/`ps2mouse` drivers (loaded by
`InitWindow()`; the libraries are `kbd` and `mouse`). The raylib keyboard and mouse functions
(`IsKeyDown()`, `GetCharPressed()`, `GetMousePosition()`, `IsMouseButtonDown()`,
`GetMouseWheelMove()`...) work as on the desktop.
- Keys come as USB HID codes and are mapped to raylib `KEY_*`; `GetCharPressed()` uses the US layout
  (Shift and Caps Lock work)
- The mouse gives relative moves: the cursor starts at the screen center and stays inside the
  screen (`DisableCursor()` lets it go). Nothing draws the cursor: draw your own
- `InitWindow()` patches the `ps2mouse.irx` of ps2_drivers in memory (only when its code is the
  expected one): it stopped reading the mouse after a USB transfer error (the mouse moved a little
  and then stopped), and it read the 4 bytes of the boot report without asking the mouse for the
  boot protocol (mice with 16-bit axes moved only horizontally). The mouse is set to the boot
  protocol: the wheel works only on mice that still send it in that protocol
- Mice that stay in the report protocol with 16-bit axes are detected (vertical moves read as big
  wheel values) and read as x, y without wheel. The sample shows the keyboard and mouse log lines
  (the first raw mouse reads included) at the bottom of the screen
- PCSX2: set USB port 1/2 to "HID Keyboard"/"HID Mouse". Space is a PCSX2 hotkey (pause) by default

## Status
- Works: 2D shapes, textures, default font, 3D shapes and meshes, render textures, gamepads (DualShock 2), USB keyboard and mouse, audio, files,
  shaders as PS2 effects, screenshots (see above)
- Video mode comes from gsKit (640x448 NTSC / 640x512 PAL); the size passed to `InitWindow()` is ignored
- Render textures (`LoadRenderTexture()`) live in VRAM while loaded: a 640x448 screen leaves ~0.8 MB
  for them and the textures being drawn (a 256x256 target takes 256 KB). A target that does not fit
  in 32-bit color is made 16-bit (a 640x448 one takes 560 KB)
- Not available yet: GLSL shaders, `BLEND_MULTIPLIED`
