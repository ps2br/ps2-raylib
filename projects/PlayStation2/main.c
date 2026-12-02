/*******************************************************************************************
*
*   raylib on PlayStation 2 - shapes, text, textures, 3D and gamepad input
*
********************************************************************************************/

#include "raylib.h"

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

    float angle = 0.0f;

    while (!WindowShouldClose())
    {
        // Update
        angle += GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X)*2.0f;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT)) angle -= 2.0f;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) angle += 2.0f;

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

            DrawFPS(10, 400);
        EndDrawing();
    }

    UnloadModel(model);
    UnloadTexture(texture);
    CloseWindow();

    return 0;
}
