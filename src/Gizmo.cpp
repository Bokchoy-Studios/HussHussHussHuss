#include "Gizmo.h"

namespace {
const Color kAxisCol[3] = {{230, 70, 70, 255}, {90, 200, 90, 255}, {70, 120, 240, 255}};
const Color kHot{255, 225, 70, 255};
constexpr float kRingR = 0.9f;   // rotation ring radius (fraction of gizmo size)

Vector3 UnitAxis(int i) { return i == 0 ? Vector3{1, 0, 0} : (i == 1 ? Vector3{0, 1, 0} : Vector3{0, 0, 1}); }
float& Comp(Vector3& v, int i) { return i == 0 ? v.x : (i == 1 ? v.y : v.z); }

// Parameter s such that p + s*u (|u| = 1) is the point on that line closest to the ray.
float LineRayParam(Vector3 p, Vector3 u, const Ray& r) {
    Vector3 w0 = Vector3Subtract(p, r.position);
    float b = Vector3DotProduct(u, r.direction);
    float d = Vector3DotProduct(u, w0);
    float e = Vector3DotProduct(r.direction, w0);
    float denom = 1.0f - b * b;
    if (denom < 1e-5f) return 0.f;   // line parallel to the ray
    return (b * e - d) / denom;
}

float RayPointDistance(const Ray& r, Vector3 p) {
    float t = std::max(0.f, Vector3DotProduct(r.direction, Vector3Subtract(p, r.position)));
    Vector3 q = Vector3Add(r.position, Vector3Scale(r.direction, t));
    return Vector3Distance(p, q);
}

float RaySegmentDistance(const Ray& r, Vector3 a, Vector3 b) {
    Vector3 u = Vector3Subtract(b, a);
    float len = Vector3Length(u);
    if (len < 1e-6f) return RayPointDistance(r, a);
    u = Vector3Scale(u, 1.0f / len);
    float s = Clamp(LineRayParam(a, u, r), 0.f, len);
    return RayPointDistance(r, Vector3Add(a, Vector3Scale(u, s)));
}

bool RayPlane(const Ray& r, Vector3 point, Vector3 n, Vector3* out) {
    float denom = Vector3DotProduct(n, r.direction);
    if (std::fabs(denom) < 1e-5f) return false;
    float t = Vector3DotProduct(n, Vector3Subtract(point, r.position)) / denom;
    if (t < 0.f) return false;
    *out = Vector3Add(r.position, Vector3Scale(r.direction, t));
    return true;
}
}  // namespace

float Gizmo::Size(const Camera3D& cam, Vector3 pos) { return Vector3Distance(cam.position, pos) * 0.14f; }

void Gizmo::Axes(const Object& o, Vector3 out[3]) const {
    bool useLocal = local || mode == GizmoMode::Scale;
    for (int i = 0; i < 3; ++i)
        out[i] = useLocal ? Vector3Normalize(Vector3RotateByQuaternion(UnitAxis(i), o.rotation)) : UnitAxis(i);
}

int Gizmo::HitTest(const Camera3D& cam, const Ray& ray, const Object& o) const {
    float size = Size(cam, o.position);
    float tol = size * 0.09f;
    Vector3 ax[3];
    Axes(o, ax);
    int best = -1;
    float bestD = 1e30f;

    if (mode == GizmoMode::Rotate) {
        for (int i = 0; i < 3; ++i) {
            Vector3 hit;
            if (!RayPlane(ray, o.position, ax[i], &hit)) continue;
            float d = std::fabs(Vector3Distance(hit, o.position) - size * kRingR);
            if (d < tol && d < bestD) { bestD = d; best = i; }
        }
        return best;
    }

    for (int i = 0; i < 3; ++i) {
        Vector3 tip = Vector3Add(o.position, Vector3Scale(ax[i], size));
        float d = RaySegmentDistance(ray, o.position, tip);
        if (d < tol && d < bestD) { bestD = d; best = i; }
    }
    if (mode == GizmoMode::Scale) {
        float cd = RayPointDistance(ray, o.position);
        if (cd < size * 0.13f && (best < 0 || cd * 0.5f < bestD)) { best = 3; bestD = cd * 0.5f; }
    }
    return best;
}

void Gizmo::Begin(const Camera3D& cam, const Ray& ray, Vector2 mouse, const Object& o) {
    Axes(o, basis);
    active = hot;
    dragSize = Size(cam, o.position);
    startPos = o.position;
    startRot = o.rotation;
    startScale = o.scale;
    startMouse = mouse;

    if (mode == GizmoMode::Rotate) {
        Vector3 hit;
        if (!RayPlane(ray, o.position, basis[active], &hit)) { active = -1; return; }
        Vector3 d = Vector3Subtract(hit, o.position);
        if (Vector3Length(d) < 1e-4f) { active = -1; return; }
        v0 = Vector3Normalize(d);
    } else if (active < 3) {
        s0 = LineRayParam(o.position, basis[active], ray);
    }
}

void Gizmo::ApplyDrag(const Ray& ray, Vector2 mouse, Object& o) {
    bool snapNow = snap || CtrlDown();
    switch (mode) {
        case GizmoMode::Translate: {
            float d = LineRayParam(startPos, basis[active], ray) - s0;
            if (snapNow) d = std::round(d / snapMove) * snapMove;
            o.position = Vector3Add(startPos, Vector3Scale(basis[active], d));
        } break;

        case GizmoMode::Rotate: {
            Vector3 hit;
            if (!RayPlane(ray, startPos, basis[active], &hit)) return;
            Vector3 d = Vector3Subtract(hit, startPos);
            if (Vector3Length(d) < 1e-4f) return;
            Vector3 v1 = Vector3Normalize(d);
            float ang = atan2f(Vector3DotProduct(Vector3CrossProduct(v0, v1), basis[active]),
                               Vector3DotProduct(v0, v1));
            if (snapNow) ang = std::round(ang * RAD2DEG / snapRot) * snapRot * DEG2RAD;
            Quaternion dq = QuaternionFromAxisAngle(basis[active], ang);
            o.rotation = QuaternionNormalize(QuaternionMultiply(dq, startRot));
        } break;

        case GizmoMode::Scale: {
            Vector3 sc = startScale;
            if (active == 3) {
                float f = 1.0f + ((mouse.x - startMouse.x) - (mouse.y - startMouse.y)) / 200.0f;
                for (int i = 0; i < 3; ++i) Comp(sc, i) = std::max(0.001f, Comp(startScale, i) * f);
            } else {
                float f = 1.0f + (LineRayParam(startPos, basis[active], ray) - s0) / dragSize;
                Comp(sc, active) = std::max(0.001f, Comp(startScale, active) * f);
            }
            if (snapNow) {
                for (int i = 0; i < 3; ++i)
                    Comp(sc, i) = std::max(snapScale, std::round(Comp(sc, i) / snapScale) * snapScale);
            }
            o.scale = sc;
        } break;
    }
}

GizmoEvent Gizmo::Update(const Camera3D& cam, const Ray& ray, Vector2 mouse, Object& o, bool allowInput) {
    GizmoEvent ev;
    if (active >= 0) {
        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            active = -1;
            ev.ended = true;
            return ev;
        }
        ApplyDrag(ray, mouse, o);
        ev.consumed = true;
        return ev;
    }
    hot = -1;
    if (!allowInput) return ev;
    hot = HitTest(cam, ray, o);
    if (hot >= 0 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        Begin(cam, ray, mouse, o);
        ev.consumed = true;
        ev.began = active >= 0;
    }
    return ev;
}

void Gizmo::Draw(const Camera3D& cam, const Object& o) const {
    float size = active >= 0 ? dragSize : Size(cam, o.position);
    Vector3 ax[3];
    if (active >= 0) { for (int i = 0; i < 3; ++i) ax[i] = basis[i]; }
    else Axes(o, ax);
    int hl = active >= 0 ? active : hot;
    Vector3 p = o.position;

    rlDisableBackfaceCulling();
    for (int i = 0; i < 3; ++i) {
        Color col = (hl == i) ? kHot : kAxisCol[i];

        if (mode == GizmoMode::Rotate) {
            Vector3 helper = std::fabs(ax[i].y) < 0.9f ? Vector3{0, 1, 0} : Vector3{1, 0, 0};
            Vector3 u = Vector3Normalize(Vector3CrossProduct(ax[i], helper));
            Vector3 v = Vector3CrossProduct(ax[i], u);
            const int N = 48;
            float R = size * kRingR;
            Vector3 prev = Vector3Add(p, Vector3Scale(u, R));
            for (int k = 1; k <= N; ++k) {
                float t = (float)k / N * 2.0f * PI;
                Vector3 pt = Vector3Add(p, Vector3Add(Vector3Scale(u, std::cos(t) * R), Vector3Scale(v, std::sin(t) * R)));
                DrawCylinderEx(prev, pt, size * 0.012f, size * 0.012f, 4, col);
                prev = pt;
            }
            continue;
        }

        Vector3 tip = Vector3Add(p, Vector3Scale(ax[i], size));
        if (mode == GizmoMode::Translate) {
            Vector3 shaftEnd = Vector3Add(p, Vector3Scale(ax[i], size * 0.78f));
            DrawCylinderEx(p, shaftEnd, size * 0.014f, size * 0.014f, 6, col);
            DrawCylinderEx(shaftEnd, tip, size * 0.055f, 0.0f, 10, col);
        } else {  // Scale: shaft + block handle
            Vector3 shaftEnd = Vector3Add(p, Vector3Scale(ax[i], size * 0.92f));
            DrawCylinderEx(p, shaftEnd, size * 0.014f, size * 0.014f, 6, col);
            Vector3 b0 = Vector3Subtract(tip, Vector3Scale(ax[i], size * 0.05f));
            Vector3 b1 = Vector3Add(tip, Vector3Scale(ax[i], size * 0.05f));
            DrawCylinderEx(b0, b1, size * 0.06f, size * 0.06f, 8, col);
        }
    }
    if (mode == GizmoMode::Scale) DrawSphere(p, size * 0.07f, hl == 3 ? kHot : LIGHTGRAY);
    rlEnableBackfaceCulling();
}
