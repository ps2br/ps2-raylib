/*******************************************************************************************
*
*   raylib on PlayStation 2 - shaders as screen effects
*
*   The same code runs on desktop (GLSL) and on PS2: only the shader folder changes.
*   On PS2 the files in resources/shaders/ps2 name effects made with the GS, which has
*   no programmable pixel stage (see src/platforms/rlgl_effects_playstation2.c).
*
*   A scene is drawn into a render texture, then drawn 8 times: without shader, with
*   bloom, blur, pixelizer (D-pad up/down changes its pixel size), grayscale,
*   posterization, predator, and grayscale drawn inside a render texture.
*
********************************************************************************************/

#include "raylib.h"

#include <stdio.h>      // Required for: printf(), vsnprintf()
#include <string.h>     // Required for: strncmp(), memcpy()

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
        for (int x = 0; x < 10; x++)
            DrawRectangle(x*16, 160 + y*16, 16, 16, ((x + y) % 2)? (Color){ 200, 60, 40, 255 } : (Color){ 240, 220, 200, 255 });

    // Bright shapes: show the bloom; colors: show the color effects
    DrawCircle(45 + (int)(20.0f*sinf(time)), 50, 25, YELLOW);
    DrawRectangle(90, 30, 55, 50, WHITE);
    DrawRectangle(10, 95, 40, 30, (Color){ 0, 160, 80, 255 });
    DrawRectangle(60, 95, 40, 30, (Color){ 230, 40, 50, 255 });
    DrawText("raylib", 105, 100, 10, SKYBLUE);
}

// Last effect log lines (targets made, failures), drawn on screen: real hardware has no console
static char fxLog[5][72] = { 0 };
static void FxTraceLog(int logLevel, const char *text, va_list args)
{
    char line[128];
    vsnprintf(line, sizeof(line), text, args);
    printf("%s\n", line);
    if ((strncmp(line, "SHADER: PS2 effect target", 25) == 0) || (strncmp(line, "SHADER: PS2 color", 17) == 0) ||
        (strncmp(line, "SHADER: Not enough", 18) == 0))
    {
        for (int i = 0; i < 4; i++) memcpy(fxLog[i], fxLog[i + 1], sizeof(fxLog[i]));
        snprintf(fxLog[4], sizeof(fxLog[4]), "%s", line);
    }
}

int main(void)
{
    SetTraceLogCallback(FxTraceLog);
    InitWindow(640, 448, "raylib [ps2] shaders as screen effects");
    SetTargetFPS(60);

    const int width = GetScreenWidth(), height = GetScreenHeight();
    const int pw = width/4, ph = height/2;     // 8 panels

    Shader bloom = LoadShader(0, "resources/shaders/" SHADER_DIR "/bloom.fs");
    Shader blur = LoadShader(0, "resources/shaders/" SHADER_DIR "/blur.fs");
    Shader pixelizer = LoadShader(0, "resources/shaders/" SHADER_DIR "/pixelizer.fs");
    Shader grayscale = LoadShader(0, "resources/shaders/" SHADER_DIR "/grayscale.fs");
    Shader posterization = LoadShader(0, "resources/shaders/" SHADER_DIR "/posterization.fs");
    Shader predator = LoadShader(0, "resources/shaders/" SHADER_DIR "/predator.fs");
    int pixelSizeLoc[2] = { GetShaderLocation(pixelizer, "pixelWidth"), GetShaderLocation(pixelizer, "pixelHeight") };
    float pixelSize = 8.0f;

    RenderTexture2D scene = LoadRenderTexture(pw, ph);
    RenderTexture2D target = LoadRenderTexture(pw, ph);    // An effect drawn into a render texture
    Rectangle source = { 0, 0, (float)pw, (float)-ph };

    struct { Shader *shader; const char *name; } panels[7] = {
        { NULL, "none" }, { &bloom, "bloom" }, { &blur, "blur" }, { &pixelizer, "pixelizer" },
        { &grayscale, "grayscale" }, { &posterization, "posterization" }, { &predator, "predator" },
    };

    float time = 0.0f;

    // EE time of each panel (the effect is applied at EndShaderMode) and of the frame,
    // averaged over 30 frames, drawn on screen: real hardware has no console
    double panelTime[8] = { 0 }, frameTime = 0.0;
    float panelMs[8] = { 0 }, frameMs = 0.0f;
    int timedFrames = 0;

    while (!WindowShouldClose())
    {
        time += GetFrameTime();
        double frameStart = GetTime();
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_UP) && (pixelSize < 16.0f)) pixelSize += 1.0f;
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN) && (pixelSize > 2.0f)) pixelSize -= 1.0f;
        SetShaderValue(pixelizer, pixelSizeLoc[0], &pixelSize, SHADER_UNIFORM_FLOAT);
        SetShaderValue(pixelizer, pixelSizeLoc[1], &pixelSize, SHADER_UNIFORM_FLOAT);

        BeginTextureMode(scene);
            DrawScene(time);
        EndTextureMode();

        // Grayscale inside a render texture, then drawn as the last panel
        double t0 = GetTime();
        BeginTextureMode(target);
            ClearBackground(BLACK);
            BeginShaderMode(grayscale);
                DrawTextureRec(scene.texture, source, (Vector2){ 0, 0 }, WHITE);
            EndShaderMode();
        EndTextureMode();
        panelTime[7] += GetTime() - t0;

        BeginDrawing();
            ClearBackground(BLACK);

            for (int i = 0; i < 7; i++)
            {
                Vector2 position = { (float)((i%4)*pw), (float)((i/4)*ph) };
                double start = GetTime();
                if (panels[i].shader != NULL) BeginShaderMode(*panels[i].shader);
                DrawTextureRec(scene.texture, source, position, WHITE);
                if (panels[i].shader != NULL) EndShaderMode();
                panelTime[i] += GetTime() - start;
            }
            DrawTextureRec(target.texture, source, (Vector2){ (float)(3*pw), (float)ph }, WHITE);

            // TVs crop the screen edges (overscan): labels kept inside the safe area
            const int safeX = 16, safeY = 24;
            for (int i = 0; i < 7; i++)
            {
                const char *label = (i == 3)? TextFormat("pixelizer %i", (int)pixelSize) : panels[i].name;
                const char *text = TextFormat("%s %.2f ms", label, panelMs[i]);
                int lx = (i%4 == 0)? safeX : (i%4)*pw + 6, ly = (i < 4)? safeY : ph + 6;
                if (i < 4) DrawRectangle(lx - 2, ly - 1, MeasureText(text, 10) + 4, 12, Fade(BLACK, 0.6f)); // over the scene
                DrawText(text, lx, ly, 10, RAYWHITE);
            }
            DrawText(TextFormat("render texture %.2f ms", panelMs[7]), 3*pw + 6, ph + 6, 10, RAYWHITE);
            DrawText(TextFormat("frame (EE) %.2f ms", frameMs), width - 200, height - 20, 10, GREEN);
            DrawFPS(width - 90, height - 20);
            for (int i = 0; i < 5; i++) DrawText(fxLog[i], safeX, height - 64 + i*11, 10, YELLOW);
            frameTime += GetTime() - frameStart;
            if (++timedFrames == 30)
            {
                for (int i = 0; i < 8; i++) { panelMs[i] = (float)(panelTime[i]*1000.0/30); panelTime[i] = 0.0; }
                frameMs = (float)(frameTime*1000.0/30);
                frameTime = 0.0;
                timedFrames = 0;
            }
        EndDrawing();
    }

    UnloadRenderTexture(target);
    UnloadRenderTexture(scene);
    UnloadShader(predator);
    UnloadShader(posterization);
    UnloadShader(grayscale);
    UnloadShader(pixelizer);
    UnloadShader(blur);
    UnloadShader(bloom);
    CloseWindow();

    return 0;
}
