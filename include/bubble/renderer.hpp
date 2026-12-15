#pragma once

#include <bubble/animation.hpp>
#include <bubble/color.hpp>
#include <bubble/camera.hpp>
#include <bubble/internal/glm.hpp>
#include <bubble/resources.hpp>

namespace bubble {

struct HemisphereLight {
  Color color{color::ground};
  Color sky{color::sky};
  float intensity{0.45f};
};

struct DirectionalLight {
  glm::vec3 direction{-0.4f, -1.0f, -0.3f};
  Color color{color::sun};
  float intensity{0.8f};
};

struct PointLight {
  glm::vec3 position{0.0f};
  Color color{color::warm_light};
  float intensity{10.0f};
};

struct SpotLight {
  glm::vec3 position{0.0f};
  glm::vec3 direction{0.0f, -1.0f, 0.0f};
  Color color{color::white};
  float intensity{20.0f};
  float inner_angle{glm::radians(20.0f)};
  float outer_angle{glm::radians(30.0f)};
};

struct Fog {
  Color color{color::haze};
  float start{30.0f};
  float end{90.0f};
  float max_density{1.0f};
};

class Renderer {
public:
  static auto set_clearcolor(Color color) -> void;

  static auto set_default_fog(Fog fog) -> void;

  static auto set_camera(Camera camera) -> void;

  static auto draw_light(HemisphereLight light, float intensity = 1.0f) -> void;

  static auto draw_light(DirectionalLight light, float intensity = 1.0f)
      -> void;

  static auto draw_light(PointLight light, float intensity = 1.0f) -> void;

  static auto draw_light(SpotLight light, float intensity = 1.0f) -> void;

  static auto draw_flatcolor(glm::mat4 location, MeshRef mesh, Color color)
      -> void;

  static auto draw_textured(glm::mat4 location, MeshRef mesh,
                            TextureRef texture) -> void;

  static auto draw_animated(glm::mat4 location, AnimatedMeshRef mesh,
                            TextureRef texture,
                            std::span<const glm::mat4> bone_matrices) -> void;

  static auto draw_textured(glm::mat4 location, MeshRef mesh,
                            TextureRef texture, Fog fog) -> void;

  static auto draw_animated(glm::mat4 location, AnimatedMeshRef mesh,
                            TextureRef texture, Fog fog,
                            std::span<const glm::mat4> bone_matrices) -> void;

private:
  Renderer() = delete;
};

} // namespace bubble
