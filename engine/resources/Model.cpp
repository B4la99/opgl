#include "resources/Model.h"

#include "resources/AssetFiles.h"
#include "core/Log.h"

#include <cgltf.h>

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace fs = std::filesystem;

namespace {

struct Guard {
    cgltf_data* data;
    ~Guard() {
        if (data) cgltf_free(data);
    }
};

glm::mat4 worldMatrix(const cgltf_node* node) {
    float m[16];
    cgltf_node_transform_world(node, m);
    return glm::make_mat4(m);
}

int jointIndexOf(const cgltf_skin* skin, const cgltf_node* node) {
    if (!node) return -1;
    for (cgltf_size i = 0; i < skin->joints_count; ++i)
        if (skin->joints[i] == node) return static_cast<int>(i);
    return -1;
}

// Lokale Transformation eines Nodes als T/R/S (Matrix-Nodes werden zerlegt)
void nodeLocalTRS(const cgltf_node* n, glm::vec3& t, glm::quat& r, glm::vec3& s) {
    t = glm::vec3(0.0f);
    r = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    s = glm::vec3(1.0f);
    if (n->has_matrix) {
        const glm::mat4 m = glm::make_mat4(n->matrix);
        t = glm::vec3(m[3]);
        s = glm::vec3(glm::length(glm::vec3(m[0])), glm::length(glm::vec3(m[1])), glm::length(glm::vec3(m[2])));
        glm::mat3 rot(glm::vec3(m[0]) / (s.x > 1e-8f ? s.x : 1.0f), glm::vec3(m[1]) / (s.y > 1e-8f ? s.y : 1.0f),
                      glm::vec3(m[2]) / (s.z > 1e-8f ? s.z : 1.0f));
        r = glm::normalize(glm::quat_cast(rot));
        return;
    }
    if (n->has_translation) t = glm::vec3(n->translation[0], n->translation[1], n->translation[2]);
    if (n->has_rotation) r = glm::quat(n->rotation[3], n->rotation[0], n->rotation[1], n->rotation[2]);  // w, x, y, z
    if (n->has_scale) s = glm::vec3(n->scale[0], n->scale[1], n->scale[2]);
}

}  // namespace

int ModelData::findClip(const std::string& name) const {
    for (size_t i = 0; i < clips.size(); ++i)
        if (clips[i].name == name) return static_cast<int>(i);
    return -1;
}

bool loadGltf(const fs::path& path, ModelData& out, std::string& error) {
    out = ModelData{};
    const std::string p = path.string();

    cgltf_options options{};
    cgltf_data* data = nullptr;
    if (cgltf_parse_file(&options, p.c_str(), &data) != cgltf_result_success) {
        error = "glTF nicht lesbar: " + p;
        return false;
    }
    Guard guard{data};
    if (cgltf_load_buffers(&options, data, p.c_str()) != cgltf_result_success) {
        error = "glTF-Buffer fehlen (.bin neben der Datei?): " + p;
        return false;
    }

    // ---- Bilder
    for (cgltf_size i = 0; i < data->images_count; ++i) {
        const cgltf_image& img = data->images[i];
        ImageData id;
        if (img.buffer_view) {
            const uint8_t* base = static_cast<const uint8_t*>(img.buffer_view->buffer->data);
            id.bytes.assign(base + img.buffer_view->offset, base + img.buffer_view->offset + img.buffer_view->size);
        } else if (img.uri && std::strncmp(img.uri, "data:", 5) != 0) {
            std::string uri = img.uri;
            std::vector<char> tmp(uri.begin(), uri.end());
            tmp.push_back('\0');
            cgltf_decode_uri(tmp.data());  // %20 usw.
            id.uri = tmp.data();
        } else if (img.uri) {
            LOG_WARN("%s: Bild als data-URI wird nicht unterstuetzt (bitte .glb verwenden)", p.c_str());
        }
        out.images.push_back(std::move(id));
    }

    // ---- Skelett (erster Skin)
    const cgltf_skin* skin = data->skins_count > 0 ? &data->skins[0] : nullptr;
    if (skin) {
        for (cgltf_size i = 0; i < skin->joints_count; ++i) {
            const cgltf_node* n = skin->joints[i];
            JointInfo j;
            j.name = n->name ? n->name : "joint" + std::to_string(i);
            j.parent = jointIndexOf(skin, n->parent);
            nodeLocalTRS(n, j.translation, j.rotation, j.scale);
            if (j.parent < 0 && n->parent) j.rootParent = worldMatrix(n->parent);
            if (skin->inverse_bind_matrices) {
                float m[16];
                if (cgltf_accessor_read_float(skin->inverse_bind_matrices, i, m, 16)) j.inverseBind = glm::make_mat4(m);
            }
            out.joints.push_back(std::move(j));
        }
    }

    // ---- Meshes
    for (cgltf_size ni = 0; ni < data->nodes_count; ++ni) {
        const cgltf_node& node = data->nodes[ni];
        if (!node.mesh) continue;

        const bool nodeSkinned = skin && node.skin == skin;
        const glm::mat4 world = worldMatrix(&node);
        const glm::mat3 normalMat = glm::transpose(glm::inverse(glm::mat3(world)));

        for (cgltf_size pi = 0; pi < node.mesh->primitives_count; ++pi) {
            const cgltf_primitive& prim = node.mesh->primitives[pi];
            if (prim.type != cgltf_primitive_type_triangles) continue;

            const cgltf_accessor *posA = nullptr, *norA = nullptr, *uvA = nullptr, *jntA = nullptr, *wgtA = nullptr;
            for (cgltf_size ai = 0; ai < prim.attributes_count; ++ai) {
                const cgltf_attribute& a = prim.attributes[ai];
                if (a.index != 0) continue;
                if (a.type == cgltf_attribute_type_position) posA = a.data;
                else if (a.type == cgltf_attribute_type_normal) norA = a.data;
                else if (a.type == cgltf_attribute_type_texcoord) uvA = a.data;
                else if (a.type == cgltf_attribute_type_joints) jntA = a.data;
                else if (a.type == cgltf_attribute_type_weights) wgtA = a.data;
            }
            if (!posA) continue;

            MeshData mesh;
            mesh.name = node.mesh->name ? node.mesh->name : (node.name ? node.name : "mesh");
            mesh.skinned = nodeSkinned && jntA && wgtA;

            mesh.vertices.resize(posA->count);
            for (cgltf_size v = 0; v < posA->count; ++v) {
                ModelVertex& mv = mesh.vertices[v];
                float f[4] = {0, 0, 0, 0};
                cgltf_accessor_read_float(posA, v, f, 3);
                mv.position = glm::vec3(f[0], f[1], f[2]);
                if (norA && cgltf_accessor_read_float(norA, v, f, 3)) mv.normal = glm::normalize(glm::vec3(f[0], f[1], f[2]));
                if (uvA && cgltf_accessor_read_float(uvA, v, f, 2)) mv.uv = glm::vec2(f[0], f[1]);

                if (mesh.skinned) {
                    cgltf_uint j[4] = {0, 0, 0, 0};
                    cgltf_accessor_read_uint(jntA, v, j, 4);
                    cgltf_accessor_read_float(wgtA, v, f, 4);
                    float sum = f[0] + f[1] + f[2] + f[3];
                    for (int k = 0; k < 4; ++k) {
                        mv.joints[k] = static_cast<uint8_t>(std::min<cgltf_uint>(j[k], 255));
                        mv.weights[k] = sum > 1e-6f ? f[k] / sum : (k == 0 ? 1.0f : 0.0f);
                    }
                } else {
                    // Statisch: Node-Transformation fest einrechnen
                    mv.position = glm::vec3(world * glm::vec4(mv.position, 1.0f));
                    mv.normal = glm::normalize(normalMat * mv.normal);
                }
            }

            if (prim.indices) {
                mesh.indices.resize(prim.indices->count);
                for (cgltf_size i = 0; i < prim.indices->count; ++i)
                    mesh.indices[i] = static_cast<uint32_t>(cgltf_accessor_read_index(prim.indices, i));
            } else {
                mesh.indices.resize(posA->count);
                for (cgltf_size i = 0; i < posA->count; ++i) mesh.indices[i] = static_cast<uint32_t>(i);
            }

            if (prim.material) {
                const cgltf_material& mat = *prim.material;
                auto imageOf = [&](const cgltf_texture_view& v) {
                    return (v.texture && v.texture->image) ? static_cast<int>(cgltf_image_index(data, v.texture->image)) : -1;
                };
                mesh.normalImage = imageOf(mat.normal_texture);
                mesh.emissiveImage = imageOf(mat.emissive_texture);
                mesh.emissive = glm::vec3(mat.emissive_factor[0], mat.emissive_factor[1], mat.emissive_factor[2]);
                mesh.doubleSided = mat.double_sided != 0;
                mesh.blend = mat.alpha_mode == cgltf_alpha_mode_blend;
                if (mat.has_pbr_metallic_roughness) {
                    mesh.metallic = mat.pbr_metallic_roughness.metallic_factor;
                    mesh.roughness = mat.pbr_metallic_roughness.roughness_factor;
                    mesh.ormImage = imageOf(mat.pbr_metallic_roughness.metallic_roughness_texture);
                }
            }
            if (prim.material && prim.material->has_pbr_metallic_roughness) {
                const auto& pbr = prim.material->pbr_metallic_roughness;
                mesh.baseColor = glm::vec4(pbr.base_color_factor[0], pbr.base_color_factor[1], pbr.base_color_factor[2],
                                           pbr.base_color_factor[3]);
                if (pbr.base_color_texture.texture && pbr.base_color_texture.texture->image)
                    mesh.image = static_cast<int>(cgltf_image_index(data, pbr.base_color_texture.texture->image));
            }

            out.meshes.push_back(std::move(mesh));
        }
    }

    // ---- Animationen
    for (cgltf_size ai = 0; ai < data->animations_count; ++ai) {
        const cgltf_animation& a = data->animations[ai];
        AnimClip clip;
        clip.name = a.name ? a.name : "anim" + std::to_string(ai);

        for (cgltf_size ci = 0; ci < a.channels_count; ++ci) {
            const cgltf_animation_channel& ch = a.channels[ci];
            if (!skin || !ch.target_node || !ch.sampler) continue;
            const int joint = jointIndexOf(skin, ch.target_node);
            if (joint < 0) continue;

            AnimChannel ac;
            ac.joint = joint;
            int comps = 3;
            switch (ch.target_path) {
                case cgltf_animation_path_type_translation: ac.path = AnimChannel::Path::Translation; break;
                case cgltf_animation_path_type_rotation:
                    ac.path = AnimChannel::Path::Rotation;
                    comps = 4;
                    break;
                case cgltf_animation_path_type_scale: ac.path = AnimChannel::Path::Scale; break;
                default: continue;
            }
            ac.step = ch.sampler->interpolation == cgltf_interpolation_type_step;
            const bool cubic = ch.sampler->interpolation == cgltf_interpolation_type_cubic_spline;

            const cgltf_accessor* in = ch.sampler->input;
            const cgltf_accessor* val = ch.sampler->output;
            if (!in || !val || in->count == 0) continue;

            for (cgltf_size k = 0; k < in->count; ++k) {
                float t = 0.0f;
                cgltf_accessor_read_float(in, k, &t, 1);
                float f[4] = {0, 0, 0, 1};
                // Cubic Spline: pro Keyframe [In-Tangente, Wert, Out-Tangente]; wir nehmen nur den Wert
                const cgltf_size valueIndex = cubic ? k * 3 + 1 : k;
                if (valueIndex >= val->count) break;
                cgltf_accessor_read_float(val, valueIndex, f, static_cast<cgltf_size>(comps));
                ac.times.push_back(t);
                ac.values.emplace_back(f[0], f[1], f[2], f[3]);
                clip.duration = std::max(clip.duration, t);
            }
            if (!ac.times.empty()) clip.channels.push_back(std::move(ac));
        }
        out.clips.push_back(std::move(clip));
    }

    if (out.meshes.empty()) {
        error = "glTF enthaelt keine Dreiecks-Meshes: " + p;
        return false;
    }
    return true;
}

bool loadGltfFromAssets(const AssetFiles& assets, const std::string& name, ModelData& out, std::string& error) {
    fs::path path;
    if (!assets.resolve(name, path)) {
        error = "Modell nicht gefunden: " + name;
        return false;
    }
    if (!loadGltf(path, out, error)) return false;

    // Externe Bilder ueber die Packs suchen (ein Pack darf nur die Textur ersetzen)
    const size_t slash = name.find_last_of('/');
    const std::string dir = slash == std::string::npos ? "" : name.substr(0, slash + 1);
    for (ImageData& img : out.images) {
        if (!img.bytes.empty() || img.uri.empty()) continue;
        if (!assets.readBytes(dir + img.uri, img.bytes)) LOG_WARN("Textur fehlt: %s%s", dir.c_str(), img.uri.c_str());
    }
    return true;
}
