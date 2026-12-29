// What the file readers hand to the drawing code: triangles in world space, y up.
#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace chirami {

constexpr size_t maximumTriangles = 4'000'000;
constexpr size_t maximumVertices = 12'000'000;

struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3 operator+(Vec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(Vec3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3 operator*(Vec3 o) const { return {x * o.x, y * o.y, z * o.z}; }
};
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline Vec3 mix(Vec3 a, Vec3 b, float t) { return a * (1 - t) + b * t; }
inline Vec3 unit(Vec3 v) {
    float length = std::sqrt(dot(v, v));
    return length > 0 && std::isfinite(length) ? v * (1 / length) : Vec3{0, 1, 0};
}
inline bool finite(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

struct Vertex {
    Vec3 position, normal;
    float u = 0, v = 0;
    std::array<float, 4> color{1, 1, 1, 1};
};

enum class Wrap { repeat, clamp, mirror };

struct TextureUse {
    int picture = -1; // index into Model::pictures
    Wrap wrapS = Wrap::repeat, wrapT = Wrap::repeat;
    float ox = 0, oy = 0, xx = 1, xy = 0, yx = 0, yy = 1; // moves, turns and scales the coordinates
};

struct Material {
    enum class Alpha { opaque, mask, blend };
    TextureUse base, metalRough, glow;
    std::array<float, 4> color{1, 1, 1, 1};
    Vec3 emission;
    float metal = 0, rough = 1, cutoff = 0.5f;
    bool unlit = false, doubleSided = false;
    Alpha alpha = Alpha::opaque;
};

struct Part {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    Material material;
};

/// The encoded bytes of an image.
struct Picture { const uint8_t* data = nullptr; size_t size = 0; };

struct Model {
    std::vector<Part> parts;
    std::vector<Picture> pictures;
    std::vector<std::shared_ptr<void>> owners; // keep the memory behind `pictures` alive
};

// Each returns false when the file is of another kind, damaged or too large.
bool readGLTF(const uint8_t* data, size_t size, Model& model);
bool readFBX(const uint8_t* data, size_t size, Model& model);
bool looksLikeFBX(const uint8_t* data, size_t size);

} // namespace chirami
