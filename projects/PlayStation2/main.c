/*******************************************************************************************
*
*   raylib on PlayStation 2 - shapes, text, textures, 3D, gamepad input and audio
*
********************************************************************************************/

#include "raylib.h"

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

int main(void)
{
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

    InitAudioDevice();
    Sound tone = LoadToneSound(440.0f, 0.5f);
    PlaySound(tone);

    // Becomes true once the first tone has been completely mixed,
    // which only happens if the audio thread is consuming samples
    bool toneFinished = false;

    float angle = 0.0f;

    while (!WindowShouldClose())
    {
        // Update
        angle += GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X)*2.0f;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT)) angle -= 2.0f;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) angle += 2.0f;
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN)) PlaySound(tone);
        if (IsAudioDeviceReady() && !IsSoundPlaying(tone)) toneFinished = true;

        // Draw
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

            DrawText("Hello PS2!", 20, 100, 20, DARKGRAY);
            if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN)) DrawText("X pressed", 20, 130, 20, RED);

            DrawText(IsAudioDeviceReady()? "Audio: ready" : "Audio: not available", 20, 160, 20, DARKGRAY);
            if (toneFinished) DrawRectangle(560, 380, 60, 40, PURPLE);

            DrawFPS(10, 400);
        EndDrawing();
    }

    UnloadSound(tone);
    CloseAudioDevice();

    UnloadModel(model);
    UnloadTexture(texture);
    CloseWindow();

    return 0;
}
