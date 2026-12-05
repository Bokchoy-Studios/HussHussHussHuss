#include "Editor.h"

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(1500, 900, "Raylib 3D Editor");
    SetWindowMinSize(1280, 720);
    SetTargetFPS(60);
    SetExitKey(KEY_NULL);   // Esc deselects instead of quitting

    {
        Editor editor;
        editor.Init();
        while (!WindowShouldClose()) editor.Frame();
        editor.Shutdown();
    }
    CloseWindow();
    return 0;
}
