#pragma once

#include <bubble/internal/glm.hpp>
#include <bubble/renderer.hpp>
#include <bubble/assets.hpp>

#include <expected>
#include <string>
#include <variant>
#include <vector>

namespace bubble {

enum class GltfAlphaMode { Opaque, Mask, Blend };

struct GltfMesh {
  std::vector<Vertex> vertices;
  std::vector<BoneVertex> bone_vertices;
  std::vector<Index> indices;
  std::optional<std::size_t> material;
  std::string extras;
};

struct GltfMaterial {
  std::string name;
  std::optional<std::size_t> diffuse;
  GltfAlphaMode alpha_mode{GltfAlphaMode::Opaque};
  float alpha_cutoff{0.5f};
  bool is_double_sided{false};
  bool is_unlit{false};
  std::string extras;
};

struct GltfLight {
  std::string name;
  std::variant<DirectionalLight, PointLight, SpotLight> light;
  float range{0.0f};
  std::string extras;
};

struct GltfModel {
  std::string name;
  glm::mat4 transform;
  std::vector<std::size_t> meshes;
  std::optional<std::size_t> light;
  std::vector<GltfModel> children;
  std::string extras;
};

struct GltfAnimation {
  std::string name;
  animation::Animation animation;
};

struct GltfScene {
  std::vector<GltfModel> roots;
  std::vector<GltfMesh> meshes;
  std::vector<GltfMaterial> materials;
  std::vector<Bitmap> bitmaps;
  std::vector<GltfAnimation> animations;
  std::vector<GltfLight> lights;
  std::string extras;
};

struct ModelTreeSkinnedMesh {
  AnimatedMeshRef mesh;
  TextureRef texture;
  DrawOptions options;
};

struct ModelTreeMesh {
  MeshRef mesh;
  TextureRef texture;
  DrawOptions options;
};

struct ModelTreeNode {
  std::string name;
  glm::mat4 transform{1.0f};
  std::vector<ModelTreeMesh> meshes;
  std::vector<ModelTreeSkinnedMesh> skinned_meshes;
  std::vector<ModelTreeNode> children;
};

struct ModelTree {
  std::vector<ModelTreeNode> roots;
  std::vector<MeshRef> unique_meshes;
  std::vector<AnimatedMeshRef> unique_animated_meshes;
  std::vector<TextureRef> unique_textures;
};

struct Model {
  GltfScene scene;
  ModelTree tree;
};

enum class PlayMode {
  Once,
  Loop,
};

class Animator {
public:
  Animator() = default;
  explicit Animator(Model &model);
  auto play(std::string_view clip, PlayMode mode = PlayMode::Loop,
            bool restart = false) -> bool;
  auto update(double dt) -> void;
  auto finished() const -> bool;
  auto bone_matrices() const -> std::span<const glm::mat4>;

private:
  Model *_model = nullptr;
  std::optional<std::size_t> _clip;
  PlayMode _mode = PlayMode::Loop;
  double _time = 0.0;
  bool _finished = false;
  std::vector<glm::mat4> _bones;
};

auto load_gltf_scene(std::filesystem::path path)
    -> std::expected<GltfScene, std::string>;

[[nodiscard]]
auto create_model_tree(GltfScene &scene)
    -> std::expected<ModelTree, std::string>;

auto destroy_model_tree(ModelTree &tree) -> void;

auto draw_model_tree(const ModelTree &tree, glm::mat4 transform) -> void;

auto load_model(std::filesystem::path path)
    -> std::expected<Model, std::string>;

auto draw_model(const Model &model, glm::mat4 transform) -> void;

auto draw_model(const Model &model, glm::mat4 transform,
                const Animator &animator) -> void;

auto draw_model_lights(const Model &model, glm::mat4 transform, float intensity = 1.0f) -> void;

auto unload_model(Model &model) -> void;

} // namespace bubble
