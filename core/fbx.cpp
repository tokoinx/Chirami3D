// Reads Autodesk FBX, binary or text.
#include "model.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <string_view>

#include "third_party/ufbx.h"

namespace chirami {
namespace {

Vec3 vector(ufbx_vec3 v) { return {float(v.x), float(v.y), float(v.z)}; }
float limited(double v, float low = 0, float high = 1) { return std::isfinite(v) ? std::clamp(float(v), low, high) : low; }

class Reader {
public:
    Reader(const ufbx_scene& scene, Model& model) : scene(scene), model(model) {}

    bool read() {
        for (const ufbx_node* node : scene.nodes) {
            if (!node->mesh || !node->visible) continue;
            const ufbx_mesh& mesh = *node->mesh;
            vertices += mesh.num_indices;
            triangles += mesh.num_triangles;
            if (vertices > maximumVertices || triangles > maximumTriangles) return false;
            for (const ufbx_mesh_part& part : mesh.material_parts) add(*node, mesh, part);
        }
        return true;
    }

private:
    const ufbx_scene& scene;
    Model& model;
    size_t vertices = 0, triangles = 0;
    std::map<const ufbx_texture*, int> known;

    void add(const ufbx_node& node, const ufbx_mesh& mesh, const ufbx_mesh_part& source) {
        if (!source.num_triangles) return;
        Part part;
        const ufbx_material* m = source.index < node.materials.count ? node.materials.data[source.index]
                               : source.index < mesh.materials.count ? mesh.materials.data[source.index] : nullptr;
        part.material = material(m);
        const bool local = mesh.skinned_is_local;
        const ufbx_matrix place = node.geometry_to_world, turn = ufbx_matrix_for_normals(&place);
        const bool mirrored = local && ufbx_matrix_determinant(&place) < 0;
        std::vector<uint32_t> corners(mesh.max_face_triangles * 3);
        part.vertices.reserve(source.num_triangles * 3);
        for (uint32_t number : source.face_indices) {
            uint32_t count = ufbx_triangulate_face(corners.data(), corners.size(), &mesh, mesh.faces.data[number]) * 3;
            for (uint32_t i = 0; i < count; i++) {
                size_t at = corners[mirrored ? i / 3 * 3 + 2 - i % 3 : i];
                ufbx_vec3 position = ufbx_get_vertex_vec3(&mesh.skinned_position, at);
                ufbx_vec3 normal = mesh.skinned_normal.exists ? ufbx_get_vertex_vec3(&mesh.skinned_normal, at) : ufbx_vec3{};
                if (local) {
                    position = ufbx_transform_position(&place, position);
                    normal = ufbx_transform_direction(&turn, normal);
                }
                Vertex v;
                v.position = vector(position);
                v.normal = unit(vector(normal));
                if (mesh.vertex_uv.exists) {
                    ufbx_vec2 uv = ufbx_get_vertex_vec2(&mesh.vertex_uv, at);
                    v.u = float(uv.x);
                    v.v = 1 - float(uv.y); // FBX counts from the bottom of the image
                }
                if (mesh.vertex_color.exists) {
                    ufbx_vec4 c = ufbx_get_vertex_vec4(&mesh.vertex_color, at);
                    v.color = {limited(c.x), limited(c.y), limited(c.z), 1};
                }
                part.indices.push_back(static_cast<uint32_t>(part.vertices.size()));
                part.vertices.push_back(v);
            }
        }
        model.parts.push_back(std::move(part));
    }

    /// Only images stored inside the file are used.
    TextureUse texture(const ufbx_material_map& map) {
        TextureUse use;
        const ufbx_texture* texture = map.texture_enabled ? map.texture : nullptr;
        if (texture && texture->type != UFBX_TEXTURE_FILE && texture->file_textures.count) texture = texture->file_textures.data[0];
        if (!texture) return use;
        auto [place, fresh] = known.try_emplace(texture, -1);
        if (fresh) {
            ufbx_blob content = texture->content;
            if (!content.size && texture->video) content = texture->video->content;
            if (content.size) {
                place->second = static_cast<int>(model.pictures.size());
                model.pictures.push_back({static_cast<const uint8_t*>(content.data), content.size});
            }
        }
        use.picture = place->second;
        use.wrapS = texture->wrap_u == UFBX_WRAP_CLAMP ? Wrap::clamp : Wrap::repeat;
        use.wrapT = texture->wrap_v == UFBX_WRAP_CLAMP ? Wrap::clamp : Wrap::repeat;
        return use;
    }

    Material material(const ufbx_material* m) {
        Material r;
        r.doubleSided = true; // FBX files often mix up the sides of their faces
        r.rough = 0.7f;
        r.color = {0.8f, 0.8f, 0.8f, 1};
        if (!m) return r;
        const ufbx_material_map& base = m->pbr.base_color;
        r.base = texture(base);
        float factor = m->pbr.base_factor.has_value ? limited(m->pbr.base_factor.value_real) : 1;
        if (r.base.picture >= 0) r.color = {1, 1, 1, 1}; // the image replaces the color
        else if (base.has_value && !base.texture) r.color = {limited(base.value_vec3.x * factor), limited(base.value_vec3.y * factor), limited(base.value_vec3.z * factor), 1};
        if (m->features.pbr.enabled) { // older kinds of material only guess these
            if (m->pbr.metalness.has_value && !m->pbr.metalness.texture) r.metal = limited(m->pbr.metalness.value_real);
            if (m->pbr.roughness.has_value && !m->pbr.roughness.texture) r.rough = limited(m->pbr.roughness.value_real);
        }
        float opacity = m->pbr.opacity.has_value ? limited(m->pbr.opacity.value_vec3.x) : 1;
        if (opacity > 0.01f && opacity < 0.99f) { r.alpha = Material::Alpha::blend; r.color[3] = opacity; }
        else if (r.base.picture >= 0) { r.alpha = Material::Alpha::mask; r.cutoff = 0.4f; } // leaves and hair are cut out by the image
        const ufbx_material_map& glow = m->pbr.emission_color;
        float strength = m->pbr.emission_factor.has_value ? limited(m->pbr.emission_factor.value_real) : 0;
        if (glow.has_value && !glow.texture) r.emission = {limited(glow.value_vec3.x) * strength, limited(glow.value_vec3.y) * strength, limited(glow.value_vec3.z) * strength};
        return r;
    }
};

} // namespace

bool looksLikeFBX(const uint8_t* data, size_t size) {
    static constexpr std::string_view binary = "Kaydara FBX Binary";
    std::string_view start(reinterpret_cast<const char*>(data), std::min<size_t>(size, 1024));
    if (start.substr(0, binary.size()) == binary) return true;
    return start.find("FBXHeaderExtension") != start.npos || start.find("; FBX") != start.npos;
}

bool readFBX(const uint8_t* data, size_t size, Model& model) {
    ufbx_load_opts options{};
    options.file_format = UFBX_FILE_FORMAT_FBX;
    options.temp_allocator.memory_limit = options.result_allocator.memory_limit = 1'500'000'000;
    options.ignore_animation = true;
    options.evaluate_skinning = true;
    options.generate_missing_normals = true;
    options.node_depth_limit = 512;
    options.target_axes = ufbx_axes_right_handed_y_up;
    std::shared_ptr<ufbx_scene> scene(ufbx_load_memory(data, size, &options, nullptr), ufbx_free_scene);
    if (!scene) return false;
    model.owners.push_back(scene);
    return Reader(*scene, model).read();
}

} // namespace chirami
