#include "Scene.h"

// ------------------------------------------------------------ lighting ----
static const char* kVS = R"(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;
uniform mat4 mvp;
uniform mat4 matNormal;
out vec2 fragTexCoord;
out vec4 fragColor;
out vec3 fragNormal;
void main() {
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    fragNormal = normalize(vec3(matNormal * vec4(vertexNormal, 0.0)));
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)";

static const char* kFS = R"(#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
in vec3 fragNormal;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform vec3 lightDir;
out vec4 finalColor;
void main() {
    vec4 base = texture(texture0, fragTexCoord) * colDiffuse * fragColor;
    vec3 n = normalize(fragNormal);
    float diff = max(dot(n, -normalize(lightDir)), 0.0);
    float hemi = 0.5 + 0.5 * n.y;
    vec3 light = vec3(0.30, 0.32, 0.38) * (0.45 + 0.55 * hemi) + vec3(1.0, 0.97, 0.92) * diff * 0.80;
    finalColor = vec4(base.rgb * light, base.a);
}
)";

// -------------------------------------------------------------- helpers ----
const char* ObjTypeName(ObjType t) {
    switch (t) {
        case ObjType::Cube: return "Cube";
        case ObjType::Sphere: return "Sphere";
        case ObjType::Cylinder: return "Cylinder";
        case ObjType::Plane: return "Plane";
        case ObjType::Model: return "GLB Model";
    }
    return "?";
}

Quaternion QuatFromEulerDeg(Vector3 d) {
    Quaternion qx = QuaternionFromAxisAngle(Vector3{1, 0, 0}, d.x * DEG2RAD);
    Quaternion qy = QuaternionFromAxisAngle(Vector3{0, 1, 0}, d.y * DEG2RAD);
    Quaternion qz = QuaternionFromAxisAngle(Vector3{0, 0, 1}, d.z * DEG2RAD);
    return QuaternionNormalize(QuaternionMultiply(qz, QuaternionMultiply(qy, qx)));
}

Vector3 QuatToEulerDeg(Quaternion q) {
    q = QuaternionNormalize(q);
    float x = q.x, y = q.y, z = q.z, w = q.w;
    float r20 = 2.f * (x * z - y * w);
    float b = asinf(Clamp(-r20, -1.f, 1.f));
    float a, c;
    if (std::fabs(r20) < 0.99999f) {
        a = atan2f(2.f * (y * z + x * w), 1.f - 2.f * (x * x + y * y));
        c = atan2f(2.f * (x * y + z * w), 1.f - 2.f * (y * y + z * z));
    } else {  // gimbal lock
        a = atan2f(-2.f * (y * z - x * w), 1.f - 2.f * (x * x + z * z));
        c = 0.f;
    }
    return Vector3{a * RAD2DEG, b * RAD2DEG, c * RAD2DEG};
}

// ---------------------------------------------------------------- scene ----
void Scene::Init() {
    lit = LoadShaderFromMemory(kVS, kFS);
    lit.locs[SHADER_LOC_MATRIX_NORMAL] = GetShaderLocation(lit, "matNormal");
    lit.locs[SHADER_LOC_COLOR_DIFFUSE] = GetShaderLocation(lit, "colDiffuse");
    lit.locs[SHADER_LOC_MAP_DIFFUSE] = GetShaderLocation(lit, "texture0");
    Vector3 dir = Vector3Normalize(Vector3{-0.45f, -1.0f, -0.30f});
    SetShaderValue(lit, GetShaderLocation(lit, "lightDir"), &dir, SHADER_UNIFORM_VEC3);
}

static void ReleaseEntry(ModelEntry& e) {
    if (!e.ok) return;
    // Materials share our lit shader, which Scene owns: detach it before UnloadModel.
    for (int i = 0; i < e.model.materialCount; ++i)
        e.model.materials[i].shader = Shader{rlGetShaderIdDefault(), rlGetShaderLocsDefault()};
    UnloadModel(e.model);
    e.ok = false;
}

void Scene::Shutdown() {
    for (auto& p : prims) ReleaseEntry(p);
    for (auto& kv : models) ReleaseEntry(kv.second);
    models.clear();
    if (lit.id) UnloadShader(lit);
    lit = Shader{};
}

int Scene::Add(ObjType type, const std::string& modelPath, const std::string& name) {
    Object o;
    o.id = nextId++;
    o.type = type;
    o.modelPath = modelPath;
    o.name = name.empty() ? (std::string(ObjTypeName(type)) + " " + std::to_string(o.id)) : name;
    objects.push_back(o);
    return (int)objects.size() - 1;
}

int Scene::AddCopy(const Object& src) {
    Object o = src;
    o.id = nextId++;
    o.name = src.name + " Copy";
    objects.push_back(o);
    return (int)objects.size() - 1;
}

void Scene::Clear() {
    objects.clear();
    selected = -1;
}

ModelEntry& Scene::Prim(ObjType t) {
    ModelEntry& e = prims[(int)t];
    if (e.ok) return e;
    Mesh m;
    switch (t) {
        case ObjType::Sphere: m = GenMeshSphere(0.5f, 24, 32); break;
        case ObjType::Cylinder: m = GenMeshCylinder(0.5f, 1.0f, 32); break;
        case ObjType::Plane: m = GenMeshPlane(1.0f, 1.0f, 1, 1); break;
        default: m = GenMeshCube(1.0f, 1.0f, 1.0f); break;
    }
    e.model = LoadModelFromMesh(m);
    if (t == ObjType::Cylinder) e.model.transform = MatrixTranslate(0, -0.5f, 0);  // centre on origin
    e.model.materials[0].shader = lit;
    e.bounds = BoundingBox{{-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}};
    if (t == ObjType::Plane) e.bounds = BoundingBox{{-0.5f, -0.02f, -0.5f}, {0.5f, 0.02f, 0.5f}};
    e.meshes = 1;
    e.materials = 1;
    e.vertices = m.vertexCount;
    e.triangles = m.triangleCount;
    e.ok = true;
    return e;
}

ModelEntry Scene::LoadEntry(const std::string& path) {
    ModelEntry e;
    if (!FileExists(path.c_str())) {
        TraceLog(LOG_WARNING, "EDITOR: model file not found: %s", path.c_str());
        return e;
    }
    Model m = LoadModel(path.c_str());   // raylib loads .glb / .gltf through cgltf
    if (m.meshCount == 0) {
        UnloadModel(m);
        return e;
    }
    for (int i = 0; i < m.materialCount; ++i) m.materials[i].shader = lit;
    e.model = m;
    e.bounds = GetModelBoundingBox(m);
    e.meshes = m.meshCount;
    e.materials = m.materialCount;
    for (int i = 0; i < m.meshCount; ++i) {
        e.vertices += m.meshes[i].vertexCount;
        e.triangles += m.meshes[i].triangleCount;
    }
    int ac = 0;
    ModelAnimation* anims = LoadModelAnimations(path.c_str(), &ac);
    if (anims) UnloadModelAnimations(anims, ac);
    e.animations = ac;
    e.ok = true;
    return e;
}

ModelEntry* Scene::Entry(const Object& o) {
    if (o.type != ObjType::Model) return &Prim(o.type);
    auto it = models.find(o.modelPath);
    if (it == models.end()) it = models.emplace(o.modelPath, LoadEntry(o.modelPath)).first;
    return it->second.ok ? &it->second : nullptr;
}

BoundingBox Scene::LocalBounds(const Object& o) {
    ModelEntry* e = Entry(o);
    if (e) return e->bounds;
    return BoundingBox{{-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}};
}

Matrix Scene::WorldMatrix(const Object& o) const {
    Matrix s = MatrixScale(o.scale.x, o.scale.y, o.scale.z);
    Matrix r = QuaternionToMatrix(o.rotation);
    Matrix t = MatrixTranslate(o.position.x, o.position.y, o.position.z);
    return MatrixMultiply(MatrixMultiply(s, r), t);
}

void Scene::WorldCorners(const Object& o, Vector3 out[8]) {
    BoundingBox b = LocalBounds(o);
    Matrix m = WorldMatrix(o);
    for (int i = 0; i < 8; ++i) {
        Vector3 c{(i & 1) ? b.max.x : b.min.x, (i & 2) ? b.max.y : b.min.y, (i & 4) ? b.max.z : b.min.z};
        out[i] = Vector3Transform(c, m);
    }
}

int Scene::Pick(const Ray& ray) {
    int best = -1;
    float bestDist = 1e30f;
    for (int i = 0; i < (int)objects.size(); ++i) {
        const Object& o = objects[i];
        if (!o.visible) continue;
        Matrix w = WorldMatrix(o);
        Matrix inv = MatrixInvert(w);
        Vector3 lo = Vector3Transform(ray.position, inv);
        Vector3 lt = Vector3Transform(Vector3Add(ray.position, ray.direction), inv);
        Ray local{lo, Vector3Subtract(lt, lo)};
        RayCollision hit = GetRayCollisionBox(local, LocalBounds(o));
        if (!hit.hit) continue;
        Vector3 wp = Vector3Transform(hit.point, w);
        float d = Vector3Distance(wp, ray.position);
        if (d < bestDist) { bestDist = d; best = i; }
    }
    return best;
}

void Scene::DrawObject(const Object& o) {
    ModelEntry* e = Entry(o);
    if (!e) {   // missing file: draw a magenta placeholder box
        DrawCubeWiresV(o.position, o.scale, MAGENTA);
        return;
    }
    Vector3 axis{1, 0, 0};
    float angle = 0.f;
    QuaternionToAxisAngle(o.rotation, &axis, &angle);
    DrawModelEx(e->model, o.position, axis, angle * RAD2DEG, o.scale, o.tint);
}

void Scene::DrawAll() {
    for (const auto& o : objects)
        if (o.visible) DrawObject(o);
}

// ---------------------------------------------------------- persistence ----
bool Scene::Save(const std::string& path) const {
    std::error_code ec;
    fs::path p(path);
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    std::ofstream f(path);
    if (!f) return false;
    f.precision(9);
    f << "# raylib-editor scene v1\n";
    f << "# object|type|name|modelPath|pos|quat(xyzw)|scale|rgba|visible\n";
    for (const auto& o : objects) {
        std::string name = o.name;
        std::replace(name.begin(), name.end(), '|', '_');
        f << "object|" << (int)o.type << '|' << name << '|' << o.modelPath << '|'
          << o.position.x << ' ' << o.position.y << ' ' << o.position.z << '|'
          << o.rotation.x << ' ' << o.rotation.y << ' ' << o.rotation.z << ' ' << o.rotation.w << '|'
          << o.scale.x << ' ' << o.scale.y << ' ' << o.scale.z << '|'
          << (int)o.tint.r << ' ' << (int)o.tint.g << ' ' << (int)o.tint.b << ' ' << (int)o.tint.a << '|'
          << (o.visible ? 1 : 0) << '\n';
    }
    return (bool)f;
}

static std::vector<std::string> Split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == sep) { out.push_back(cur); cur.clear(); }
        else cur.push_back(c);
    }
    out.push_back(cur);
    return out;
}

bool Scene::Load(const std::string& path) {
    std::ifstream f(path);
    if (!f) return false;
    std::vector<Object> loaded;
    std::string line;
    int maxId = 0;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        auto t = Split(line, '|');
        if (t.size() < 9 || t[0] != "object") continue;
        Object o;
        int type = atoi(t[1].c_str());
        if (type < 0 || type > (int)ObjType::Model) continue;
        o.type = (ObjType)type;
        o.name = t[2];
        o.modelPath = t[3];
        sscanf(t[4].c_str(), "%f %f %f", &o.position.x, &o.position.y, &o.position.z);
        sscanf(t[5].c_str(), "%f %f %f %f", &o.rotation.x, &o.rotation.y, &o.rotation.z, &o.rotation.w);
        o.rotation = QuaternionNormalize(o.rotation);
        sscanf(t[6].c_str(), "%f %f %f", &o.scale.x, &o.scale.y, &o.scale.z);
        int r = 255, g = 255, b = 255, a = 255;
        sscanf(t[7].c_str(), "%d %d %d %d", &r, &g, &b, &a);
        o.tint = Color{(unsigned char)r, (unsigned char)g, (unsigned char)b, (unsigned char)a};
        o.visible = atoi(t[8].c_str()) != 0;
        o.id = ++maxId;
        loaded.push_back(o);
    }
    objects = loaded;
    nextId = maxId + 1;
    selected = -1;
    for (const auto& o : objects) Entry(o);   // preload so the first frame doesn't hitch
    return true;
}
