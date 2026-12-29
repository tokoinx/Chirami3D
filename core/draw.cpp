// Draws a model with the processor alone.
#include "chirami_core.h"
#include "model.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace chirami {
namespace {

struct Image {
    int width = 0, height = 0;
    std::vector<uint8_t> rgba;
    bool empty() const { return rgba.empty(); }
};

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
    TextureUse use;

    static float wrapped(float t, Wrap mode) {
        if (!std::isfinite(t)) return 0;
        if (mode == Wrap::clamp) return std::clamp(t, 0.0f, 1.0f);
        if (mode == Wrap::mirror) { t = std::fabs(std::fmod(t, 2.0f)); return t > 1 ? 2 - t : t; }
        return t - std::floor(t);
    }

    /// Blends the four nearest pixels. Color is returned as stored; `light` converts it for computing with light.
    std::array<float, 4> at(float u, float v, bool light) const {
        float s = wrapped(use.ox + use.xx * u + use.xy * v, use.wrapS) * image->width - 0.5f, t = wrapped(use.oy + use.yx * u + use.yy * v, use.wrapT) * image->height - 0.5f;
        float fs = std::floor(s), ft = std::floor(t), a = s - fs, b = t - ft;
        auto edge = [](int i, int size, Wrap mode) { return mode == Wrap::clamp ? std::clamp(i, 0, size - 1) : (i % size + size) % size; };
        int x0 = edge(int(fs), image->width, use.wrapS), x1 = edge(int(fs) + 1, image->width, use.wrapS);
        int y0 = edge(int(ft), image->height, use.wrapT), y1 = edge(int(ft) + 1, image->height, use.wrapT);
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
    Pictures(const std::vector<Picture>& sources, int side, ChiramiDecoder decode, void* context)
        : sources(sources), side(side), decode(decode), context(context), images(sources.size()), done(sources.size()) {}

    Texture texture(const TextureUse& use) {
        Texture t;
        if (use.picture < 0 || size_t(use.picture) >= sources.size()) return t;
        Image& image = images[use.picture];
        if (!done[use.picture]) {
            done[use.picture] = true;
            const Picture& source = sources[use.picture];
            ChiramiImage result = decode(source.data, source.size, side, context);
            if (result.rgba && result.width > 0 && result.height > 0) {
                image.width = result.width;
                image.height = result.height;
                image.rgba.assign(result.rgba, result.rgba + size_t(result.width) * result.height * 4);
            }
            std::free(result.rgba);
        }
        if (image.empty()) return t;
        t.image = &image;
        t.use = use;
        return t;
    }

private:
    const std::vector<Picture>& sources;
    int side;
    ChiramiDecoder decode;
    void* context;
    std::vector<Image> images; // never grows, so pointers into it stay valid
    std::vector<bool> done;
};

/// Light arriving from a direction: a bright sky, a gray floor and three soft lamps.
Vec3 surroundings(Vec3 d, float blur) {
    float t = d.y * 0.5f + 0.5f, sky = 0.12f + 0.75f * t * t;
    float lamp = std::max(0.0f, dot(d, unit({0.6f, 0.75f, 0.5f}))) , lamp2 = std::max(0.0f, dot(d, unit({-0.8f, 0.5f, 0.3f})));
    float sharp = 4 + 60 * (1 - blur) * (1 - blur);
    float v = sky + (std::pow(lamp, sharp) * 1.6f + std::pow(lamp2, sharp) * 0.8f) * (1 - 0.7f * blur);
    return {v, v, v};
}

struct Surface : Material {
    Texture baseImage, metalRoughImage, glowImage;
    Surface(const Material& m, Pictures& pictures)
        : Material(m), baseImage(pictures.texture(m.base)), metalRoughImage(pictures.texture(m.metalRough)), glowImage(pictures.texture(m.glow)) {}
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
        if (s.baseImage.image) { auto t = s.baseImage.at(u, v, true); for (int e = 0; e < 4; e++) base[e] *= t[e]; }
        float alpha = 1;
        if (s.alpha == Material::Alpha::mask && base[3] < s.cutoff) return;
        if (s.alpha == Material::Alpha::blend) alpha = std::clamp(base[3], 0.0f, 1.0f);

        Vec3 albedo{base[0], base[1], base[2]}, light = albedo;
        if (!s.unlit) {
            float metal = s.metal, rough = s.rough;
            if (s.metalRoughImage.image) { auto t = s.metalRoughImage.at(u, v, false); rough *= t[1]; metal *= t[2]; }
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
        if (s.glowImage.image) { auto t = s.glowImage.at(u, v, true); glow = glow * Vec3{t[0], t[1], t[2]}; }
        light = light + glow;
        if (!finite(light)) return;

        Sample& p = pixels[at];
        p.color = light * alpha + p.color * (1 - alpha);
        p.alpha = alpha + p.alpha * (1 - alpha);
        if (s.alpha != Material::Alpha::blend) depth[at] = w;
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

Image draw(const uint8_t* data, size_t size, int pixels, ChiramiDecoder decode, void* context) {
    Model model;
    if (!(looksLikeFBX(data, size) ? readFBX(data, size, model) : readGLTF(data, size, model))) return {};
    for (const Part& p : model.parts) for (const Vertex& v : p.vertices) if (!finite(v.position)) return {};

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
    Pictures pictures(model.pictures, std::clamp(pixels * 2, 512, 1024), decode, context);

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
            if (surfaces[n].alpha == Material::Alpha::blend) late.push_back({c0.w + c1.w + c2.w, n, i});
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

} // namespace
} // namespace chirami

ChiramiImage chirami_draw(const uint8_t* data, size_t size, int pixels, ChiramiDecoder decode, void* context) {
    ChiramiImage result{};
    if (!data || !decode || pixels < 1 || pixels > 2048) return result;
    try {
        chirami::Image image = chirami::draw(data, size, pixels, decode, context);
        if (image.empty()) return result;
        result.rgba = static_cast<uint8_t*>(std::malloc(image.rgba.size()));
        if (!result.rgba) return result;
        std::memcpy(result.rgba, image.rgba.data(), image.rgba.size());
        result.width = image.width;
        result.height = image.height;
    } catch (...) { // out of memory
    }
    return result;
}
