#include "Editor.h"

namespace {
const Color kDim = kTheme.textDim;

bool Differs(const Object& a, const Object& b) {
    return a.name != b.name || a.visible != b.visible || a.tint.r != b.tint.r || a.tint.g != b.tint.g ||
           a.tint.b != b.tint.b || a.tint.a != b.tint.a ||
           std::memcmp(&a.position, &b.position, sizeof(Vector3)) != 0 ||
           std::memcmp(&a.rotation, &b.rotation, sizeof(Quaternion)) != 0 ||
           std::memcmp(&a.scale, &b.scale, sizeof(Vector3)) != 0;
}
}  // namespace

// ------------------------------------------------------------ lifecycle ----
void Editor::Init() {
    // Find the project folder: next to the working dir, or next to / above the executable.
    std::string app = GetApplicationDirectory();
    if (!app.empty() && app.back() != '/' && app.back() != '\\') app += '/';
    const std::string bases[] = {"", app, app + "../"};
    baseDir = "";
    for (const auto& b : bases) {
        std::error_code ec;
        if (fs::exists(b + "fonts", ec) || fs::exists(b + "assets", ec) || fs::exists(b + "Makefile", ec)) {
            baseDir = b;
            break;
        }
    }
    fontsDir = baseDir + "fonts";
    assetsDir = baseDir + "assets";
    scenesDir = baseDir + "scenes";
    std::error_code ec;
    fs::create_directories(fontsDir, ec);
    fs::create_directories(assetsDir, ec);
    fs::create_directories(scenesDir, ec);
    scenePath = scenesDir + "/untitled.scene";

    ui.LoadFonts(fontsDir);
    scene.Init();
    RefreshAssets();

    // Small starter scene.
    int f = scene.Add(ObjType::Plane, "", "Ground");
    scene.objects[f].scale = Vector3{12, 1, 12};
    scene.objects[f].tint = Color{120, 124, 132, 255};
    int c = scene.Add(ObjType::Cube, "", "Cube");
    scene.objects[c].position = Vector3{-1.5f, 0.5f, 0};
    scene.objects[c].tint = Color{220, 110, 90, 255};
    int s = scene.Add(ObjType::Sphere, "", "Sphere");
    scene.objects[s].position = Vector3{1.5f, 0.5f, 0};
    scene.objects[s].tint = Color{100, 170, 230, 255};
    scene.selected = c;

    SetStatus(ui.fontsOk ? "Ready. Drop a .glb file on the window or click one in the Assets panel."
                         : ui.fontMessage);
}

void Editor::Shutdown() {
    if (vpTex.id) UnloadRenderTexture(vpTex);
    scene.Shutdown();
    ui.UnloadFonts();
}

void Editor::SetStatus(const std::string& s) {
    status = s;
    statusTime = GetTime();
}

void Editor::Frame() {
    ui.Begin();
    ComputeLayout();
    HandleDroppedFiles();
    HandleShortcuts();
    HandleViewportInput();
    RenderViewport();

    BeginDrawing();
    ClearBackground(kTheme.bg);
    if (vpTex.id) {
        Rectangle src{0, 0, (float)vpTex.texture.width, -(float)vpTex.texture.height};
        DrawTexturePro(vpTex.texture, src, L.viewport, Vector2{0, 0}, 0.f, WHITE);
    }
    DrawViewportOverlay();
    DrawHierarchy();
    DrawInspector();
    DrawAssets();
    DrawToolbar();
    DrawStatusBar();
    ui.End();
    EndDrawing();
}

void Editor::ComputeLayout() {
    float W = (float)GetScreenWidth(), H = (float)GetScreenHeight();
    const float tb = 40, sb = 26, left = 250, right = 310, assetsH = 150;
    L.toolbar = Rectangle{0, 0, W, tb};
    L.status = Rectangle{0, H - sb, W, sb};
    L.hierarchy = Rectangle{0, tb, left, H - tb - sb};
    L.inspector = Rectangle{W - right, tb, right, H - tb - sb};
    float cw = W - left - right;
    L.assets = Rectangle{left, H - sb - assetsH, cw, assetsH};
    L.viewport = Rectangle{left, tb, cw, H - tb - sb - assetsH};
}

// ---------------------------------------------------------------- files ----
void Editor::RefreshAssets() {
    assetFiles.clear();
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(assetsDir, ec)) {
        if (!e.is_regular_file(ec)) continue;
        std::string ext = ToLower(e.path().extension().string());
        if (ext == ".glb" || ext == ".gltf") assetFiles.push_back(e.path().filename().string());
    }
    std::sort(assetFiles.begin(), assetFiles.end());
}

void Editor::ImportFile(const std::string& path) {
    std::string ext = ToLower(fs::path(path).extension().string());
    if (ext != ".glb" && ext != ".gltf") {
        SetStatus("Unsupported file type: " + fs::path(path).filename().string() + " (use .glb)");
        return;
    }
    if (ext == ".glb") {
        // Copy into assets/ so the scene stays portable.
        std::string dest = assetsDir + "/" + fs::path(path).filename().string();
        std::error_code ec;
        if (!fs::equivalent(path, dest, ec)) {
            fs::copy_file(path, dest, fs::copy_options::overwrite_existing, ec);
            if (ec) { SetStatus("Could not copy into assets/: " + ec.message()); dest = path; }
        }
        AddModel(dest);
    } else {
        AddModel(path);   // .gltf keeps its original location (it references sidecar files)
    }
    RefreshAssets();
}

void Editor::AddModel(const std::string& rawPath) {
    std::string path = rawPath;
    std::replace(path.begin(), path.end(), '\\', '/');
    if (!FileExists(path.c_str())) { SetStatus("File not found: " + path); return; }
    PushUndo();
    int i = scene.Add(ObjType::Model, path, fs::path(path).stem().string());
    scene.objects[i].position = orbit.target;
    scene.selected = i;
    ModelEntry* e = scene.Entry(scene.objects[i]);
    if (e) SetStatus("Loaded " + path + "  (" + std::to_string(e->meshes) + " meshes, " +
                     std::to_string(e->triangles) + " triangles)");
    else SetStatus("Failed to load model: " + path);
}

void Editor::AddPrimitive(ObjType t) {
    PushUndo();
    int i = scene.Add(t);
    scene.objects[i].position = orbit.target;
    if (t == ObjType::Plane) scene.objects[i].position.y = 0.f;
    scene.selected = i;
}

void Editor::DuplicateSelected() {
    Object* o = scene.Selected();
    if (!o) return;
    PushUndo();
    Object copy = *o;
    copy.position.x += 0.5f;
    copy.position.z += 0.5f;
    scene.selected = scene.AddCopy(copy);
}

void Editor::DeleteSelected() {
    if (!scene.Selected()) return;
    PushUndo();
    scene.objects.erase(scene.objects.begin() + scene.selected);
    scene.selected = -1;
}

void Editor::NewScene() {
    PushUndo();
    scene.Clear();
    SetStatus("New scene");
}

void Editor::SaveScene() {
    SetStatus(scene.Save(scenePath) ? "Saved " + scenePath : "Failed to save " + scenePath);
}

void Editor::LoadScene() {
    if (!fs::exists(scenePath)) { SetStatus("No scene file at " + scenePath); return; }
    PushUndo();
    if (scene.Load(scenePath)) SetStatus("Loaded " + scenePath);
    else SetStatus("Failed to load " + scenePath);
}

void Editor::FocusSelected() {
    Object* o = scene.Selected();
    if (!o) { orbit.target = Vector3{0, 0.5f, 0}; return; }
    Vector3 c[8];
    scene.WorldCorners(*o, c);
    Vector3 mn = c[0], mx = c[0];
    for (int i = 1; i < 8; ++i) { mn = Vector3Min(mn, c[i]); mx = Vector3Max(mx, c[i]); }
    orbit.target = Vector3Scale(Vector3Add(mn, mx), 0.5f);
    float radius = Vector3Distance(mn, mx) * 0.5f;
    orbit.dist = Clamp(radius * 3.0f, 1.5f, 500.f);
}

// ------------------------------------------------------------ undo/redo ----
Editor::Snapshot Editor::MakeSnapshot() const { return Snapshot{scene.objects, scene.selected}; }

void Editor::Restore(const Snapshot& s) {
    scene.objects = s.objects;
    scene.selected = s.selected;
}

void Editor::PushUndo() {
    undoStack.push_back(MakeSnapshot());
    if (undoStack.size() > 100) undoStack.erase(undoStack.begin());
    redoStack.clear();
}

void Editor::DoUndo() {
    if (undoStack.empty()) { SetStatus("Nothing to undo"); return; }
    redoStack.push_back(MakeSnapshot());
    Restore(undoStack.back());
    undoStack.pop_back();
    SetStatus("Undo");
}

void Editor::DoRedo() {
    if (redoStack.empty()) { SetStatus("Nothing to redo"); return; }
    undoStack.push_back(MakeSnapshot());
    Restore(redoStack.back());
    redoStack.pop_back();
    SetStatus("Redo");
}

// ---------------------------------------------------------------- input ----
void Editor::HandleDroppedFiles() {
    if (!IsFileDropped()) return;
    FilePathList files = LoadDroppedFiles();
    for (unsigned i = 0; i < files.count; ++i) ImportFile(files.paths[i]);
    UnloadDroppedFiles(files);
}

void Editor::HandleShortcuts() {
    if (ui.Capturing()) return;
    bool ctrl = CtrlDown();

    if (ctrl) {
        if (IsKeyPressed(KEY_Z)) { if (ShiftDown()) DoRedo(); else DoUndo(); }
        if (IsKeyPressed(KEY_Y)) DoRedo();
        if (IsKeyPressed(KEY_D)) DuplicateSelected();
        if (IsKeyPressed(KEY_S)) SaveScene();
        if (IsKeyPressed(KEY_O)) LoadScene();
        if (IsKeyPressed(KEY_N)) NewScene();
        return;
    }
    if (IsKeyPressed(KEY_W)) gizmo.mode = GizmoMode::Translate;
    if (IsKeyPressed(KEY_E)) gizmo.mode = GizmoMode::Rotate;
    if (IsKeyPressed(KEY_R)) gizmo.mode = GizmoMode::Scale;
    if (IsKeyPressed(KEY_Q)) gizmo.local = !gizmo.local;
    if (IsKeyPressed(KEY_G)) showGrid = !showGrid;
    if (IsKeyPressed(KEY_F)) FocusSelected();
    if (IsKeyPressed(KEY_HOME)) orbit = OrbitCam{};
    if (IsKeyPressed(KEY_F5)) RefreshAssets();
    if (IsKeyPressed(KEY_DELETE)) DeleteSelected();
    if (IsKeyPressed(KEY_ESCAPE)) scene.selected = -1;
}

Camera3D Editor::BuildCamera() const {
    Camera3D c{};
    Vector3 off{std::cos(orbit.pitch) * std::sin(orbit.yaw), std::sin(orbit.pitch),
                std::cos(orbit.pitch) * std::cos(orbit.yaw)};
    c.position = Vector3Add(orbit.target, Vector3Scale(off, orbit.dist));
    c.target = orbit.target;
    c.up = Vector3{0, 1, 0};
    c.fovy = 45.0f;
    c.projection = CAMERA_PERSPECTIVE;
    return c;
}

void Editor::HandleViewportInput() {
    bool inVp = CheckCollisionPointRec(ui.mouse, L.viewport);
    bool busy = ui.Capturing();
    Vector2 md = GetMouseDelta();
    float wheel = GetMouseWheelMove();

    // --- orbit / pan / zoom ---
    bool camBtn = IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) || IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE);
    if (!camDrag && inVp && !busy && !gizmo.IsDragging() && camBtn) camDrag = true;
    if (camDrag) {
        if (!IsMouseButtonDown(MOUSE_BUTTON_RIGHT) && !IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)) {
            camDrag = false;
        } else if (ShiftDown()) {
            Camera3D cam = BuildCamera();
            Vector3 fwd = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
            Vector3 right = Vector3Normalize(Vector3CrossProduct(fwd, Vector3{0, 1, 0}));
            Vector3 up = Vector3CrossProduct(right, fwd);
            float upp = 2.0f * orbit.dist * std::tan(cam.fovy * 0.5f * DEG2RAD) / std::max(1.f, L.viewport.height);
            orbit.target = Vector3Add(orbit.target, Vector3Add(Vector3Scale(right, -md.x * upp), Vector3Scale(up, md.y * upp)));
        } else {
            orbit.yaw -= md.x * 0.008f;
            orbit.pitch = Clamp(orbit.pitch + md.y * 0.008f, -1.5f, 1.5f);
        }
    }
    if (inVp && !busy && !gizmo.IsDragging() && wheel != 0.f)
        orbit.dist = Clamp(orbit.dist * std::pow(0.88f, wheel), 0.3f, 500.f);

    // --- gizmo + picking ---
    Camera3D cam = BuildCamera();
    Ray ray = GetScreenToWorldRayEx(Vector2{ui.mouse.x - L.viewport.x, ui.mouse.y - L.viewport.y}, cam,
                                    (int)L.viewport.width, (int)L.viewport.height);
    bool consumed = false;
    Object* sel = scene.Selected();
    if (sel && sel->visible && !camDrag) {
        GizmoEvent ev = gizmo.Update(cam, ray, ui.mouse, *sel, inVp && !busy);
        if (ev.began) PushUndo();   // snapshot is taken before the object is modified
        consumed = ev.consumed;
    }
    if (!consumed && inVp && !busy && !camDrag && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        scene.selected = scene.Pick(ray);
}

// ------------------------------------------------------------- viewport ----
void Editor::RenderViewport() {
    int w = (int)L.viewport.width, h = (int)L.viewport.height;
    if (w < 8 || h < 8) return;
    if (!vpTex.id || vpTex.texture.width != w || vpTex.texture.height != h) {
        if (vpTex.id) UnloadRenderTexture(vpTex);
        vpTex = LoadRenderTexture(w, h);
        SetTextureFilter(vpTex.texture, TEXTURE_FILTER_BILINEAR);
    }
    Camera3D cam = BuildCamera();

    BeginTextureMode(vpTex);
    ClearBackground(Color{46, 49, 56, 255});
    BeginMode3D(cam);
    if (showGrid) {
        DrawGrid(40, 1.0f);
        DrawLine3D(Vector3{-20, 0.002f, 0}, Vector3{20, 0.002f, 0}, Color{200, 60, 60, 255});
        DrawLine3D(Vector3{0, 0.002f, -20}, Vector3{0, 0.002f, 20}, Color{60, 100, 220, 255});
    }
    scene.DrawAll();

    Object* sel = scene.Selected();
    if (sel && sel->visible) {
        Vector3 c[8];
        scene.WorldCorners(*sel, c);
        for (int i = 0; i < 8; ++i)
            for (int bit : {1, 2, 4})
                if (!(i & bit)) DrawLine3D(c[i], c[i | bit], kTheme.accent);

        rlDrawRenderBatchActive();
        rlDisableDepthTest();
        gizmo.Draw(cam, *sel);
        rlDrawRenderBatchActive();
        rlEnableDepthTest();
    }
    EndMode3D();
    EndTextureMode();
}

void Editor::DrawViewportOverlay() {
    Rectangle vp = L.viewport;
    BeginScissorMode((int)vp.x, (int)vp.y, (int)vp.width, (int)vp.height);
    DrawRectangle((int)vp.x, (int)(vp.y + vp.height - 30), (int)vp.width, 30, Color{20, 21, 24, 150});
    ui.Text("RMB orbit   Shift+RMB pan   Wheel zoom   F focus   W/E/R move/rotate/scale   Q local/world   Ctrl snap",
            vp.x + 10, vp.y + vp.height - 26, kDim);
    if (!ui.fontsOk) ui.Text(ui.fontMessage, vp.x + 10, vp.y + 8, kTheme.warn);
    EndScissorMode();
    DrawRectangleLinesEx(vp, 1, kTheme.border);
}

// -------------------------------------------------------------- toolbar ----
void Editor::DrawToolbar() {
    DrawRectangleRec(L.toolbar, kTheme.header);
    DrawRectangle(0, (int)L.toolbar.height - 1, (int)L.toolbar.width, 1, kTheme.border);

    float x = 8, y = 6, h = 28, gap = 6;
    auto btn = [&](const std::string& label, bool toggled = false) {
        float w = ui.TextWidth(label, true) + 18;   // measured bold so toggling never shifts the layout
        Rectangle r{x, y, w, h};
        x += w + gap;
        return ui.Button(r, label, toggled);
    };
    auto sep = [&]() {
        DrawRectangle((int)x + 2, (int)y + 2, 1, (int)h - 4, kTheme.border);
        x += 12;
    };

    if (btn("New")) NewScene();
    if (btn("Open")) LoadScene();
    if (btn("Save")) SaveScene();
    sep();
    if (btn("Move", gizmo.mode == GizmoMode::Translate)) gizmo.mode = GizmoMode::Translate;
    if (btn("Rotate", gizmo.mode == GizmoMode::Rotate)) gizmo.mode = GizmoMode::Rotate;
    if (btn("Scale", gizmo.mode == GizmoMode::Scale)) gizmo.mode = GizmoMode::Scale;
    sep();
    if (btn(gizmo.local ? "Local" : "World")) gizmo.local = !gizmo.local;
    if (btn("Snap", gizmo.snap)) gizmo.snap = !gizmo.snap;
    if (btn("Grid", showGrid)) showGrid = !showGrid;
    sep();
    if (btn("+ Cube")) AddPrimitive(ObjType::Cube);
    if (btn("+ Sphere")) AddPrimitive(ObjType::Sphere);
    if (btn("+ Cylinder")) AddPrimitive(ObjType::Cylinder);
    if (btn("+ Plane")) AddPrimitive(ObjType::Plane);
    sep();
    if (btn("Dup")) DuplicateSelected();
    if (btn("Del")) DeleteSelected();
}

// ------------------------------------------------------------ hierarchy ----
void Editor::DrawHierarchy() {
    Rectangle r = L.hierarchy;
    ui.Panel(r, ("Hierarchy (" + std::to_string(scene.objects.size()) + ")").c_str());

    Rectangle list{r.x + 1, r.y + Ui::kHeaderH, r.width - 2, r.height - Ui::kHeaderH - 1};
    const float rowH = 28.f;
    float content = rowH * (float)scene.objects.size();
    float maxScroll = std::max(0.f, content - list.height);
    if (CheckCollisionPointRec(ui.mouse, list)) hierScroll -= GetMouseWheelMove() * rowH * 2.f;
    hierScroll = Clamp(hierScroll, 0.f, maxScroll);

    BeginScissorMode((int)list.x, (int)list.y, (int)list.width, (int)list.height);
    ui.clip = list;
    for (int i = 0; i < (int)scene.objects.size(); ++i) {
        Object& o = scene.objects[i];
        Rectangle row{list.x, list.y + i * rowH - hierScroll, list.width, rowH};
        if (row.y + row.height < list.y || row.y > list.y + list.height) continue;

        bool sel = (i == scene.selected);
        bool hover = ui.Hover(row);
        if (sel) DrawRectangleRec(row, Color{54, 108, 190, 255});
        else if (hover) DrawRectangleRec(row, kTheme.widgetHover);

        Rectangle eye{row.x + 8, row.y + 6, 16, 16};
        bool overEye = ui.Hover(eye);
        ui.Checkbox(eye, "vis", o.visible);

        std::string tag = ObjTypeName(o.type);
        float tagW = ui.TextWidth(tag);
        float nameMax = row.width - 40 - tagW - 16;
        ui.Text(ui.Fit(o.name, nameMax, sel), row.x + 34, row.y + (rowH - ui.size) * 0.5f, kTheme.text, sel);
        ui.Text(tag, row.x + row.width - tagW - 10, row.y + (rowH - ui.size) * 0.5f, sel ? kTheme.text : kDim);

        if (ui.pressed && hover && !overEye) scene.selected = i;
    }
    ui.clip = Rectangle{0, 0, 1e7f, 1e7f};
    EndScissorMode();

    if (scene.objects.empty())
        ui.Text("Scene is empty.", r.x + 12, r.y + Ui::kHeaderH + 12, kDim);
}

// ------------------------------------------------------------ inspector ----
bool Editor::Vec3Row(float x, float& y, float w, const char* title, Vector3& v, float speed, float lo, float hi) {
    ui.Text(title, x, y, kDim);
    y += 22;
    static const Color cols[3] = {{230, 70, 70, 255}, {90, 200, 90, 255}, {70, 120, 240, 255}};
    static const char* names[3] = {"x", "y", "z"};
    float fw = (w - 2 * 6) / 3.f;
    float* c[3] = {&v.x, &v.y, &v.z};
    bool changed = false;
    for (int i = 0; i < 3; ++i) {
        Rectangle fr{x + i * (fw + 6), y, fw, 26};
        std::string id = std::string(title) + names[i];
        changed |= ui.DragFloat(fr, id.c_str(), *c[i], speed, lo, hi);
        DrawRectangle((int)fr.x, (int)fr.y + 3, 3, (int)fr.height - 6, cols[i]);
    }
    y += 36;
    return changed;
}

void Editor::DrawInspector() {
    Rectangle r = L.inspector;
    ui.Panel(r, "Inspector");
    float x = r.x + 14, w = r.width - 28, y = r.y + Ui::kHeaderH + 14;

    if (!ui.down && !ui.Capturing()) editUndoOpen = false;

    Object* po = scene.Selected();
    if (!po) {
        ui.Text("Nothing selected.", x, y, kDim);
        y += 26;
        ui.Text("Click an object in the viewport", x, y, kDim);
        y += 20;
        ui.Text("or in the Hierarchy.", x, y, kDim);
        return;
    }
    Object& o = *po;
    Object before = o;

    ui.Text("Name", x, y, kDim);
    y += 22;
    ui.TextField(Rectangle{x, y, w, 28}, "name", o.name);
    y += 38;
    ui.Text(std::string("Type: ") + ObjTypeName(o.type), x, y, kDim);
    y += 28;

    ui.Text("Transform", x, y, kTheme.text, true);
    y += 26;
    Vec3Row(x, y, w, "Position", o.position, 0.02f, -1e6f, 1e6f);
    Vector3 euler = QuatToEulerDeg(o.rotation);
    if (Vec3Row(x, y, w, "Rotation (deg)", euler, 0.5f, -1e6f, 1e6f)) o.rotation = QuatFromEulerDeg(euler);
    Vec3Row(x, y, w, "Scale", o.scale, 0.01f, 0.001f, 1e4f);

    if (ui.Button(Rectangle{x, y, w, 26}, "Reset Transform")) {
        o.position = Vector3{0, 0, 0};
        o.rotation = Quaternion{0, 0, 0, 1};
        o.scale = Vector3{1, 1, 1};
    }
    y += 40;

    ui.Text("Appearance", x, y, kTheme.text, true);
    y += 26;
    ui.Text("Tint (RGBA)", x, y, kDim);
    y += 22;
    float col[4] = {(float)o.tint.r, (float)o.tint.g, (float)o.tint.b, (float)o.tint.a};
    float cw = (w - 3 * 6) / 4.f;
    bool tintChanged = false;
    for (int i = 0; i < 4; ++i)
        tintChanged |= ui.DragFloat(Rectangle{x + i * (cw + 6), y, cw, 26}, (std::string("tint") + (char)('0' + i)).c_str(),
                                    col[i], 1.0f, 0.f, 255.f);
    if (tintChanged)
        o.tint = Color{(unsigned char)col[0], (unsigned char)col[1], (unsigned char)col[2], (unsigned char)col[3]};
    y += 38;
    ui.Checkbox(Rectangle{x, y, 20, 20}, "visible", o.visible);
    ui.Text("Visible", x + 30, y + 1, kTheme.text);
    y += 36;

    if (o.type == ObjType::Model) {
        ui.Text("Model", x, y, kTheme.text, true);
        y += 26;
        ModelEntry* e = scene.Entry(o);
        ui.Text(ui.Fit(o.modelPath, w), x, y, kDim);
        y += 22;
        if (!e) {
            ui.Text("File missing or failed to load.", x, y, kTheme.warn);
            y += 22;
        } else {
            auto line = [&](const char* k, const std::string& v) {
                ui.Text(k, x, y, kDim);
                ui.Text(v, x + 110, y, kTheme.text);
                y += 20;
            };
            char sz[96];
            snprintf(sz, sizeof sz, "%.2f x %.2f x %.2f", e->bounds.max.x - e->bounds.min.x,
                     e->bounds.max.y - e->bounds.min.y, e->bounds.max.z - e->bounds.min.z);
            line("Meshes", std::to_string(e->meshes));
            line("Materials", std::to_string(e->materials));
            line("Vertices", std::to_string(e->vertices));
            line("Triangles", std::to_string(e->triangles));
            line("Animations", std::to_string(e->animations));
            line("Size", sz);
        }
    }

    // One undo step per continuous edit (a drag, or a whole rename).
    if (Differs(before, o) && !editUndoOpen) {
        Snapshot s = MakeSnapshot();
        s.objects[scene.selected] = before;
        undoStack.push_back(s);
        if (undoStack.size() > 100) undoStack.erase(undoStack.begin());
        redoStack.clear();
        editUndoOpen = true;
    }
}

// --------------------------------------------------------------- assets ----
void Editor::DrawAssets() {
    Rectangle r = L.assets;
    ui.Panel(r, "Assets (assets/*.glb)");
    if (ui.Button(Rectangle{r.x + r.width - 92, r.y + 4, 84, 22}, "Refresh")) RefreshAssets();

    Rectangle list{r.x + 1, r.y + Ui::kHeaderH, r.width - 2, r.height - Ui::kHeaderH - 1};
    if (assetFiles.empty()) {
        ui.Text("No models yet. Drop a .glb file onto the window, or copy it into the assets/ folder.",
                r.x + 12, r.y + Ui::kHeaderH + 14, kDim);
        return;
    }

    const float tw = 190, th = 32, gap = 8, pad = 10;
    int cols = std::max(1, (int)((list.width - pad) / (tw + gap)));
    int rows = ((int)assetFiles.size() + cols - 1) / cols;
    float content = pad + rows * (th + gap);
    float maxScroll = std::max(0.f, content - list.height);
    if (CheckCollisionPointRec(ui.mouse, list)) assetScroll -= GetMouseWheelMove() * (th + gap);
    assetScroll = Clamp(assetScroll, 0.f, maxScroll);

    BeginScissorMode((int)list.x, (int)list.y, (int)list.width, (int)list.height);
    ui.clip = list;
    for (int i = 0; i < (int)assetFiles.size(); ++i) {
        int cx = i % cols, cy = i / cols;
        Rectangle t{list.x + pad + cx * (tw + gap), list.y + pad + cy * (th + gap) - assetScroll, tw, th};
        if (t.y + t.height < list.y || t.y > list.y + list.height) continue;
        if (ui.Button(t, assetFiles[i])) AddModel(assetsDir + "/" + assetFiles[i]);
    }
    ui.clip = Rectangle{0, 0, 1e7f, 1e7f};
    EndScissorMode();
}

// --------------------------------------------------------------- status ----
void Editor::DrawStatusBar() {
    Rectangle r = L.status;
    DrawRectangleRec(r, kTheme.header);
    DrawRectangle(0, (int)r.y, (int)r.width, 1, kTheme.border);

    const char* modeName = gizmo.mode == GizmoMode::Translate ? "Move"
                         : gizmo.mode == GizmoMode::Rotate    ? "Rotate" : "Scale";
    std::string right = std::string(modeName) + " | " + (gizmo.local ? "Local" : "World") +
                        ((gizmo.snap) ? " | Snap" : "") + " | " + std::to_string(GetFPS()) + " FPS";
    float rw = ui.TextWidth(right);
    ui.Text(right, r.x + r.width - rw - 12, r.y + (r.height - ui.size) * 0.5f, kDim);

    std::string left = (GetTime() - statusTime < 8.0 || !ui.fontsOk)
                           ? status
                           : "Ctrl+Z/Y undo  |  Ctrl+D duplicate  |  Ctrl+S/O save/open  |  Del delete  |  Esc deselect";
    ui.Text(ui.Fit(left, r.width - rw - 40), r.x + 12, r.y + (r.height - ui.size) * 0.5f,
            ui.fontsOk ? kTheme.text : kTheme.warn);
}
