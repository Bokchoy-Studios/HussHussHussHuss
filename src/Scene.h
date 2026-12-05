#pragma once
#include "Common.h"

enum class ObjType { Cube = 0, Sphere, Cylinder, Plane, Model };

const char* ObjTypeName(ObjType t);

struct Object {
    int id = 0;
    std::string name;
    ObjType type = ObjType::Cube;
    std::string modelPath;                 // only for ObjType::Model (.glb / .gltf)
    Vector3 position{0, 0, 0};
    Quaternion rotation{0, 0, 0, 1};
    Vector3 scale{1, 1, 1};
    Color tint{255, 255, 255, 255};
    bool visible = true;
};

// A loaded (cached) model plus info shown in the inspector.
struct ModelEntry {
    Model model{};
    BoundingBox bounds{{-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}};
    bool ok = false;
    int meshes = 0, materials = 0, vertices = 0, triangles = 0, animations = 0;
};

// Euler angles in degrees, convention R = Rz * Ry * Rx.
Vector3 QuatToEulerDeg(Quaternion q);
Quaternion QuatFromEulerDeg(Vector3 deg);

class Scene {
public:
    std::vector<Object> objects;
    int selected = -1;
    int nextId = 1;

    void Init();       // needs an open window (compiles the lighting shader)
    void Shutdown();

    int Add(ObjType type, const std::string& modelPath = "", const std::string& name = "");
    int AddCopy(const Object& src);
    void Clear();

    Object* Selected() { return (selected >= 0 && selected < (int)objects.size()) ? &objects[selected] : nullptr; }

    // Returns nullptr when a model file could not be loaded.
    ModelEntry* Entry(const Object& o);
    BoundingBox LocalBounds(const Object& o);
    Matrix WorldMatrix(const Object& o) const;
    void WorldCorners(const Object& o, Vector3 out[8]);

    // Ray picking against oriented bounding boxes. Returns object index or -1.
    int Pick(const Ray& ray);

    void DrawAll();
    void DrawObject(const Object& o);

    bool Save(const std::string& path) const;
    bool Load(const std::string& path);

private:
    Shader lit{};
    ModelEntry prims[5];
    std::map<std::string, ModelEntry> models;

    ModelEntry& Prim(ObjType t);
    ModelEntry LoadEntry(const std::string& path);
};
