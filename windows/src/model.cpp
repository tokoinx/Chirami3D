#include "model.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <string_view>

#define CGLTF_IMPLEMENTATION
#include "../third_party/cgltf.h"

namespace chirami {
namespace {

constexpr size_t maximumTriangles = 4'000'000;
constexpr size_t maximumVertices = 12'000'000;

struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3 operator+(Vec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(Vec3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3 operator*(Vec3 o) const { return {x * o.x, y * o.y, z * o.z}; }
};
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 mix(Vec3 a, Vec3 b, float t) { return a * (1 - t) + b * t; }
Vec3 unit(Vec3 v) {
    float length = std::sqrt(dot(v, v));
    return length > 0 && std::isfinite(length) ? v * (1 / length) : Vec3{0, 1, 0};
}
bool finite(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

struct Matrix { // column order, as in glTF
    std::array<float, 16> m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    Vec3 point(Vec3 v) const {
        return {m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12], m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13],
                m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14]};
    }
    Vec3 axis(int i) const { return {m[i * 4], m[i * 4 + 1], m[i * 4 + 2]}; }
    Matrix operator*(const Matrix& o) const {
        Matrix r;
        for (int c = 0; c < 4; c++)
            for (int i = 0; i < 4; i++) {
                float sum = 0;
                for (int k = 0; k < 4; k++) sum += m[k * 4 + i] * o.m[c * 4 + k];
                r.m[c * 4 + i] = sum;
            }
        return r;
    }
    /// Turns a normal correctly even when the matrix stretches or mirrors.
    Vec3 normal(Vec3 n) const {
        Vec3 a = axis(0), b = axis(1), c = axis(2);
        Vec3 r = cross(b, c) * n.x + cross(c, a) * n.y + cross(a, b) * n.z;
        return unit(determinant() < 0 ? r * -1 : r);
    }
    float determinant() const { return dot(axis(0), cross(axis(1), axis(2))); }
};

struct Vertex {
    Vec3 position, normal;
    float u = 0, v = 0;
    std::array<float, 4> color{1, 1, 1, 1};
};

struct Part {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    const cgltf_material* material = nullptr;
};

struct Freer { void operator()(cgltf_data* d) const { cgltf_free(d); } };

// MARK: Reading

bool readable(const cgltf_data& file) {
    static constexpr std::string_view known[] = {
        "KHR_mesh_quantization", "KHR_texture_transform", "KHR_texture_basisu", "EXT_texture_webp",
        "KHR_materials_unlit", "KHR_materials_emissive_strength", "KHR_materials_specular", "KHR_materials_ior",
        "KHR_materials_clearcoat", "KHR_materials_sheen", "KHR_materials_transmission", "KHR_materials_volume",
        "KHR_materials_variants", "KHR_lights_punctual",
    };
    for (size_t i = 0; i < file.extensions_required_count; i++) {
        const char* name = file.extensions_required[i];
        if (!name || std::find(std::begin(known), std::end(known), name) == std::end(known)) return false;
    }
    return true;
}

/// Connects the buffers to their bytes. Only data: addresses and the file's own binary part are read.
bool loadBuffers(cgltf_data& file) {
    cgltf_options options{};
    for (size_t i = 0; i < file.buffers_count; i++) {
        cgltf_buffer& buffer = file.buffers[i];
        if (!buffer.uri) {
            if (i != 0 || !file.bin || file.bin_size < buffer.size) return false;
            buffer.data = const_cast<void*>(file.bin);
            buffer.data_free_method = cgltf_data_free_method_none;
            continue;
        }
        std::string_view uri = buffer.uri;
        size_t comma = uri.find(',');
        if (uri.substr(0, 5) != "data:" || comma == uri.npos || comma < 7 || uri.substr(comma - 7, 7) != ";base64") return false;
        if (buffer.size > (uri.size() - comma) / 4 * 3 + 3) return false;
        if (cgltf_load_buffer_base64(&options, buffer.size, buffer.uri + comma + 1, &buffer.data) != cgltf_result_success) return false;
        buffer.data_free_method = cgltf_data_free_method_memory_free;
    }
    return true;
}

bool usable(const cgltf_accessor* a, size_t count, size_t width) {
    return a && a->count == count && cgltf_num_components(a->type) == width;
}

const cgltf_accessor* find(const cgltf_primitive& p, cgltf_attribute_type type) {
    for (size_t i = 0; i < p.attributes_count; i++)
        if (p.attributes[i].type == type && p.attributes[i].index == 0) return p.attributes[i].data;
    return nullptr;
}

std::vector<float> numbers(const cgltf_accessor* a) {
    std::vector<float> values(a->count * cgltf_num_components(a->type));
    values.resize(cgltf_accessor_unpack_floats(a, values.data(), values.size()));
    for (float& v : values) if (!std::isfinite(v)) v = 0;
    return values;
}

Matrix world(const cgltf_node* node) {
    Matrix m;
    cgltf_node_transform_world(node, m.m.data());
    return m;
}

class Model {
public:
    std::vector<Part> parts;
    std::unique_ptr<cgltf_data, Freer> file;

    bool read(const uint8_t* data, size_t size) {
        cgltf_options options{};
        cgltf_data* parsed = nullptr;
        if (cgltf_parse(&options, data, size, &parsed) != cgltf_result_success) return false;
        file.reset(parsed);
        if (!readable(*file) || !loadBuffers(*file) || cgltf_validate(file.get()) != cgltf_result_success) return false;

        const cgltf_scene* scene = file->scene ? file->scene : file->scenes_count ? file->scenes : nullptr;
        std::vector<const cgltf_node*> waiting;
        if (scene) waiting.assign(scene->nodes, scene->nodes + scene->nodes_count);
        else for (size_t i = 0; i < file->nodes_count; i++) if (!file->nodes[i].parent) waiting.push_back(&file->nodes[i]);
        size_t visits = 0;
        while (!waiting.empty()) {
            const cgltf_node* node = waiting.back();
            waiting.pop_back();
            if (++visits > file->nodes_count) return false; // a node listed twice
            for (size_t i = 0; i < node->children_count; i++) waiting.push_back(node->children[i]);
            if (!node->mesh) continue;
            for (size_t i = 0; i < node->mesh->primitives_count; i++)
                if (!add(node->mesh->primitives[i], node)) return false;
        }
        return std::any_of(parts.begin(), parts.end(), [](const Part& p) { return !p.indices.empty(); });
    }

private:
    size_t triangles = 0, vertices = 0;

    bool add(const cgltf_primitive& p, const cgltf_node* node) {
        bool strip = p.type == cgltf_primitive_type_triangle_strip, fan = p.type == cgltf_primitive_type_triangle_fan;
        const cgltf_accessor* positions = find(p, cgltf_attribute_type_position);
        if (p.has_draco_mesh_compression) return false;
        if ((p.type != cgltf_primitive_type_triangles && !strip && !fan) || !positions) return true;
        size_t count = positions->count, indexCount = p.indices ? p.indices->count : count;
        if (!usable(positions, count, 3)) return false;
        vertices += count;
        triangles += strip || fan ? indexCount : indexCount / 3;
        if (vertices > maximumVertices || triangles > maximumTriangles) return false;

        Part part;
        part.material = p.material;
        part.vertices.resize(count);
        std::vector<float> values = numbers(positions);
        if (values.size() != count * 3) return false;
        for (size_t i = 0; i < count; i++) part.vertices[i].position = {values[i * 3], values[i * 3 + 1], values[i * 3 + 2]};

        std::vector<uint32_t> order(indexCount);
        for (size_t i = 0; i < indexCount; i++) {
            size_t index = p.indices ? cgltf_accessor_read_index(p.indices, i) : i;
            if (index >= count) return false;
            order[i] = static_cast<uint32_t>(index);
        }
        if (strip || fan) {
            for (size_t i = 0; i + 2 < indexCount; i++) {
                bool swap = strip && i % 2 == 1;
                part.indices.push_back(fan ? order[0] : order[swap ? i + 1 : i]);
                part.indices.push_back(swap ? order[i] : order[i + 1]);
                part.indices.push_back(order[i + 2]);
            }
        } else {
            order.resize(indexCount / 3 * 3);
            part.indices = std::move(order);
        }

        const cgltf_accessor* a = find(p, cgltf_attribute_type_texcoord);
        if (usable(a, count, 2)) {
            values = numbers(a);
            if (values.size() == count * 2)
                for (size_t i = 0; i < count; i++) { part.vertices[i].u = values[i * 2]; part.vertices[i].v = values[i * 2 + 1]; }
        }
        a = find(p, cgltf_attribute_type_color);
        size_t width = a ? cgltf_num_components(a->type) : 0;
        if ((width == 3 || width == 4) && a->count == count) {
            values = numbers(a);
            if (values.size() == count * width)
                for (size_t i = 0; i < count; i++) for (size_t k = 0; k < width; k++) part.vertices[i].color[k] = values[i * width + k];
        }
        a = find(p, cgltf_attribute_type_normal);
        if (usable(a, count, 3) && (values = numbers(a)).size() == count * 3) {
            for (size_t i = 0; i < count; i++) part.vertices[i].normal = {values[i * 3], values[i * 3 + 1], values[i * 3 + 2]};
        } else {
            for (size_t i = 0; i < part.indices.size(); i += 3) {
                Vertex &v0 = part.vertices[part.indices[i]], &v1 = part.vertices[part.indices[i + 1]], &v2 = part.vertices[part.indices[i + 2]];
                Vec3 n = cross(v1.position - v0.position, v2.position - v0.position);
                v0.normal = v0.normal + n; v1.normal = v1.normal + n; v2.normal = v2.normal + n;
            }
        }
        if (!pose(part, p, node->skin)) {
            Matrix m = world(node);
            for (Vertex& v : part.vertices) { v.position = m.point(v.position); v.normal = m.normal(v.normal); }
            if (m.determinant() < 0) // a mirrored node turns its triangles inside out
                for (size_t i = 0; i < part.indices.size(); i += 3) std::swap(part.indices[i], part.indices[i + 1]);
        }
        for (const Vertex& v : part.vertices) if (!finite(v.position)) return false;
        parts.push_back(std::move(part));
        return true;
    }

    /// Bends a skinned mesh into its resting pose. Returns false when there is nothing to bend.
    static bool pose(Part& part, const cgltf_primitive& p, const cgltf_skin* skin) {
        const cgltf_accessor *joints = find(p, cgltf_attribute_type_joints), *weights = find(p, cgltf_attribute_type_weights);
        size_t count = part.vertices.size();
        if (!skin || !skin->joints_count || !usable(joints, count, 4) || !usable(weights, count, 4)) return false;
        std::vector<float> weight = numbers(weights), inverse;
        if (weight.size() != count * 4) return false;
        if (skin->inverse_bind_matrices) {
            if (cgltf_num_components(skin->inverse_bind_matrices->type) != 16) return false;
            inverse = numbers(skin->inverse_bind_matrices);
            if (inverse.size() < skin->joints_count * 16) return false;
        }
        std::vector<Matrix> bones(skin->joints_count);
        for (size_t i = 0; i < bones.size(); i++) {
            bones[i] = world(skin->joints[i]);
            if (inverse.empty()) continue;
            Matrix bind;
            std::copy_n(inverse.begin() + i * 16, 16, bind.m.begin());
            bones[i] = bones[i] * bind;
        }
        for (size_t i = 0; i < count; i++) {
            cgltf_uint joint[4]{};
            if (!cgltf_accessor_read_uint(joints, i, joint, 4)) continue;
            Matrix blend;
            blend.m.fill(0);
            float total = 0;
            for (int k = 0; k < 4; k++) {
                float w = weight[i * 4 + k];
                if (w <= 0 || joint[k] >= bones.size()) continue;
                for (int e = 0; e < 16; e++) blend.m[e] += bones[joint[k]].m[e] * w;
                total += w;
            }
            if (total <= 0) continue;
            for (float& e : blend.m) e /= total;
            part.vertices[i].position = blend.point(part.vertices[i].position);
            part.vertices[i].normal = blend.normal(part.vertices[i].normal);
        }
        return true;
    }
};

// MARK: Drawing

float linear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }

const std::array<float, 256>& linearTable() {
    static const std::array<float, 256> table = [] {
        std::array<float, 256> t{};
        for (int i = 0; i < 256; i++) t[i] = linear(i / 255.0f);
        return t;
    }();
    return table;
}

uint8_t encoded(float c) {
    c = std::clamp(c, 0.0f, 1.0f);
    c = c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1 / 2.4f) - 0.055f;
    return static_cast<uint8_t>(c * 255 + 0.5f);
}

struct Texture {
    const Image* image = nullptr;
    int wrapS = 10497, wrapT = 10497;
    float ox = 0, oy = 0, xx = 1, xy = 0, yx = 0, yy = 1;

    static float wrapped(float t, int mode) {
        if (!std::isfinite(t)) return 0;
        if (mode == 33071) return std::clamp(t, 0.0f, 1.0f);
        if (mode == 33648) { t = std::fabs(std::fmod(t, 2.0f)); return t > 1 ? 2 - t : t; }
        return t - std::floor(t);
    }

    /// Blends the four nearest pixels. Color is returned as stored; `light` converts it for computing with light.
    std::array<float, 4> at(float u, float v, bool light) const {
        float s = wrapped(ox + xx * u + xy * v, wrapS) * image->width - 0.5f, t = wrapped(oy + yx * u + yy * v, wrapT) * image->height - 0.5f;
        float fs = std::floor(s), ft = std::floor(t), a = s - fs, b = t - ft;
        auto edge = [](int i, int size, int mode) { return mode == 33071 ? std::clamp(i, 0, size - 1) : (i % size + size) % size; };
        int x0 = edge(int(fs), image->width, wrapS), x1 = edge(int(fs) + 1, image->width, wrapS);
        int y0 = edge(int(ft), image->height, wrapT), y1 = edge(int(ft) + 1, image->height, wrapT);
        const uint8_t* corner[4] = {pixel(x0, y0), pixel(x1, y0), pixel(x0, y1), pixel(x1, y1)};
        float weight[4] = {(1 - a) * (1 - b), a * (1 - b), (1 - a) * b, a * b};
        std::array<float, 4> r{};
        const auto& table = linearTable();
        for (int k = 0; k < 4; k++) {
            for (int c = 0; c < 3; c++) r[c] += weight[k] * (light ? table[corner[k][c]] : corner[k][c] / 255.0f);
            r[3] += weight[k] * corner[k][3] / 255.0f;
        }
        return r;
    }
    const uint8_t* pixel(int x, int y) const { return &image->rgba[(size_t(y) * image->width + x) * 4]; }
};

/// Decodes each picture once, no larger than an icon needs.
class Pictures {
public:
    Pictures(const ImageDecoder& decode, int side) : decode(decode), side(side) {}

    Texture texture(const cgltf_texture_view& view) {
        Texture t;
        if (!view.texture || view.texcoord != 0) return t;
        const cgltf_image* source = view.texture->image ? view.texture->image : view.texture->has_webp ? view.texture->webp_image : nullptr;
        if (!source) return t;
        auto [place, fresh] = images.try_emplace(source);
        if (fresh) place->second = load(*source);
        if (place->second.empty()) return t;
        t.image = &place->second;
        if (view.texture->sampler) { t.wrapS = view.texture->sampler->wrap_s; t.wrapT = view.texture->sampler->wrap_t; }
        if (view.has_transform) {
            const auto& m = view.transform;
            float c = std::cos(m.rotation), s = std::sin(m.rotation);
            t.ox = m.offset[0]; t.oy = m.offset[1];
            t.xx = c * m.scale[0]; t.xy = s * m.scale[1];
            t.yx = -s * m.scale[0]; t.yy = c * m.scale[1];
        }
        return t;
    }

private:
    const ImageDecoder& decode;
    int side;
    std::map<const cgltf_image*, Image> images;

    Image load(const cgltf_image& source) const {
        Image image;
        if (source.buffer_view) {
            if (const uint8_t* bytes = cgltf_buffer_view_data(source.buffer_view)) image = decode(bytes, source.buffer_view->size, side);
        } else if (source.uri) {
            std::string_view uri = source.uri;
            size_t comma = uri.find(',');
            if (uri.substr(0, 5) == "data:" && comma != uri.npos && comma >= 7 && uri.substr(comma - 7, 7) == ";base64") {
                size_t length = uri.size() - comma - 1;
                while (length && uri[comma + length] == '=') length--;
                size_t size = length * 3 / 4;
                cgltf_options options{};
                void* bytes = nullptr;
                if (size && cgltf_load_buffer_base64(&options, size, source.uri + comma + 1, &bytes) == cgltf_result_success) {
                    image = decode(static_cast<uint8_t*>(bytes), size, side);
                    std::free(bytes);
                }
            }
        }
        if (image.width <= 0 || image.height <= 0 || image.rgba.size() != size_t(image.width) * image.height * 4) return {};
        return image;
    }
};

/// Light arriving from a direction: a bright sky, a gray floor and three soft lamps.
Vec3 surroundings(Vec3 d, float blur) {
    float t = d.y * 0.5f + 0.5f, sky = 0.12f + 0.75f * t * t;
    float lamp = std::max(0.0f, dot(d, unit({0.6f, 0.75f, 0.5f}))) , lamp2 = std::max(0.0f, dot(d, unit({-0.8f, 0.5f, 0.3f})));
    float sharp = 4 + 60 * (1 - blur) * (1 - blur);
    float v = sky + (std::pow(lamp, sharp) * 1.6f + std::pow(lamp2, sharp) * 0.8f) * (1 - 0.7f * blur);
    return {v, v, v};
}

struct Surface {
    Texture base, metalRough, glow;
    std::array<float, 4> color{1, 1, 1, 1};
    Vec3 emission;
    float metal = 0, rough = 1, cutoff = 0.5f;
    bool unlit = false, doubleSided = false;
    cgltf_alpha_mode alpha = cgltf_alpha_mode_opaque;

    Surface(const cgltf_material* m, Pictures& pictures) {
        if (!m) return;
        unlit = m->unlit; doubleSided = m->double_sided; alpha = m->alpha_mode; cutoff = m->alpha_cutoff;
        emission = {m->emissive_factor[0], m->emissive_factor[1], m->emissive_factor[2]};
        glow = pictures.texture(m->emissive_texture);
        if (!m->has_pbr_metallic_roughness) return;
        const auto& p = m->pbr_metallic_roughness;
        std::copy_n(p.base_color_factor, 4, color.begin());
        metal = p.metallic_factor; rough = p.roughness_factor;
        base = pictures.texture(p.base_color_texture);
        metalRough = pictures.texture(p.metallic_roughness_texture);
    }
};

class Canvas {
public:
    Canvas(int size) : size(size), depth(size_t(size) * size, 0), pixels(size_t(size) * size) {}

    struct Corner { float x, y, w; const Vertex* v; }; // w is 1 / distance

    void triangle(const Corner& a, const Corner& b, const Corner& c, const Surface& s, Vec3 eye) {
        float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
        if (!(std::fabs(area) > 1e-9f)) return;
        bool front = area < 0; // the y axis points down here
        if (!front && !s.doubleSided) return;
        int left = std::max(0, int(std::floor(std::min({a.x, b.x, c.x})))), right = std::min(size - 1, int(std::ceil(std::max({a.x, b.x, c.x}))));
        int top = std::max(0, int(std::floor(std::min({a.y, b.y, c.y})))), bottom = std::min(size - 1, int(std::ceil(std::max({a.y, b.y, c.y}))));
        float scale = 1 / area;
        for (int y = top; y <= bottom; y++) {
            for (int x = left; x <= right; x++) {
                float px = x + 0.5f, py = y + 0.5f;
                float i = ((b.x - px) * (c.y - py) - (c.x - px) * (b.y - py)) * scale;
                float j = ((c.x - px) * (a.y - py) - (a.x - px) * (c.y - py)) * scale;
                float k = 1 - i - j;
                if (i < 0 || j < 0 || k < 0) continue;
                float w = i * a.w + j * b.w + k * c.w;
                size_t at = size_t(y) * size + x;
                if (!(w > depth[at])) continue;
                shade(at, w, i * a.w / w, j * b.w / w, k * c.w / w, *a.v, *b.v, *c.v, s, eye, front);
            }
        }
    }

    /// Averages each block of `factor` squared samples into one pixel.
    Image picture(int factor) const {
        Image out;
        out.width = out.height = size / factor;
        out.rgba.resize(size_t(out.width) * out.height * 4);
        for (int y = 0; y < out.height; y++)
            for (int x = 0; x < out.width; x++) {
                Vec3 sum;
                float alpha = 0;
                for (int k = 0; k < factor * factor; k++) {
                    const Sample& p = pixels[size_t(y * factor + k / factor) * size + x * factor + k % factor];
                    sum = sum + p.color;
                    alpha += p.alpha;
                }
                uint8_t* to = &out.rgba[(size_t(y) * out.width + x) * 4];
                if (alpha <= 0) continue;
                sum = sum * (1 / alpha);
                to[0] = encoded(sum.x); to[1] = encoded(sum.y); to[2] = encoded(sum.z);
                to[3] = uint8_t(std::clamp(alpha / (factor * factor), 0.0f, 1.0f) * 255 + 0.5f);
            }
        return out;
    }

private:
    struct Sample { Vec3 color; float alpha = 0; }; // color is multiplied by alpha
    int size;
    std::vector<float> depth;
    std::vector<Sample> pixels;

    void shade(size_t at, float w, float i, float j, float k, const Vertex& a, const Vertex& b, const Vertex& c,
               const Surface& s, Vec3 eye, bool front) {
        float u = a.u * i + b.u * j + c.u * k, v = a.v * i + b.v * j + c.v * k;
        std::array<float, 4> base = s.color;
        for (int e = 0; e < 4; e++) base[e] *= a.color[e] * i + b.color[e] * j + c.color[e] * k;
        if (s.base.image) { auto t = s.base.at(u, v, true); for (int e = 0; e < 4; e++) base[e] *= t[e]; }
        float alpha = 1;
        if (s.alpha == cgltf_alpha_mode_mask && base[3] < s.cutoff) return;
        if (s.alpha == cgltf_alpha_mode_blend) alpha = std::clamp(base[3], 0.0f, 1.0f);

        Vec3 albedo{base[0], base[1], base[2]}, light = albedo;
        if (!s.unlit) {
            float metal = s.metal, rough = s.rough;
            if (s.metalRough.image) { auto t = s.metalRough.at(u, v, false); rough *= t[1]; metal *= t[2]; }
            metal = std::clamp(metal, 0.0f, 1.0f); rough = std::clamp(rough, 0.05f, 1.0f);
            Vec3 n = unit(a.normal * i + b.normal * j + c.normal * k);
            if (!front) n = n * -1;
            Vec3 toEye = unit(eye - (a.position * i + b.position * j + c.position * k));
            static const Vec3 sun = unit({3, 5, 4});
            float facing = std::max(dot(n, toEye), 0.0f), lit = std::max(dot(n, sun), 0.0f);
            Vec3 f0 = mix({0.04f, 0.04f, 0.04f}, albedo, metal);
            float edge = std::pow(1 - facing, 5.0f) * (1 - rough);
            Vec3 shine = f0 + (Vec3{1, 1, 1} - f0) * edge;
            Vec3 bounced = n * (2 * dot(n, toEye)) - toEye;
            float soft = 0.55f + 0.35f * n.y;
            Vec3 half = unit(sun + toEye);
            float a2 = std::pow(rough, 4.0f), h = std::max(dot(n, half), 0.0f), d = h * h * (a2 - 1) + 1;
            float spark = std::min(a2 / (d * d) * 0.25f, 8.0f) * lit;
            light = albedo * ((1 - metal) * (soft + lit * 0.62f)) + shine * surroundings(bounced, rough) + shine * (spark * 0.5f);
        }
        Vec3 glow = s.emission;
        if (s.glow.image) { auto t = s.glow.at(u, v, true); glow = glow * Vec3{t[0], t[1], t[2]}; }
        light = light + glow;
        if (!finite(light)) return;

        Sample& p = pixels[at];
        p.color = light * alpha + p.color * (1 - alpha);
        p.alpha = alpha + p.alpha * (1 - alpha);
        if (s.alpha != cgltf_alpha_mode_blend) depth[at] = w;
    }
};

/// The camera position that fills the picture, looking from the same side as the viewer.
struct Camera {
    Vec3 direction = unit({0.55f, 0.35f, 1}), right = unit(cross({0, 1, 0}, direction)), up = cross(direction, right);
    static constexpr float slope = 0.2679492f; // tan(30 degrees / 2)
    float x = 0, y = 0, distance = 1;

    void aim(const std::vector<Part>& parts) {
        size_t total = 0;
        for (const Part& p : parts) total += p.indices.size();
        size_t step = std::max<size_t>(1, total / 60'000);
        std::vector<Vec3> points;
        for (const Part& p : parts)
            for (size_t i = 0; i < p.indices.size(); i += step) points.push_back(view(p.vertices[p.indices[i]].position));
        const float room = slope * 0.94f; // leaves a small margin
        auto reach = [&] {
            float d = 0.1f;
            for (Vec3 p : points) d = std::max(d, p.z + std::max(std::fabs(p.x - x), std::fabs(p.y - y)) / room + 0.02f);
            return d;
        };
        for (int round = 0; round < 6; round++) {
            distance = reach();
            float l = INFINITY, r = -INFINITY, b = INFINITY, t = -INFINITY;
            for (Vec3 p : points) {
                float depth = distance - p.z;
                l = std::min(l, (p.x - x) / depth); r = std::max(r, (p.x - x) / depth);
                b = std::min(b, (p.y - y) / depth); t = std::max(t, (p.y - y) / depth);
            }
            x += (l + r) / 2 * distance;
            y += (b + t) / 2 * distance;
        }
        distance = reach();
    }
    Vec3 view(Vec3 p) const { return {dot(p, right), dot(p, up), dot(p, direction)}; }
    Vec3 eye() const { return right * x + up * y + direction * distance; }
};

} // namespace

Image drawModel(const uint8_t* data, size_t size, int pixels, const ImageDecoder& decode) {
    Model model;
    if (!data || pixels < 1 || pixels > 2048 || !model.read(data, size)) return {};

    // Move the model to the center and make it about 1 unit large
    Vec3 low{INFINITY, INFINITY, INFINITY}, high{-INFINITY, -INFINITY, -INFINITY};
    for (const Part& p : model.parts)
        for (uint32_t i : p.indices) {
            Vec3 v = p.vertices[i].position;
            low = {std::min(low.x, v.x), std::min(low.y, v.y), std::min(low.z, v.z)};
            high = {std::max(high.x, v.x), std::max(high.y, v.y), std::max(high.z, v.z)};
        }
    Vec3 center = low * 0.5f + high * 0.5f, extent = high - low;
    float radius = std::sqrt(dot(extent, extent)) / 2;
    if (!(radius > 0) || !std::isfinite(radius) || !std::isfinite(1 / radius)) return {};
    for (Part& p : model.parts)
        for (Vertex& v : p.vertices) v.position = (v.position - center) * (1 / radius);

    Camera camera;
    camera.aim(model.parts);
    Vec3 eye = camera.eye();
    const int factor = pixels <= 512 ? 3 : 2, canvasSize = pixels * factor;
    Canvas canvas(canvasSize);
    Pictures pictures(decode, std::clamp(pixels * 2, 512, 1024));

    struct Late { float depth; uint32_t part, index; };
    std::vector<Late> late; // see-through triangles are drawn last, from back to front
    std::vector<Surface> surfaces;
    std::vector<std::vector<Canvas::Corner>> corners;
    for (uint32_t n = 0; n < model.parts.size(); n++) {
        const Part& p = model.parts[n];
        surfaces.emplace_back(p.material, pictures);
        std::vector<Canvas::Corner>& c = corners.emplace_back(p.vertices.size());
        for (size_t i = 0; i < p.vertices.size(); i++) {
            Vec3 v = camera.view(p.vertices[i].position);
            // Vertices that no triangle uses can lie anywhere, even behind the camera; they are never drawn
            float w = 1 / std::max(camera.distance - v.z, 0.001f), zoom = w / Camera::slope * canvasSize / 2;
            c[i] = {canvasSize / 2.0f + (v.x - camera.x) * zoom, canvasSize / 2.0f - (v.y - camera.y) * zoom, w, &p.vertices[i]};
        }
        for (uint32_t i = 0; i < p.indices.size(); i += 3) {
            const auto &c0 = c[p.indices[i]], &c1 = c[p.indices[i + 1]], &c2 = c[p.indices[i + 2]];
            if (surfaces[n].alpha == cgltf_alpha_mode_blend) late.push_back({c0.w + c1.w + c2.w, n, i});
            else canvas.triangle(c0, c1, c2, surfaces[n], eye);
        }
    }
    std::stable_sort(late.begin(), late.end(), [](const Late& a, const Late& b) { return a.depth < b.depth; });
    for (const Late& l : late) {
        const auto& order = model.parts[l.part].indices;
        const auto& c = corners[l.part];
        canvas.triangle(c[order[l.index]], c[order[l.index + 1]], c[order[l.index + 2]], surfaces[l.part], eye);
    }
    return canvas.picture(factor);
}

} // namespace chirami
