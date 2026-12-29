// Reads glTF 2.0: .glb, and .gltf with everything inside one file.
#include "model.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
#include <string_view>

#define CGLTF_IMPLEMENTATION
#include "third_party/cgltf.h"
#include "third_party/meshopt/meshoptimizer.h"

#include "draco/compression/decode.h"

namespace chirami {
namespace {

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

struct Freer { void operator()(cgltf_data* d) const { cgltf_free(d); } };

bool readable(const cgltf_data& file) {
    static constexpr std::string_view known[] = {
        "KHR_mesh_quantization", "KHR_texture_transform", "KHR_texture_basisu", "EXT_texture_webp",
        "KHR_materials_unlit", "KHR_materials_emissive_strength", "KHR_materials_specular", "KHR_materials_ior",
        "KHR_materials_clearcoat", "KHR_materials_sheen", "KHR_materials_transmission", "KHR_materials_volume",
        "KHR_materials_variants", "KHR_lights_punctual", "KHR_draco_mesh_compression",
        "EXT_meshopt_compression", "KHR_meshopt_compression",
    };
    for (size_t i = 0; i < file.extensions_required_count; i++) {
        const char* name = file.extensions_required[i];
        if (!name || std::find(std::begin(known), std::end(known), name) == std::end(known)) return false;
    }
    return true;
}

/// Decodes "data:…;base64,…". Anything else would be another file or an address, which is never opened.
bool embedded(const char* uri, size_t wanted, void** bytes, size_t* size) {
    std::string_view text = uri;
    size_t comma = text.find(',');
    if (text.substr(0, 5) != "data:" || comma == text.npos || comma < 7 || text.substr(comma - 7, 7) != ";base64") return false;
    size_t length = text.size() - comma - 1;
    while (length && text[comma + length] == '=') length--;
    *size = wanted ? wanted : length * 3 / 4;
    if (!*size || *size > length / 4 * 3 + 3) return false;
    cgltf_options options{};
    return cgltf_load_buffer_base64(&options, *size, uri + comma + 1, bytes) == cgltf_result_success;
}

/// Connects the buffers to their bytes.
bool loadBuffers(cgltf_data& file) {
    for (size_t i = 0; i < file.buffers_count; i++) {
        cgltf_buffer& buffer = file.buffers[i];
        if (buffer.uri) {
            size_t size = 0;
            if (!embedded(buffer.uri, buffer.size, &buffer.data, &size)) return false;
            buffer.data_free_method = cgltf_data_free_method_memory_free;
        } else if (i == 0 && file.bin) {
            if (file.bin_size < buffer.size) return false;
            buffer.data = const_cast<void*>(file.bin);
            buffer.data_free_method = cgltf_data_free_method_none;
        } // Meshopt files may name a buffer that has no bytes; using it otherwise yields nothing
    }
    return true;
}

/// Unpacks the views that Meshopt compressed. The file has been validated, so sizes and strides are sound.
bool unpackViews(cgltf_data& file) {
    size_t total = 0;
    for (size_t i = 0; i < file.buffer_views_count; i++) {
        cgltf_buffer_view& view = file.buffer_views[i];
        if (!view.has_meshopt_compression) continue;
        const cgltf_meshopt_compression& c = view.meshopt_compression;
        const auto* source = static_cast<const uint8_t*>(c.buffer->data);
        if (!source || !c.stride || !c.count || c.count > maximumTriangles * 3 || view.size > 1'000'000'000 - total) return false;
        total += view.size;
        source += c.offset;
        view.data = std::malloc(view.size); // freed by cgltf
        if (!view.data) return false;
        int error = -1;
        switch (c.mode) {
        case cgltf_meshopt_compression_mode_attributes: error = meshopt_decodeVertexBuffer(view.data, c.count, c.stride, source, c.size); break;
        case cgltf_meshopt_compression_mode_triangles: error = meshopt_decodeIndexBuffer(view.data, c.count, c.stride, source, c.size); break;
        case cgltf_meshopt_compression_mode_indices: error = meshopt_decodeIndexSequence(view.data, c.count, c.stride, source, c.size); break;
        default: break;
        }
        if (error) return false;
        switch (c.filter) {
        case cgltf_meshopt_compression_filter_octahedral: meshopt_decodeFilterOct(view.data, c.count, c.stride); break;
        case cgltf_meshopt_compression_filter_quaternion: meshopt_decodeFilterQuat(view.data, c.count, c.stride); break;
        case cgltf_meshopt_compression_filter_exponential: meshopt_decodeFilterExp(view.data, c.count, c.stride); break;
        case cgltf_meshopt_compression_filter_color: meshopt_decodeFilterColor(view.data, c.count, c.stride); break;
        default: break;
        }
    }
    return true;
}

const cgltf_accessor* find(const cgltf_attribute* list, size_t count, cgltf_attribute_type type) {
    for (size_t i = 0; i < count; i++)
        if (list[i].type == type && list[i].index == 0) return list[i].data;
    return nullptr;
}

std::vector<float> numbers(const cgltf_accessor* a) {
    if (a->count > maximumVertices || (!a->is_sparse && (!a->buffer_view || !cgltf_buffer_view_data(a->buffer_view)))) return {};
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

/// Bends a skinned mesh into its resting pose. Returns false when there is nothing to bend.
bool pose(Part& part, const std::vector<float>& joint, const std::vector<float>& weight, const cgltf_skin* skin) {
    size_t count = part.vertices.size();
    if (!skin || !skin->joints_count || joint.size() != count * 4 || weight.size() != count * 4) return false;
    std::vector<float> inverse;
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
        Matrix blend;
        blend.m.fill(0);
        float total = 0;
        for (int k = 0; k < 4; k++) {
            float w = weight[i * 4 + k];
            float bone = joint[i * 4 + k];
            if (w <= 0 || bone < 0 || bone >= bones.size()) continue;
            for (int e = 0; e < 16; e++) blend.m[e] += bones[size_t(bone)].m[e] * w;
            total += w;
        }
        if (total <= 0) continue;
        for (float& e : blend.m) e /= total;
        part.vertices[i].position = blend.point(part.vertices[i].position);
        part.vertices[i].normal = blend.normal(part.vertices[i].normal);
    }
    return true;
}

/// The vertices of one primitive, from plain or Draco-compressed data.
class Source {
public:
    size_t count = 0;
    std::vector<uint32_t> indices;

    bool open(const cgltf_data& file, const cgltf_primitive& p) {
        primitive = &p;
        const cgltf_accessor* positions = find(p.attributes, p.attributes_count, cgltf_attribute_type_position);
        if (!positions) return false;
        if (p.has_draco_mesh_compression) return openDraco(file, p.draco_mesh_compression);
        count = positions->count;
        size_t length = p.indices ? p.indices->count : count;
        if (count > maximumVertices || length > maximumTriangles * 3) return false;
        if (p.indices && (!p.indices->buffer_view || !cgltf_buffer_view_data(p.indices->buffer_view))) return false;
        indices.resize(length);
        for (size_t i = 0; i < length; i++) {
            size_t index = p.indices ? cgltf_accessor_read_index(p.indices, i) : i;
            if (index >= count) return false;
            indices[i] = static_cast<uint32_t>(index);
        }
        return true;
    }

    /// `width` numbers for each vertex, or nothing when the file has none of that kind.
    std::vector<float> read(cgltf_attribute_type type, size_t& width) const {
        const cgltf_accessor* a = find(primitive->attributes, primitive->attributes_count, type);
        if (!a) return {};
        width = cgltf_num_components(a->type);
        std::vector<float> values;
        if (mesh) {
            const auto& d = primitive->draco_mesh_compression;
            const cgltf_accessor* slot = find(d.attributes, d.attributes_count, type);
            if (!slot) return {};
            const draco::PointAttribute* attribute = mesh->GetAttributeByUniqueId(static_cast<uint32_t>(slot - accessors));
            if (!attribute || width > 4) return {};
            values.resize(count * width);
            for (uint32_t i = 0; i < count; i++)
                if (!attribute->ConvertValue<float>(attribute->mapped_index(draco::PointIndex(i)), static_cast<int8_t>(width), &values[i * width])) return {};
            if (a->normalized && !attribute->normalized() && attribute->data_type() != draco::DT_FLOAT32) scale(values, attribute->data_type());
            for (float& v : values) if (!std::isfinite(v)) v = 0;
        } else {
            values = numbers(a);
        }
        if (values.size() != count * width) values.clear();
        return values;
    }

private:
    const cgltf_primitive* primitive = nullptr;
    const cgltf_accessor* accessors = nullptr;
    std::unique_ptr<draco::Mesh> mesh;

    bool openDraco(const cgltf_data& file, const cgltf_draco_mesh_compression& d) {
        accessors = file.accessors; // cgltf turns Draco's attribute numbers into pointers into this list
        const uint8_t* bytes = d.buffer_view ? cgltf_buffer_view_data(d.buffer_view) : nullptr;
        if (!bytes) return false;
        draco::DecoderBuffer buffer;
        buffer.Init(reinterpret_cast<const char*>(bytes), d.buffer_view->size);
        draco::Decoder decoder;
        auto result = decoder.DecodeMeshFromBuffer(&buffer);
        if (!result.ok()) return false;
        mesh = std::move(result).value();
        count = mesh->num_points();
        if (count > maximumVertices || mesh->num_faces() > maximumTriangles) return false;
        indices.reserve(size_t(mesh->num_faces()) * 3);
        for (uint32_t i = 0; i < mesh->num_faces(); i++)
            for (draco::PointIndex point : mesh->face(draco::FaceIndex(i))) {
                if (point.value() >= count) return false;
                indices.push_back(point.value());
            }
        return true;
    }

    static void scale(std::vector<float>& values, draco::DataType type) {
        float largest = type == draco::DT_UINT8 ? 255.0f : type == draco::DT_INT8 ? 127.0f : type == draco::DT_UINT16 ? 65535.0f : type == draco::DT_INT16 ? 32767.0f : 1.0f;
        for (float& v : values) v = std::max(v / largest, -1.0f);
    }
};

class Reader {
public:
    Reader(cgltf_data& file, Model& model) : file(file), model(model) {}

    bool read() {
        const cgltf_scene* scene = file.scene ? file.scene : file.scenes_count ? file.scenes : nullptr;
        std::vector<const cgltf_node*> waiting;
        if (scene) waiting.assign(scene->nodes, scene->nodes + scene->nodes_count);
        else for (size_t i = 0; i < file.nodes_count; i++) if (!file.nodes[i].parent) waiting.push_back(&file.nodes[i]);
        size_t visits = 0;
        while (!waiting.empty()) {
            const cgltf_node* node = waiting.back();
            waiting.pop_back();
            if (++visits > file.nodes_count) return false; // a node listed twice
            for (size_t i = 0; i < node->children_count; i++) waiting.push_back(node->children[i]);
            if (!node->mesh) continue;
            for (size_t i = 0; i < node->mesh->primitives_count; i++)
                if (!add(node->mesh->primitives[i], node)) return false;
        }
        return true;
    }

private:
    cgltf_data& file;
    Model& model;
    size_t triangles = 0, vertices = 0;
    std::map<const cgltf_image*, int> known;

    bool add(const cgltf_primitive& p, const cgltf_node* node) {
        bool strip = p.type == cgltf_primitive_type_triangle_strip, fan = p.type == cgltf_primitive_type_triangle_fan;
        if (p.type != cgltf_primitive_type_triangles && !strip && !fan) return true;
        if (!find(p.attributes, p.attributes_count, cgltf_attribute_type_position)) return true;
        Source source;
        if (!source.open(file, p)) return false;
        if (p.has_draco_mesh_compression) strip = fan = false; // always unpacked into plain triangles
        const size_t count = source.count;
        std::vector<uint32_t>& order = source.indices;
        vertices += count;
        triangles += strip || fan ? order.size() : order.size() / 3;
        if (vertices > maximumVertices || triangles > maximumTriangles) return false;

        Part part;
        part.material = material(p.material);
        part.vertices.resize(count);
        if (strip || fan) {
            for (size_t i = 0; i + 2 < order.size(); i++) {
                bool swap = strip && i % 2 == 1;
                part.indices.push_back(fan ? order[0] : order[swap ? i + 1 : i]);
                part.indices.push_back(swap ? order[i] : order[i + 1]);
                part.indices.push_back(order[i + 2]);
            }
        } else {
            order.resize(order.size() / 3 * 3);
            part.indices = std::move(order);
        }

        bool flat = false;
        size_t width = 0;
        std::vector<float> values = source.read(cgltf_attribute_type_position, width);
        if (width != 3 || values.size() != count * 3) return false;
        for (size_t i = 0; i < count; i++) part.vertices[i].position = {values[i * 3], values[i * 3 + 1], values[i * 3 + 2]};
        values = source.read(cgltf_attribute_type_texcoord, width);
        if (!values.empty() && width == 2)
            for (size_t i = 0; i < count; i++) { part.vertices[i].u = values[i * 2]; part.vertices[i].v = values[i * 2 + 1]; }
        values = source.read(cgltf_attribute_type_color, width);
        if (!values.empty() && (width == 3 || width == 4))
            for (size_t i = 0; i < count; i++) for (size_t k = 0; k < width; k++) part.vertices[i].color[k] = values[i * width + k];
        values = source.read(cgltf_attribute_type_normal, width);
        if (!values.empty() && width == 3) {
            for (size_t i = 0; i < count; i++) part.vertices[i].normal = {values[i * 3], values[i * 3 + 1], values[i * 3 + 2]};
        } else {
            flat = true;
        }

        size_t jointWidth = 0, weightWidth = 0;
        std::vector<float> joints, weights;
        if (node->skin) {
            joints = source.read(cgltf_attribute_type_joints, jointWidth);
            weights = source.read(cgltf_attribute_type_weights, weightWidth);
        }
        if (jointWidth != 4 || weightWidth != 4 || !pose(part, joints, weights, node->skin)) {
            Matrix m = world(node);
            for (Vertex& v : part.vertices) { v.position = m.point(v.position); v.normal = m.normal(v.normal); }
            if (m.determinant() < 0) // a mirrored node turns its triangles inside out
                for (size_t i = 0; i < part.indices.size(); i += 3) std::swap(part.indices[i], part.indices[i + 1]);
        }
        if (flat && !flatten(part)) return false;
        model.parts.push_back(std::move(part));
        return true;
    }

    /// Without normals, glTF asks for flat faces. Each triangle then needs corners of its own.
    bool flatten(Part& part) {
        vertices += part.indices.size();
        if (vertices > maximumVertices) return false;
        std::vector<Vertex> corners(part.indices.size());
        for (size_t i = 0; i < corners.size(); i += 3) {
            for (size_t k = 0; k < 3; k++) corners[i + k] = part.vertices[part.indices[i + k]];
            Vec3 n = unit(cross(corners[i + 1].position - corners[i].position, corners[i + 2].position - corners[i].position));
            for (size_t k = 0; k < 3; k++) { corners[i + k].normal = n; part.indices[i + k] = static_cast<uint32_t>(i + k); }
        }
        part.vertices = std::move(corners);
        return true;
    }

    TextureUse texture(const cgltf_texture_view& view) {
        TextureUse use;
        if (!view.texture || view.texcoord != 0) return use;
        const cgltf_image* image = view.texture->image ? view.texture->image : view.texture->has_webp ? view.texture->webp_image : nullptr;
        if (!image) return use;
        auto [place, fresh] = known.try_emplace(image, -1);
        if (fresh) {
            Picture picture;
            if (image->buffer_view) {
                picture = {cgltf_buffer_view_data(image->buffer_view), image->buffer_view->size};
            } else if (void* bytes = nullptr; image->uri && embedded(image->uri, 0, &bytes, &picture.size)) {
                model.owners.emplace_back(bytes, std::free);
                picture.data = static_cast<const uint8_t*>(bytes);
            }
            if (picture.data) { place->second = static_cast<int>(model.pictures.size()); model.pictures.push_back(picture); }
        }
        use.picture = place->second;
        auto wrap = [](cgltf_wrap_mode mode) { return mode == cgltf_wrap_mode_clamp_to_edge ? Wrap::clamp : mode == cgltf_wrap_mode_mirrored_repeat ? Wrap::mirror : Wrap::repeat; };
        if (view.texture->sampler) { use.wrapS = wrap(view.texture->sampler->wrap_s); use.wrapT = wrap(view.texture->sampler->wrap_t); }
        if (view.has_transform) {
            const auto& m = view.transform;
            float c = std::cos(m.rotation), s = std::sin(m.rotation);
            use.ox = m.offset[0]; use.oy = m.offset[1];
            use.xx = c * m.scale[0]; use.xy = s * m.scale[1];
            use.yx = -s * m.scale[0]; use.yy = c * m.scale[1];
        }
        return use;
    }

    Material material(const cgltf_material* m) {
        Material r;
        if (!m) return r;
        r.unlit = m->unlit; r.doubleSided = m->double_sided; r.cutoff = m->alpha_cutoff;
        r.alpha = m->alpha_mode == cgltf_alpha_mode_blend ? Material::Alpha::blend : m->alpha_mode == cgltf_alpha_mode_mask ? Material::Alpha::mask : Material::Alpha::opaque;
        r.emission = {m->emissive_factor[0], m->emissive_factor[1], m->emissive_factor[2]};
        r.glow = texture(m->emissive_texture);
        if (!m->has_pbr_metallic_roughness) return r;
        const auto& p = m->pbr_metallic_roughness;
        std::copy_n(p.base_color_factor, 4, r.color.begin());
        r.metal = p.metallic_factor; r.rough = p.roughness_factor;
        r.base = texture(p.base_color_texture);
        r.metalRough = texture(p.metallic_roughness_texture);
        return r;
    }
};

} // namespace

bool readGLTF(const uint8_t* data, size_t size, Model& model) {
    cgltf_options options{};
    cgltf_data* parsed = nullptr;
    if (cgltf_parse(&options, data, size, &parsed) != cgltf_result_success) return false;
    std::shared_ptr<cgltf_data> file(parsed, Freer());
    model.owners.push_back(file);
    return readable(*file) && loadBuffers(*file) && cgltf_validate(file.get()) == cgltf_result_success && unpackViews(*file) && Reader(*file, model).read();
}

} // namespace chirami
