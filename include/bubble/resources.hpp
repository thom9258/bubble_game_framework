#pragma once

#include <bubble/animation.hpp>
#include <bubble/bitmap.hpp>
#include <bubble/initialize_config.hpp>
#include <bubble/internal/glm.hpp>

#include <cstdint>
#include <optional>
#include <span>

namespace bubble {

struct Vertex {
  float position[3];
  float normal[3];
  float texture_coordinate[2];
};

struct BoneVertex {
  int ids[4];
  float weights[4];
};

struct AnimatedVertex {
  float position[3];
  float normal[3];
  float texture_coordinate[2];
  int bone_ids[4];
  float bone_weights[4];
};

using Index = std::uint32_t;

// TODO: all the custom Ref types should use a shared template with a tag
// instead

class MeshRef {
public:
  MeshRef(std::uint32_t index, std::uint32_t generation);
  auto index() const -> std::uint32_t;
  auto generation() const -> std::uint32_t;

private:
  std::uint32_t _index;
  std::uint32_t _generation;
};

class AnimatedMeshRef {
public:
  AnimatedMeshRef(std::uint32_t index, std::uint32_t generation);
  auto index() const -> std::uint32_t;
  auto generation() const -> std::uint32_t;

private:
  std::uint32_t _index;
  std::uint32_t _generation;
};

enum class TextureFilter { Nearest, Linear };
enum class TextureAddressMode { Repeat, ClampToEdge };

struct TextureOptions {
  TextureFilter filter{TextureFilter::Nearest};
  TextureAddressMode address_mode{TextureAddressMode::Repeat};
  float max_anisotrophy{1.0f};
};

class TextureRef {
public:
  TextureRef(std::uint32_t index, std::uint32_t generation);
  auto index() const -> std::uint32_t;
  auto generation() const -> std::uint32_t;

private:
  std::uint32_t _index;
  std::uint32_t _generation;
};

class Resources {
public:
  [[nodiscard]]
  static auto create_mesh(std::span<const Vertex> vertices,
                          std::span<const Index> indices)
      -> std::optional<MeshRef>;

  static auto destroy_mesh(MeshRef ref) -> void;

  [[nodiscard]]
  static auto create_animated_mesh(std::span<const Vertex> vertices,
                                   std::span<const BoneVertex> bone_vertices,
                                   std::span<const Index> indices)
      -> std::optional<AnimatedMeshRef>;

  [[nodiscard]]
  static auto create_animated_mesh(std::span<const AnimatedVertex> vertices,
                                   std::span<const Index> indices)
      -> std::optional<AnimatedMeshRef>;

  static auto destroy_animated_mesh(AnimatedMeshRef ref) -> void;

  [[nodiscard]]
  static auto create_texture(Bitmap &bitmap, TextureOptions options = {})
      -> std::optional<TextureRef>;

  static auto destroy_texture(TextureRef ref) -> void;

  [[nodiscard]]
  static auto primitive_box(float width, float height, float depth)
      -> std::optional<MeshRef>;

  [[nodiscard]]
  static auto primitive_sphere(float radius, std::uint32_t segments,
                               std::uint32_t rings) -> std::optional<MeshRef>;

  [[nodiscard]]
  static auto primitive_capsule(float radius, float height,
                                std::uint32_t segments,
                                std::uint32_t hemisphere_rings)
      -> std::optional<MeshRef>;

  [[nodiscard]]
  static auto default_mesh() -> MeshRef;

  [[nodiscard]]
  static auto default_texture() -> TextureRef;

private:
  Resources() = delete;
};

} // namespace bubble
