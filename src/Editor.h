#pragma once
#include "Common.h"
#include "Gizmo.h"
#include "Scene.h"
#include "Ui.h"

class Editor {
public:
    void Init();
    void Shutdown();
    void Frame();

private:
    struct Layout { Rectangle toolbar, status, hierarchy, inspector, assets, viewport; };
    struct Snapshot { std::vector<Object> objects; int selected = -1; };
    struct OrbitCam { Vector3 target{0, 0.5f, 0}; float yaw = 0.8f, pitch = 0.45f, dist = 9.0f; };

    Ui ui;
    Scene scene;
    Gizmo gizmo;
    Layout L{};
    OrbitCam orbit;
    RenderTexture2D vpTex{};

    bool showGrid = true, camDrag = false, editUndoOpen = false;
    std::vector<Snapshot> undoStack, redoStack;
    std::vector<std::string> assetFiles;
    std::string baseDir, assetsDir, fontsDir, scenesDir, scenePath;
    std::string status;
    double statusTime = -100.0;
    float hierScroll = 0.f, assetScroll = 0.f;

    // setup / files
    void RefreshAssets();
    void ImportFile(const std::string& path);
    void AddPrimitive(ObjType t);
    void AddModel(const std::string& path);
    void DuplicateSelected();
    void DeleteSelected();
    void NewScene();
    void SaveScene();
    void LoadScene();
    void FocusSelected();
    void SetStatus(const std::string& s);

    // undo / redo
    Snapshot MakeSnapshot() const;
    void Restore(const Snapshot& s);
    void PushUndo();
    void DoUndo();
    void DoRedo();

    // per-frame
    void ComputeLayout();
    void HandleDroppedFiles();
    void HandleShortcuts();
    void HandleViewportInput();
    Camera3D BuildCamera() const;
    void RenderViewport();

    void DrawViewportOverlay();
    void DrawToolbar();
    void DrawHierarchy();
    void DrawInspector();
    void DrawAssets();
    void DrawStatusBar();
    bool Vec3Row(float x, float& y, float w, const char* title, Vector3& v, float speed, float lo, float hi);
};
