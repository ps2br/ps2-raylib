/*******************************************************************************************
*
*   raylib on PlayStation 2 - benchmark
*
*   Runs a few scenes with a fixed load and logs, for each one:
*     - fps: frames per second, capped at the refresh rate by the vsync
*     - cpu: EE time per frame spent in update + drawing until every primitive has been
*            turned into GS commands (the raylib batch is flushed before measuring)
*   cpu below ~16.6 ms (NTSC) means the scene fits in a frame, and how much is left.
*
*   Output lines (EE console / ps2link):
*     BENCH scene=<name> load=<n> frames=<n> fps=<f> cpu_avg_ms=<f> cpu_max_ms=<f> audio_ms=<f>
*   audio: EE time per frame of the audio thread (mixing), the music scenes also
*          measure the stream decoding (UpdateMusicStream) in cpu
*   and the results stay on screen at the end.
*
********************************************************************************************/

#include "raylib.h"
#include "rlgl.h"

#include <math.h>
#include <stdio.h>

#define SCENE_SECONDS   5.0

typedef enum { SCENE_SPRITES = 0, SCENE_CUBES, SCENE_TEXT, SCENE_GS_FILL, SCENE_MUSIC_OGG, SCENE_MUSIC_MP3, SCENE_COUNT } Scene;

static const char *sceneNames[SCENE_COUNT] = { "sprites_2d", "cubes_3d", "text", "gs_fill", "music_ogg", "music_mp3" };
// gs_fill: translucent full screen layers (GS work) between 1000 sprites (EE work)
// music: number of streams playing (44.1 kHz stereo 128 kbps)
static const int sceneLoads[SCENE_COUNT] = { 1000, 150, 40, 48, 1, 1 };
static const char *sceneMusic[SCENE_COUNT] = { NULL, NULL, NULL, NULL, "resources/music.ogg", "resources/music.mp3" };

// EE cycles spent by the audio thread mixing (raudio_playstation2.c)
extern unsigned long long ps2AudioThreadBusyCycles;
#define EE_CYCLES_PER_MS    294912.0

// The animation uses a sine table: sinf()/cosf() cost thousands of cycles each on
// the EE and would be measured instead of the drawing
#define SINE_STEPS 256
static float sineTable[SINE_STEPS];

static inline float FastSin(float x)
{
    return sineTable[(int)(x*(SINE_STEPS/(2.0f*PI))) & (SINE_STEPS - 1)];
}

static inline float FastCos(float x)
{
    return FastSin(x + PI/2.0f);
}

static void DrawScene(Scene scene, int load, Texture2D sprite, Camera3D camera, float t)
{
    switch (scene)
    {
        case SCENE_SPRITES:
        {
            // load x 32x32 textured quads moving around
            for (int i = 0; i < load; i++)
            {
                float x = (float)((i*37)%600) + 10.0f*FastSin(t + i);
                float y = (float)((i*53)%400) + 10.0f*FastCos(t + i);
                DrawTexture(sprite, (int)x, (int)y, WHITE);
            }
        } break;
        case SCENE_CUBES:
        {
            // load x lit-less cubes (12 triangles each) + wires
            BeginMode3D(camera);
                for (int i = 0; i < load; i++)
                {
                    Vector3 p = { (float)(i%15) - 7.0f, 0.0f, (float)(i/15) - 5.0f };
                    DrawCube(p, 0.6f, 0.6f + 0.3f*FastSin(t + i), 0.6f, (i%2)? RED : BLUE);
                }
                DrawGrid(20, 1.0f);
            EndMode3D();
        } break;
        case SCENE_TEXT:
        {
            // load lines of text with the default font
            for (int i = 0; i < load; i++)
                DrawText("The quick brown fox jumps over the lazy dog", 10, 10 + (i%40)*11, 10, DARKGRAY);
        } break;
        case SCENE_GS_FILL:
        {
            // load x full screen layers at 5% (blended: the GS reads and writes every
            // pixel), 1000 sprites spread between them. The GS can draw the first
            // layers while the EE still writes the next sprites
            for (int i = 0; i < load; i++)
            {
                DrawRectangle(0, 0, 640, 448, Fade((i%2)? SKYBLUE : ORANGE, 0.05f));
                for (int k = i*1000/load; k < (i + 1)*1000/load; k++)
                {
                    float x = (float)((k*37)%600) + 10.0f*FastSin(t + k);
                    float y = (float)((k*53)%400) + 10.0f*FastCos(t + k);
                    DrawTexture(sprite, (int)x, (int)y, WHITE);
                }
            }
        } break;
        case SCENE_MUSIC_OGG:
        case SCENE_MUSIC_MP3:
        {
            // music decoding is measured, the drawing is minimal
            DrawText("music streaming", 10, 10, 20, DARKGRAY);
        } break;
        default: break;
    }
}

int main(void)
{
    for (int i = 0; i < SINE_STEPS; i++) sineTable[i] = sinf(i*2.0f*PI/SINE_STEPS);

    InitWindow(640, 448, "raylib [ps2] benchmark");
    SetTargetFPS(0);    // only the vsync paces the frames

    Image image = GenImageChecked(32, 32, 8, 8, ORANGE, DARKBLUE);
    Texture2D sprite = LoadTextureFromImage(image);
    UnloadImage(image);

    Camera3D camera = { 0 };
    camera.position = (Vector3){ 0.0f, 8.0f, 12.0f };
    camera.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    float resultFps[SCENE_COUNT] = { 0 };
    float resultCpuAvg[SCENE_COUNT] = { 0 };
    float resultCpuMax[SCENE_COUNT] = { 0 };
    float resultAudio[SCENE_COUNT] = { 0 };
    int scenesDone = 0;

    for (int scene = 0; (scene < SCENE_COUNT) && !WindowShouldClose(); scene++)
    {
        Music music = { 0 };
        if (sceneMusic[scene] != NULL)
        {
            if (!IsAudioDeviceReady()) InitAudioDevice();
            music = LoadMusicStream(sceneMusic[scene]);
            PlayMusicStream(music);
        }

        int frames = 0;
        double cpuTotal = 0.0, cpuMax = 0.0;
        unsigned long long audioStart = 0;
        double start = GetTime();

        while ((GetTime() - start) < SCENE_SECONDS)
        {
            double frameStart = GetTime();
            if (frames == 10) audioStart = ps2AudioThreadBusyCycles;

            // decodes the next chunk of the stream when needed (main thread)
            if (music.stream.buffer != NULL) UpdateMusicStream(music);

            BeginDrawing();
                ClearBackground(RAYWHITE);
                DrawScene((Scene)scene, sceneLoads[scene], sprite, camera, (float)(frameStart - start));

                // Everything is turned into GS commands before measuring
                rlDrawRenderBatchActive();
                double cpu = GetTime() - frameStart;

                DrawText(TextFormat("%s x%i", sceneNames[scene], sceneLoads[scene]), 10, 420, 20, MAROON);
            EndDrawing();

            // the first frames include texture uploads, skip them
            if (frames >= 10)
            {
                cpuTotal += cpu;
                if (cpu > cpuMax) cpuMax = cpu;
            }
            frames++;
        }

        double elapsed = GetTime() - start;
        int measured = (frames > 10)? frames - 10 : 1;
        // audio thread time per frame (it preempts the main thread)
        double audioMs = (ps2AudioThreadBusyCycles - audioStart)/EE_CYCLES_PER_MS/measured;
        if (!IsAudioDeviceReady()) audioMs = 0.0;

        if (music.stream.buffer != NULL)
        {
            StopMusicStream(music);
            UnloadMusicStream(music);
        }

        printf("BENCH scene=%s load=%i frames=%i fps=%.1f cpu_avg_ms=%.2f cpu_max_ms=%.2f audio_ms=%.2f\n",
            sceneNames[scene], sceneLoads[scene], frames, frames/elapsed,
            1000.0*cpuTotal/measured, 1000.0*cpuMax, audioMs);

        resultFps[scene] = (float)(frames/elapsed);
        resultCpuAvg[scene] = (float)(1000.0*cpuTotal/measured);
        resultCpuMax[scene] = (float)(1000.0*cpuMax);
        resultAudio[scene] = (float)audioMs;
        scenesDone++;
    }

    if (IsAudioDeviceReady()) CloseAudioDevice();
    printf("BENCH done\n");

    // Results stay on screen: they can be read without a debug console
    while (!WindowShouldClose())
    {
        BeginDrawing();
            ClearBackground(RAYWHITE);
            DrawText("raylib PS2 benchmark", 40, 30, 30, MAROON);

            DrawText("scene", 30, 90, 20, DARKGRAY);
            DrawText("load", 180, 90, 20, DARKGRAY);
            DrawText("fps", 260, 90, 20, DARKGRAY);
            DrawText("cpu avg", 330, 90, 20, DARKGRAY);
            DrawText("cpu max", 430, 90, 20, DARKGRAY);
            DrawText("audio", 530, 90, 20, DARKGRAY);
            DrawLine(30, 115, 610, 115, GRAY);

            for (int i = 0; i < scenesDone; i++)
            {
                int y = 125 + i*32;
                // green: the frame fits in 16.6 ms (60 fps NTSC), red: it doesn't
                Color c = (((resultCpuAvg[i] + resultAudio[i]) < 16.6f) && (resultFps[i] > 59.0f))? DARKGREEN : RED;
                DrawText(sceneNames[i], 30, y, 20, BLACK);
                DrawText(TextFormat("%i", sceneLoads[i]), 180, y, 20, BLACK);
                DrawText(TextFormat("%.1f", resultFps[i]), 260, y, 20, c);
                DrawText(TextFormat("%.2f", resultCpuAvg[i]), 330, y, 20, c);
                DrawText(TextFormat("%.2f", resultCpuMax[i]), 430, y, 20, BLACK);
                DrawText(TextFormat("%.2f", resultAudio[i]), 530, y, 20, BLACK);
            }

            DrawText("cpu: main thread ms per frame (music: + decoding)", 30, 330, 20, DARKGRAY);
            DrawText("audio: audio thread (mixing) ms per frame", 30, 360, 20, DARKGRAY);
            DrawText("cpu + audio below 16.6 ms fits in 60 fps", 30, 390, 20, DARKGRAY);
        EndDrawing();
    }

    UnloadTexture(sprite);
    CloseWindow();

    return 0;
}
