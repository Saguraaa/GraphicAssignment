#include "GltfLoader.h"
#define CGLTF_IMPLEMENTATION
#include "cgltf.h"
#include <cmath>
#include <algorithm>
#include <fstream>
#include <string_view>
#include <unordered_map>

namespace {
using std::runtime_error;

std::string decodedName(const char* name) {
    std::string result = name ? name : "";
    if (!result.empty()) result.resize(cgltf_decode_string(result.data()));
    return result;
}

// 只读 GLB 自带的 BIN 块。先检查偏移和跨度，避免在校验索引时访问越界。
void checkBuffers(cgltf_data& data, const cgltf_options& options) {
    if (data.buffers_count != 1 || data.buffers[0].uri || !data.bin ||
        cgltf_load_buffers(&options, &data, nullptr) != cgltf_result_success)
        throw runtime_error("Expected a single embedded GLB buffer");
    for (size_t i = 0; i < data.buffer_views_count; ++i) {
        const auto& v = data.buffer_views[i];
        if (v.has_meshopt_compression) throw runtime_error("Disable Meshopt compression");
        if (!v.size || v.offset > v.buffer->size || v.size > v.buffer->size - v.offset)
            throw runtime_error("Invalid buffer view " + std::to_string(i));
    }
    for (size_t i = 0; i < data.accessors_count; ++i) {
        const auto& a = data.accessors[i];
        const size_t bytes = cgltf_calc_size(a.type, a.component_type);
        const auto* v = a.buffer_view;
        if (a.is_sparse || !v) throw runtime_error("Export dense, uncompressed mesh data");
        if (!a.count || !bytes || a.stride < bytes || a.offset > v->size ||
            bytes > v->size - a.offset || a.count - 1 > (v->size - a.offset - bytes) / a.stride)
            throw runtime_error("Invalid accessor " + std::to_string(i));
    }
    if (cgltf_validate(&data) != cgltf_result_success)
        throw runtime_error("Invalid glTF structure or indices");
}

glm::vec4 readVector(const cgltf_accessor* accessor, size_t index) {
    glm::vec4 value(0);
    if (!cgltf_accessor_read_float(accessor, index, glm::value_ptr(value), 4) ||
        glm::any(glm::isnan(value)) || glm::any(glm::isinf(value)))
        throw runtime_error("Invalid vertex data");
    return value;
}

TriMesh triangles(const cgltf_primitive& primitive, const MeshMaterial& material) {
    if (primitive.type != cgltf_primitive_type_triangles || primitive.targets_count ||
        primitive.has_draco_mesh_compression)
        throw runtime_error("Expected uncompressed triangles without morph targets");
    const auto* position = cgltf_find_accessor(&primitive, cgltf_attribute_type_position, 0);
    const auto* normal = cgltf_find_accessor(&primitive, cgltf_attribute_type_normal, 0);
    const auto* uv = cgltf_find_accessor(&primitive, cgltf_attribute_type_texcoord, 0);
    const auto* tangent = cgltf_find_accessor(&primitive, cgltf_attribute_type_tangent, 0);
    const auto* color = cgltf_find_accessor(&primitive, cgltf_attribute_type_color, 0);
    if (!position || position->type != cgltf_type_vec3 || (normal && normal->type != cgltf_type_vec3) ||
        (uv && uv->type != cgltf_type_vec2) || (tangent && tangent->type != cgltf_type_vec4) ||
        (color && color->type != cgltf_type_vec3 && color->type != cgltf_type_vec4))
        throw runtime_error("Missing POSITION or invalid vertex attributes");
    if (!uv && (!material.baseColorMap.empty() || !material.normalMap.empty() ||
                !material.metallicRoughnessMap.empty() || !material.aoMap.empty()))
        throw runtime_error("Missing TEXCOORD_0 for material " + material.name);

    // 沿用 TriMesh 的逐三角形布局。材质因子留给着色器，与顶点颜色和贴图相乘。
    TriMesh mesh;
    mesh.hasUV=uv!=nullptr;
    const size_t count = primitive.indices ? primitive.indices->count : position->count;
    if (!count || count % 3) throw runtime_error("Incomplete triangle");
    mesh.vertices.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        const size_t j = primitive.indices ? cgltf_accessor_read_index(primitive.indices, i) : i;
        if (j >= position->count) throw runtime_error("Vertex index out of bounds");
        MeshVertex v{glm::vec3(readVector(position, j)), glm::vec3(0), glm::vec3(1), 1, 1};
        if (normal) v.normal = glm::vec3(readVector(normal, j));
        if (uv) v.uv = glm::vec2(readVector(uv, j));
        if (tangent && normal) v.tangent = readVector(tangent, j);
        if (color) v.color = glm::vec3(readVector(color, j));
        mesh.vertices.push_back(v);
        if (!normal && i % 3 == 2) {
            auto* face = mesh.vertices.data() + i - 2;
            const auto n = glm::cross(face[1].position - face[0].position,
                                      face[2].position - face[0].position);
            face[0].normal = face[1].normal = face[2].normal =
                glm::dot(n,n) > 0 ? glm::normalize(n) : glm::vec3(0,1,0);
        }
    }
    return mesh;
}

// 缓存键仅在一次解析期间有效。最终的 Model 不引用 cgltf 或源文件缓冲区。
struct Importer {
    Model model;
    std::unordered_map<const cgltf_image*, TextureSource> images;
    std::unordered_map<const cgltf_material*, int> materials;
    std::unordered_map<const cgltf_mesh*, std::vector<int>> meshes;

    TextureSource texture(const cgltf_texture_view& view) {
        if (!view.texture) return {};
        if (view.texcoord != 0 || view.has_transform)
            throw runtime_error("Use TEXCOORD_0 and bake texture transforms into UVs");
        const auto* image = view.texture->image;
        if (!image || image->uri || !image->buffer_view || !image->mime_type ||
            (std::string_view(image->mime_type) != "image/png" &&
             std::string_view(image->mime_type) != "image/jpeg"))
            throw runtime_error("Expected an embedded PNG or JPEG texture");
        auto& source = images[image];
        if (!source.bytes) {
            const auto* data = cgltf_buffer_view_data(image->buffer_view);
            source.bytes = std::make_shared<std::vector<unsigned char>>(data, data + image->buffer_view->size);
        }
        return source;
    }

    int material(const cgltf_material* src) {
        auto [it, added] = materials.emplace(src, int(model.materials.size()));
        if (!added) return it->second;
        auto& m = model.materials.emplace_back();
        m.metallic = 1; // glTF 默认材质
        if (!src) return it->second;
        m.name = decodedName(src->name);
        if (src->alpha_mode == cgltf_alpha_mode_blend || src->unlit || src->has_pbr_specular_glossiness)
            throw runtime_error("Use OPAQUE or MASK metallic-roughness materials: " + m.name);
        const auto& pbr = src->pbr_metallic_roughness;
        m.baseColor = glm::make_vec3(pbr.base_color_factor);
        m.metallic = pbr.metallic_factor;
        m.roughness = pbr.roughness_factor;
        m.doubleSided = src->double_sided != 0;
        if(src->alpha_mode==cgltf_alpha_mode_mask)
            m.alphaCutoff=src->alpha_cutoff/std::max(pbr.base_color_factor[3],1.e-6f);
        m.baseColorMap = texture(pbr.base_color_texture);
        m.metallicRoughnessMap = texture(pbr.metallic_roughness_texture);
        m.normalMap = texture(src->normal_texture);
        m.aoMap = texture(src->occlusion_texture);
        if (src->normal_texture.texture) m.normalScale = src->normal_texture.scale;
        if (src->occlusion_texture.texture) m.occlusionStrength = src->occlusion_texture.scale;
        return it->second;
    }

    // 先保存父节点，再递归处理子节点。无网格的 Empty 也可能是旋转轴心。
    void visit(const cgltf_node& src, int parent = -1, int depth = 0) {
        if (depth > 256) throw runtime_error("Node hierarchy too deep");
        if (src.skin || src.has_mesh_gpu_instancing)
            throw runtime_error("Use rigid nodes without skinning or GPU instancing");
        const int index = int(model.nodes.size());
        auto& node = model.nodes.emplace_back();
        node.name = decodedName(src.name);
        node.parent = parent;
        cgltf_node_transform_local(&src, glm::value_ptr(node.local));
        if (src.mesh) {
            auto& parts = meshes[src.mesh];
            if (parts.empty()) {
                for (size_t i = 0; i < src.mesh->primitives_count; ++i) {
                    const auto& primitive = src.mesh->primitives[i];
                    const int id = material(primitive.material);
                    parts.push_back(int(model.parts.size()));
                    model.parts.push_back({triangles(primitive, model.materials[id]), id});
                }
            }
            node.parts = parts;
        }
        for (size_t i = 0; i < src.children_count; ++i)
            visit(*src.children[i], index, depth + 1);
    }
};
}

Model loadGlb(const fs::path& path) try {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const std::streamoff size = file.tellg();
    if (size <= 0 || size > UINT32_MAX) throw runtime_error("Cannot read GLB or invalid size");
    std::vector<char> bytes(static_cast<size_t>(size));
    if (!file.seekg(0).read(bytes.data(), size)) throw runtime_error("Truncated GLB");

    cgltf_options options{};
    options.type = cgltf_file_type_glb;
    cgltf_data* raw = nullptr;
    if (cgltf_parse(&options, bytes.data(), bytes.size(), &raw) != cgltf_result_success)
        throw runtime_error("Invalid GLB 2.0 file");
    std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data(raw, cgltf_free);
    if (!data->asset.version || std::string_view(data->asset.version) != "2.0" || !data->scenes_count)
        throw runtime_error("Expected a glTF 2.0 scene");
    if (data->extensions_required_count)
        throw runtime_error(std::string("Unsupported required extension: ") + data->extensions_required[0]);
    checkBuffers(*data, options);
    const auto* scene = data->scene ? data->scene : data->scenes;
    Importer importer;
    for (size_t i = 0; i < scene->nodes_count; ++i)
        importer.visit(*scene->nodes[i]);
    if (importer.model.parts.empty()) throw runtime_error("No geometry in selected scene");
    return std::move(importer.model);
} catch (const std::exception& error) {
    throw runtime_error(path.u8string() + ": " + error.what());
}
