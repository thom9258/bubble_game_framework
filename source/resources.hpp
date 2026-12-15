#pragma once

#include <bubble/resources.hpp>

#include "defs.hpp"
#include "generational_array.hpp"
#include "gpu_buffer.hpp"
#include "stb.hpp"
#include "texture.hpp"

namespace bubble {

struct GeneratedMeshData {
  std::vector<Vertex> vertices;
  std::vector<Index> indices;
};

struct MeshSource {
  GPUBuffer vertices;
  GPUBuffer indices;
  std::uint32_t indices_count;
};

struct AnimatedMeshSource {
  GPUBuffer vertices;
  GPUBuffer indices;
  std::uint32_t indices_count;
};

struct TextureSource {
  Texture texture;
};

class ResourcesImpl {
public:
  friend Resources;
  static auto instance() -> ResourcesImpl &;

  [[nodiscard]]
  static auto initialize(const InitializeConfig &config) -> bool;

  static auto destroy() -> void;

  [[nodiscard]]
  auto get(MeshRef ref) -> MeshSource *;

  [[nodiscard]]
  auto get(AnimatedMeshRef ref) -> AnimatedMeshSource *;

  [[nodiscard]]
  auto get(TextureRef ref) -> TextureSource *;

  GenerationalArray<MeshSource, max_gpu_meshes> mesh_sources;
  GenerationalArray<AnimatedMeshSource, max_gpu_animated_meshes>
      animated_mesh_sources;
  GenerationalArray<TextureSource, max_gpu_textures> texture_sources;

  std::optional<MeshRef> default_mesh;
  std::optional<TextureRef> default_texture;

private:
  ResourcesImpl() = default;
};

} // namespace bubble
