#pragma once
#include "Common.h"
#include "Scene.h"

enum class GizmoMode { Translate, Rotate, Scale };

struct GizmoEvent {
    bool began = false;     // a drag started this frame (push undo now)
    bool ended = false;     // a drag finished this frame
    bool consumed = false;  // the gizmo used this mouse press / is dragging (don't pick objects)
};

// Ray-based transform gizmo (move / rotate / scale), constant size on screen.
class Gizmo {
public:
    GizmoMode mode = GizmoMode::Translate;
    bool local = false;       // local-space axes (scale always uses local axes)
    bool snap = false;        // Ctrl also enables snapping while dragging
    float snapMove = 0.5f;    // world units
    float snapRot = 15.0f;    // degrees
    float snapScale = 0.1f;

    bool IsDragging() const { return active >= 0; }

    GizmoEvent Update(const Camera3D& cam, const Ray& ray, Vector2 mouse, Object& o, bool allowInput);
    void Draw(const Camera3D& cam, const Object& o) const;   // call with depth test disabled

private:
    int hot = -1;       // 0..2 axes, 3 = uniform scale centre
    int active = -1;
    Vector3 basis[3]{};
    Vector3 startPos{}, startScale{}, v0{};
    Quaternion startRot{0, 0, 0, 1};
    Vector2 startMouse{};
    float s0 = 0.f, dragSize = 1.f;

    static float Size(const Camera3D& cam, Vector3 pos);
    void Axes(const Object& o, Vector3 out[3]) const;
    int HitTest(const Camera3D& cam, const Ray& ray, const Object& o) const;
    void Begin(const Camera3D& cam, const Ray& ray, Vector2 mouse, const Object& o);
    void ApplyDrag(const Ray& ray, Vector2 mouse, Object& o);
};
