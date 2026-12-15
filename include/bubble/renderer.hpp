#pragma once

#include <bubble/animation.hpp>
#include <bubble/bitmap.hpp>
#include <bubble/camera.hpp>
#include <bubble/internal/glm.hpp>
#include <bubble/resources.hpp>

namespace bubble {

struct HemisphereLight {
  Color color;
  Color sky;
  float intensity;
};

struct DirectionalLight {
  glm::vec3 direction;
  Color color;
  float intensity;
};

struct PointLight {
  glm::vec3 position;
  Color color;
  float intensity;
};

struct SpotLight {
  glm::vec3 position;
  glm::vec3 direction;
  Color color;
  float intensity;
  float inner_angle;
  float outer_angle;
};


class Renderer {
public:
  static auto set_clearcolor(Color color) -> void;

  static auto set_camera(Camera camera) -> void;

  static auto draw_light(HemisphereLight light, float intensity = 1.0f) -> void;

  static auto draw_light(DirectionalLight light, float intensity = 1.0f) -> void;

  static auto draw_light(PointLight light, float intensity = 1.0f) -> void;

  static auto draw_light(SpotLight light, float intensity = 1.0f) -> void;

  static auto draw_flatcolor(glm::mat4 location, MeshRef mesh, Color color)
      -> void;

  static auto draw_textured(glm::mat4 location, MeshRef mesh,
                            TextureRef texture) -> void;

  static auto draw_animated(glm::mat4 location, AnimatedMeshRef mesh,
                            TextureRef texture,
                            std::span<const glm::mat4> bone_matrices) -> void;

private:
  Renderer() = delete;
};

} // namespace bubble
