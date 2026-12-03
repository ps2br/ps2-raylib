/*******************************************************************************************
*
*   raylib on PlayStation 2 - shaders as screen effects
*
*   The same code runs on desktop (GLSL) and on PS2: only the shader folder changes.
*   On PS2 the files in resources/shaders/ps2 name effects made with the GS, which has
*   no programmable pixel stage (see src/platforms/rlgl_effects_playstation2.c).
*
*   A scene is drawn into a render texture, then drawn 4 times: without shader, with
*   bloom, with blur and with the pixelizer (D-pad up/down changes its pixel size).
*
********************************************************************************************/

#include "raylib.h"

#include <math.h>

#if defined(PLATFORM_PLAYSTATION2) || defined(__ps2sdk__)
    #define SHADER_DIR "ps2"
#elif defined(PLATFORM_DESKTOP)
    #define SHADER_DIR "glsl330"
#else
    #define SHADER_DIR "glsl100"
#endif

static void DrawScene(float time)
{
    ClearBackground((Color){ 20, 30, 60, 255 });

    // Checkerboard floor: shows the pixelizer and the blur
    for (int y = 0; y < 4; y++)
        for (int x = 0; x < 20; x++)
            DrawRectangle(x*16, 160 + y*16, 16, 16, ((x + y) % 2)? (Color){ 200, 60, 40, 255 } : (Color){ 240, 220, 200, 255 });

    // Bright shapes: show the bloom
    DrawCircle(80 + (int)(40.0f*sinf(time)), 80, 30, YELLOW);
    DrawRectangle(180, 50, 100, 60, WHITE);
    DrawText("raylib", 190, 120, 20, SKYBLUE);
}

int main(void)
{
    InitWindow(640, 448, "raylib [ps2] shaders as screen effects");
    SetTargetFPS(60);

    const int width = GetScreenWidth(), height = GetScreenHeight();

    Shader bloom = LoadShader(0, "resources/shaders/" SHADER_DIR "/bloom.fs");
    Shader blur = LoadShader(0, "resources/shaders/" SHADER_DIR "/blur.fs");
    Shader pixelizer = LoadShader(0, "resources/shaders/" SHADER_DIR "/pixelizer.fs");
    int pixelSizeLoc[2] = { GetShaderLocation(pixelizer, "pixelWidth"), GetShaderLocation(pixelizer, "pixelHeight") };
    float pixelSize = 8.0f;

    RenderTexture2D scene = LoadRenderTexture(width/2, height/2);
    Rectangle source = { 0, 0, (float)scene.texture.width, (float)-scene.texture.height };

    float time = 0.0f;

    while (!WindowShouldClose())
    {
        time += GetFrameTime();
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_UP) && (pixelSize < 16.0f)) pixelSize += 1.0f;
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN) && (pixelSize > 2.0f)) pixelSize -= 1.0f;
        SetShaderValue(pixelizer, pixelSizeLoc[0], &pixelSize, SHADER_UNIFORM_FLOAT);
        SetShaderValue(pixelizer, pixelSizeLoc[1], &pixelSize, SHADER_UNIFORM_FLOAT);

        BeginTextureMode(scene);
            DrawScene(time);
        EndTextureMode();

        BeginDrawing();
            ClearBackground(BLACK);

            DrawTextureRec(scene.texture, source, (Vector2){ 0, 0 }, WHITE);

            BeginShaderMode(bloom);
                DrawTextureRec(scene.texture, source, (Vector2){ (float)width/2, 0 }, WHITE);
            EndShaderMode();

            BeginShaderMode(blur);
                DrawTextureRec(scene.texture, source, (Vector2){ 0, (float)height/2 }, WHITE);
            EndShaderMode();

            BeginShaderMode(pixelizer);
                DrawTextureRec(scene.texture, source, (Vector2){ (float)width/2, (float)height/2 }, WHITE);
            EndShaderMode();

            DrawText("none", 8, 8, 10, RAYWHITE);
            DrawText("bloom", width/2 + 8, 8, 10, RAYWHITE);
            DrawText("blur", 8, height/2 + 8, 10, RAYWHITE);
            DrawText(TextFormat("pixelizer %i", (int)pixelSize), width/2 + 8, height/2 + 8, 10, RAYWHITE);
            DrawFPS(width - 90, height - 20);
        EndDrawing();
    }

    UnloadRenderTexture(scene);
    UnloadShader(pixelizer);
    UnloadShader(blur);
    UnloadShader(bloom);
    CloseWindow();

    return 0;
}
