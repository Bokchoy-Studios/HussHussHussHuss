# Raylib 3D Editor

A small 3D scene editor for a game engine, written in C++17 with raylib.

## Features
* Viewport with orbit / pan / zoom camera, grid, lit shading, selection outline
* **Gizmo**: move / rotate / scale, world or local space, constant on-screen size, snapping (toolbar "Snap" or hold Ctrl)
* **GLB loading**: asset browser (`assets/`), drag & drop `.glb` onto the window, model info in the inspector (meshes, materials, vertices, triangles, animation count, size)
* Primitives: cube, sphere, cylinder, plane
* Hierarchy (select, show/hide), Inspector (rename, drag-or-type numeric fields, tint, reset)
* Undo / redo, duplicate, delete
* Scene save / load (`scenes/untitled.scene`, plain text)
* Fonts loaded from `fonts/` (see below)

## Build
Requires a C++17 compiler, `make` and raylib 5.x.

    make raylib      # optional: downloads and builds raylib 5.5 into third_party/
    make             # builds bin/editor
    make run         # build + run (run from the project root so fonts/ and assets/ are found)

raylib is found via `RAYLIB_PATH=...`, `third_party/raylib`, `pkg-config`, or a system `-lraylib`.
On Linux `make raylib` needs: `libgl1-mesa-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev`.
Works on Linux, macOS and Windows (MinGW / MSYS2).

## Fonts (`fonts/`)
Put **exactly two** `.ttf` files there: a regular one and a bold one. Exactly one file name must contain
`bold` (e.g. `Inter-Regular.ttf` + `Inter-Bold.ttf`). Bold is only used for emphasis (titles, section headers,
selected / active items). With anything else the editor falls back to raylib's built-in font and warns you.

## Controls
| Action | Input |
|---|---|
| Orbit / pan / zoom | RMB (or MMB) drag / Shift+RMB drag / mouse wheel |
| Select | LMB click (click empty space to deselect, Esc also deselects) |
| Gizmo mode | W move, E rotate, R scale |
| World / local axes | Q |
| Snap | toolbar "Snap" or hold Ctrl while dragging (0.5 units / 15 deg / 0.1 scale) |
| Focus selection / reset camera | F / Home |
| Toggle grid | G |
| Undo / redo | Ctrl+Z / Ctrl+Y (or Ctrl+Shift+Z) |
| Duplicate / delete | Ctrl+D / Del |
| Save / open / new scene | Ctrl+S / Ctrl+O / Ctrl+N |
| Refresh asset list | F5 |
| Edit a number | drag it (Shift = fine), or click it and type, Enter to confirm |

## Layout
    src/Editor.*   layout, input, panels, undo, file handling
    src/Gizmo.*    ray-based move/rotate/scale gizmo
    src/Scene.*    objects, model cache, lighting shader, picking, save/load
    src/Ui.*       tiny immediate-mode UI + font loading
    fonts/ assets/ scenes/

## Notes / next steps
* Imported `.glb` files are copied to `assets/`; a `.gltf` is referenced in place.
* Animations are counted but not played yet; the model cache is the natural place to add playback.
* To feed the scene to your engine, `Scene::Save/Load` (text, one object per line) is the simplest hook.
