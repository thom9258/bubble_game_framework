#pragma once

#include <bubble/animation.hpp>
#include <bubble/internal/glm.hpp>
#include <bubble/internal/imgui.hpp>
#include <bubble/renderer.hpp>

#include "defs.hpp"

// TODO: add a uniform namespace so its uniform::FlatColor instead of
//       FlatColorUniform

namespace bubble {

#define BUBBLE_UNIFORM_ALIGNED(S, M)                                           \
  static_assert(offsetof(S, M) % (sizeof(float) * 4) == 0,                     \
                #S "::" #M " must start on a 16-byte boundary")

struct FlatColorUniform {
  alignas(16) glm::mat4 model;
  alignas(16) glm::mat4 view;
  alignas(16) glm::mat4 projection;
  alignas(16) glm::vec3 color;
};

BUBBLE_UNIFORM_ALIGNED(FlatColorUniform, model);
BUBBLE_UNIFORM_ALIGNED(FlatColorUniform, view);
BUBBLE_UNIFORM_ALIGNED(FlatColorUniform, projection);
BUBBLE_UNIFORM_ALIGNED(FlatColorUniform, color);

struct HemisphereLightUniform {
  alignas(16) glm::vec3 color;
  alignas(16) glm::vec3 sky;
  float intensity;
};

BUBBLE_UNIFORM_ALIGNED(HemisphereLightUniform, color);
BUBBLE_UNIFORM_ALIGNED(HemisphereLightUniform, sky);

struct DirectionalLightUniform {
  alignas(16) glm::vec3 direction;
  alignas(16) glm::vec3 color;
  float intensity;
};

BUBBLE_UNIFORM_ALIGNED(DirectionalLightUniform, direction);
BUBBLE_UNIFORM_ALIGNED(DirectionalLightUniform, color);

struct PointLightUniform {
  alignas(16) glm::vec3 position;
  alignas(16) glm::vec3 color;
  float intensity;
};
BUBBLE_UNIFORM_ALIGNED(PointLightUniform, position);
BUBBLE_UNIFORM_ALIGNED(PointLightUniform, color);

struct SpotLightUniform {
  alignas(16) glm::vec3 position;
  float intensity;
  alignas(16) glm::vec3 direction;
  float cos_inner;
  alignas(16) glm::vec3 color;
  float cos_outer;
};
BUBBLE_UNIFORM_ALIGNED(SpotLightUniform, position);
BUBBLE_UNIFORM_ALIGNED(SpotLightUniform, direction);
BUBBLE_UNIFORM_ALIGNED(SpotLightUniform, color);

struct FogUniform {
  alignas(16) glm::vec3 color;
  float start;
  float end;
  float max_density;
};

BUBBLE_UNIFORM_ALIGNED(FogUniform, color);

struct TextureUniform {
  alignas(16) glm::mat4 model;
  alignas(16) glm::mat4 view;
  alignas(16) glm::mat4 projection;

  HemisphereLightUniform hemisphere_light;
  DirectionalLightUniform directional_light;
  PointLightUniform point_lights[max_point_lights];
  SpotLightUniform spot_lights[max_spot_lights];

  FogUniform fog;
  alignas(16) glm::vec4 tint;
  alignas(8) glm::vec2 uv_offset;
  alignas(8) glm::vec2 uv_scale;
  float alpha_cutoff;
  std::uint32_t unlit;
};

BUBBLE_UNIFORM_ALIGNED(TextureUniform, model);
BUBBLE_UNIFORM_ALIGNED(TextureUniform, view);
BUBBLE_UNIFORM_ALIGNED(TextureUniform, projection);
BUBBLE_UNIFORM_ALIGNED(TextureUniform, hemisphere_light);
BUBBLE_UNIFORM_ALIGNED(TextureUniform, directional_light);
BUBBLE_UNIFORM_ALIGNED(TextureUniform, point_lights);
BUBBLE_UNIFORM_ALIGNED(TextureUniform, spot_lights);
BUBBLE_UNIFORM_ALIGNED(TextureUniform, fog);
BUBBLE_UNIFORM_ALIGNED(TextureUniform, uv_offset);
BUBBLE_UNIFORM_ALIGNED(TextureUniform, alpha_cutoff);

struct AnimatedUniform {
  alignas(16) glm::mat4 model;
  alignas(16) glm::mat4 view;
  alignas(16) glm::mat4 projection;

  HemisphereLightUniform hemisphere_light;
  DirectionalLightUniform directional_light;
  PointLightUniform point_lights[max_point_lights];
  SpotLightUniform spot_lights[max_spot_lights];

  FogUniform fog;
  alignas(16) glm::vec4 tint;
  alignas(8) glm::vec2 uv_offset;
  alignas(8) glm::vec2 uv_scale;
  float alpha_cutoff;
  std::uint32_t unlit;

  alignas(16) glm::mat4 animation_bones[max_animation_bones];
};

BUBBLE_UNIFORM_ALIGNED(AnimatedUniform, model);
BUBBLE_UNIFORM_ALIGNED(AnimatedUniform, view);
BUBBLE_UNIFORM_ALIGNED(AnimatedUniform, projection);
BUBBLE_UNIFORM_ALIGNED(AnimatedUniform, hemisphere_light);
BUBBLE_UNIFORM_ALIGNED(AnimatedUniform, directional_light);
BUBBLE_UNIFORM_ALIGNED(AnimatedUniform, point_lights);
BUBBLE_UNIFORM_ALIGNED(AnimatedUniform, spot_lights);
BUBBLE_UNIFORM_ALIGNED(AnimatedUniform, fog);
BUBBLE_UNIFORM_ALIGNED(AnimatedUniform, uv_offset);
BUBBLE_UNIFORM_ALIGNED(AnimatedUniform, alpha_cutoff);
BUBBLE_UNIFORM_ALIGNED(AnimatedUniform, animation_bones);

constexpr auto to_uniform(Color color) -> glm::vec4 {
  return glm::vec4{static_cast<float>(color.r) / 255.0f,
                   static_cast<float>(color.g) / 255.0f,
                   static_cast<float>(color.b) / 255.0f,
                   static_cast<float>(color.a) / 255.0f};
}
constexpr auto to_uniform(HemisphereLight l) -> HemisphereLightUniform {
  auto u = HemisphereLightUniform{};
  u.color[0] = l.color.r / 255.0f;
  u.color[1] = l.color.g / 255.0f;
  u.color[2] = l.color.b / 255.0f;
  u.sky[0] = l.sky.r / 255.0f;
  u.sky[1] = l.sky.g / 255.0f;
  u.sky[2] = l.sky.b / 255.0f;
  u.intensity = l.intensity;
  return u;
}
constexpr auto to_uniform(DirectionalLight l) -> DirectionalLightUniform {
  auto u = DirectionalLightUniform{};
  u.direction = l.direction;
  u.color[0] = l.color.r / 255.0f;
  u.color[1] = l.color.g / 255.0f;
  u.color[2] = l.color.b / 255.0f;
  u.intensity = l.intensity;
  return u;
}
constexpr auto to_uniform(PointLight l) -> PointLightUniform {
  auto u = PointLightUniform{};
  u.position = l.position;
  u.color[0] = l.color.r / 255.0f;
  u.color[1] = l.color.g / 255.0f;
  u.color[2] = l.color.b / 255.0f;
  u.intensity = l.intensity;
  return u;
}
constexpr auto to_uniform(SpotLight l) -> SpotLightUniform {
  auto u = SpotLightUniform{};
  u.position = l.position;
  u.direction = glm::normalize(l.direction);
  u.color = glm::vec3(l.color.r, l.color.g, l.color.b) / 255.0f;
  u.intensity = l.intensity;
  u.cos_outer = std::cos(l.outer_angle);
  u.cos_inner = std::max(std::cos(l.inner_angle), u.cos_outer + 1e-4f);
  return u;
}
constexpr auto to_uniform(Fog f) -> FogUniform {
  auto u = FogUniform{};
  u.color[0] = f.color.r / 255.0f;
  u.color[1] = f.color.g / 255.0f;
  u.color[2] = f.color.b / 255.0f;
  u.start = f.start;
  u.end = f.end;
  u.max_density = f.max_density;
  return u;
}

} // namespace bubble
