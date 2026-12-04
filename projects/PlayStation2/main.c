/*******************************************************************************************
*
*   raylib on PlayStation 2 - shapes, text, textures, 3D, render textures, gamepad input, audio and files
*
********************************************************************************************/

#include "raylib.h"

#include <stdio.h>     // Required for: printf(), vsnprintf()
#include <string.h>    // Required for: strncmp(), memcpy()

#include <math.h>
#include <stdlib.h>

// Generates a sine tone, so the example needs no audio file
static Sound LoadToneSound(float frequency, float seconds)
{
    const int sampleRate = 44100;
    Wave wave = { 0 };
    wave.frameCount = (unsigned int)(sampleRate*seconds);
    wave.sampleRate = sampleRate;
    wave.sampleSize = 16;
    wave.channels = 1;

    short *samples = (short *)malloc(wave.frameCount*sizeof(short));
    for (unsigned int i = 0; i < wave.frameCount; i++)
        samples[i] = (short)(sinf(2.0f*PI*frequency*i/sampleRate)*12000.0f);
    wave.data = samples;

    Sound sound = LoadSoundFromWave(wave);
    UnloadWave(wave);
    return sound;
}

// Last log lines about the keyboard and mouse, drawn on screen: real hardware has no console
static char usbLog[6][64] = { 0 };
static void UsbTraceLog(int logLevel, const char *text, va_list args)
{
    char line[128];
    vsnprintf(line, sizeof(line), text, args);
    printf("%s\n", line);
    if ((strncmp(line, "MOUSE", 5) == 0) || (strncmp(line, "KEYBOARD", 8) == 0))
    {
        for (int i = 0; i < 5; i++) memcpy(usbLog[i], usbLog[i + 1], sizeof(usbLog[i]));
        snprintf(usbLog[5], sizeof(usbLog[5]), "%s", line);
    }
}

int main(void)
{
    SetTraceLogCallback(UsbTraceLog);

    // NOTE: the video mode is chosen by gsKit, the size is only a hint
    InitWindow(640, 448, "raylib [ps2] example");
    SetTargetFPS(60);

    Camera3D camera = { 0 };
    camera.position = (Vector3){ 4.0f, 4.0f, 4.0f };
    camera.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    Image checked = GenImageChecked(64, 64, 8, 8, RED, WHITE);
    Texture2D texture = LoadTextureFromImage(checked);
    UnloadImage(checked);

    Model model = LoadModelFromMesh(GenMeshCube(1.0f, 1.0f, 1.0f));

    // Low resolution render target, drawn scaled up on the screen
    RenderTexture2D target = LoadRenderTexture(128, 64);

    // Files are relative to the directory the ELF was loaded from
    // (mass:/..., cdrom0:\..., mc0:/..., host:...)
    Texture2D logo = LoadTexture("resources/ps2_logo.png");

    // Write and read back a file next to the ELF
    bool filesOk = false;
    if (SaveFileText("raylib_ps2_test.txt", "hello from the PS2"))
    {
        char *text = LoadFileText("raylib_ps2_test.txt");
        filesOk = (text != NULL) && TextIsEqual(text, "hello from the PS2");
        UnloadFileText(text);
    }

    InitAudioDevice();
    Sound tone = LoadToneSound(440.0f, 0.5f);
    PlaySound(tone);

    // Becomes true once the first tone has been completely mixed,
    // which only happens if the audio thread is consuming samples
    bool toneFinished = false;

    float angle = 0.0f;

    // Reading the screen back (LoadImageFromScreen, TakeScreenshot) checked once
    int frame = 0;
    bool readOk = false;

    // USB keyboard: typed text; USB mouse: cursor
    char typed[32] = { 0 };
    int typedCount = 0;

    while (!WindowShouldClose())
    {
        // Update
        angle += GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X)*2.0f;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT)) angle -= 2.0f;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) angle += 2.0f;
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN)) PlaySound(tone);
        if (IsAudioDeviceReady() && !IsSoundPlaying(tone)) toneFinished = true;

        for (int ch = GetCharPressed(); ch != 0; ch = GetCharPressed())
        {
            if (typedCount < (int)sizeof(typed) - 1) typed[typedCount++] = (char)ch;
        }
        if (IsKeyPressed(KEY_BACKSPACE) && (typedCount > 0)) typed[--typedCount] = '\0';

        // Draw
        BeginTextureMode(target);
            ClearBackground(SKYBLUE);
            DrawRectangle(0, 0, 128, 16, GOLD);     // Top of the image
            BeginMode3D(camera);
                DrawCube((Vector3){ 0.0f, 0.0f, 0.0f }, 3.5f, 3.5f, 3.5f, VIOLET);
            EndMode3D();
        EndTextureMode();

        BeginDrawing();
            ClearBackground(RAYWHITE);

            BeginMode3D(camera);
                DrawCube((Vector3){ 0.0f, 0.0f, 0.0f }, 2.0f, 2.0f, 2.0f, RED);
                DrawCubeWires((Vector3){ 0.0f, 0.0f, 0.0f }, 2.0f, 2.0f, 2.0f, MAROON);
                DrawModelEx(model, (Vector3){ 2.0f, 0.0f, 0.0f }, (Vector3){ 0.0f, 1.0f, 0.0f }, angle, (Vector3){ 1.0f, 1.0f, 1.0f }, BLUE);
                DrawGrid(10, 1.0f);
            EndMode3D();

            DrawRectangle(10, 10, 100, 50, Fade(BLUE, 0.5f));
            DrawCircle(200, 200, 30, GREEN);
            DrawLine(0, 0, 100, 100, BLACK);
            DrawTexture(texture, 300, 10, WHITE);
            DrawTexture(logo, 560, 10, WHITE);

            // Render textures are upside down (OpenGL convention): negative source height
            DrawTexturePro(target.texture, (Rectangle){ 0, 0, 128, -64 }, (Rectangle){ 20, 250, 192, 96 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
            if (filesOk) DrawRectangle(560, 80, 60, 20, LIME);

            // Blend modes: additive overlap (200, 0, 200), source minus destination (160, 80, 20)
            DrawRectangle(130, 15, 60, 40, (Color){ 200, 0, 0, 255 });
            BeginBlendMode(BLEND_ADDITIVE);
                DrawRectangle(160, 15, 60, 40, (Color){ 0, 0, 200, 255 });
            EndBlendMode();
            DrawRectangle(230, 15, 40, 40, (Color){ 40, 40, 40, 255 });
            BeginBlendMode(BLEND_SUBTRACT_COLORS);
                DrawRectangle(230, 15, 40, 40, (Color){ 200, 120, 60, 255 });
            EndBlendMode();

            DrawText("Hello PS2!", 20, 100, 20, DARKGRAY);
            if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN)) DrawText("X pressed", 20, 130, 20, RED);

            DrawText(IsAudioDeviceReady()? "Audio: ready" : "Audio: not available", 20, 160, 20, DARKGRAY);
            if (toneFinished) DrawRectangle(560, 380, 60, 40, PURPLE);

            DrawText(TextFormat("Keyboard: %s", typed), 20, 190, 20, DARKGRAY);
            DrawText(TextFormat("Mouse: %i, %i", GetMouseX(), GetMouseY()), 20, 215, 20, DARKGRAY);
            for (int i = 0; i < 6; i++) DrawText(usbLog[i], 230, 360 + i*12, 10, GRAY);
            if (IsKeyDown(KEY_Q)) DrawRectangle(560, 140, 60, 20, (Color){ 255, 90, 0, 255 });
            Vector2 mouse = GetMousePosition();
            DrawCircleLines((int)mouse.x, (int)mouse.y, 6, IsMouseButtonDown(MOUSE_BUTTON_LEFT)? RED : BLACK);

            DrawFPS(10, 400);

            // The screen read back: the blend rectangles drawn above, then saved as PNG
            if (++frame == 30)
            {
                Image screen = LoadImageFromScreen();
                Color red = GetImageColor(screen, 140, 20), additive = GetImageColor(screen, 170, 20);
                Color subtract = GetImageColor(screen, 240, 20);
                // Textured colors can be 1 off: the GS modulates texel*color/128
                readOk = (abs(red.r - 200) <= 1) && (red.g == 0) && (red.b == 0) &&
                         (abs(additive.r - 200) <= 1) && (abs(additive.b - 200) <= 1) &&
                         (abs(subtract.r - 160) <= 1) && (abs(subtract.g - 80) <= 1) && (abs(subtract.b - 20) <= 1);
                UnloadImage(screen);

                // Textures read back: from RAM (the checkerboard), from VRAM (the render
                // texture, rows bottom-up like OpenGL: its gold top is the last rows)
                Image checker = LoadImageFromTexture(texture);
                Image rendered = LoadImageFromTexture(target.texture);
                Color c0 = GetImageColor(checker, 0, 0), c1 = GetImageColor(checker, 8, 0);
                Color top = GetImageColor(rendered, 2, 60), sky = GetImageColor(rendered, 2, 30);
                readOk = readOk && (c0.r == 230) && (c0.g == 41) && (c1.r == 255) && (c1.g == 255) &&
                         (top.r == 255) && (top.g == 203) && (top.b == 0) &&
                         (sky.r == 102) && (sky.g == 191) && (sky.b == 255);
                UnloadImage(rendered);
                UnloadImage(checker);

                TakeScreenshot("raylib_ps2_screenshot.png");
                readOk = readOk && FileExists("raylib_ps2_screenshot.png");
            }
            if (readOk) DrawRectangle(560, 110, 60, 20, (Color){ 255, 128, 192, 255 });
        EndDrawing();
    }

    UnloadSound(tone);
    CloseAudioDevice();

    UnloadRenderTexture(target);
    UnloadTexture(logo);
    UnloadModel(model);
    UnloadTexture(texture);
    CloseWindow();

    return 0;
}
