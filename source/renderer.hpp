#pragma once

#include <bubble/animation.hpp>
#include <bubble/internal/glm.hpp>
#include <bubble/internal/imgui.hpp>
#include <bubble/renderer.hpp>
#include <bubble/timer.hpp>

#include "defs.hpp"
#include "flat_sorted_set.hpp"
#include "task_graph.hpp"
#include "texture.hpp"
#include "uniform_arena.hpp"

#include <cstddef>

namespace bubble {

struct DrawFlatColor {
  glm::mat4 location;
  MeshRef mesh;
  Color color;
};

struct DrawTexture {
  glm::mat4 location;
  MeshRef mesh;
  TextureRef diffuse;
  std::optional<Fog> fog;
};

struct DrawAnimation {
  glm::mat4 location;
  AnimatedMeshRef mesh;
  TextureRef diffuse;
  std::optional<Fog> fog;
  std::vector<glm::mat4> bone_matrices;
};

#define BUBBLE_UNIFORM_ALIGNED(S, M)                                           \
  static_assert(offsetof(S, M) % (sizeof(float) * 4) == 0,                     \
                #S "::" #M " must start on a 16-byte boundary")

struct FlatColorUniform {
  glm::mat4 model;
  glm::mat4 view;
  glm::mat4 projection;
  alignas(sizeof(glm::vec4)) glm::vec3 color;
};

BUBBLE_UNIFORM_ALIGNED(FlatColorUniform, model);
BUBBLE_UNIFORM_ALIGNED(FlatColorUniform, view);
BUBBLE_UNIFORM_ALIGNED(FlatColorUniform, projection);
BUBBLE_UNIFORM_ALIGNED(FlatColorUniform, color);

struct HemisphereLightUniform {
  alignas(sizeof(glm::vec4)) glm::vec3 color;
  alignas(sizeof(glm::vec4)) glm::vec3 sky;
  float intensity;
};

BUBBLE_UNIFORM_ALIGNED(HemisphereLightUniform, color);
BUBBLE_UNIFORM_ALIGNED(HemisphereLightUniform, sky);

struct DirectionalLightUniform {
  alignas(sizeof(glm::vec4)) glm::vec3 direction;
  alignas(sizeof(glm::vec4)) glm::vec3 color;
  float intensity;
};

BUBBLE_UNIFORM_ALIGNED(DirectionalLightUniform, direction);
BUBBLE_UNIFORM_ALIGNED(DirectionalLightUniform, color);

struct PointLightUniform {
  alignas(sizeof(glm::vec4)) glm::vec3 position;
  alignas(sizeof(glm::vec4)) glm::vec3 color;
  float intensity;
};
BUBBLE_UNIFORM_ALIGNED(PointLightUniform, position);
BUBBLE_UNIFORM_ALIGNED(PointLightUniform, color);

struct SpotLightUniform {
  alignas(sizeof(glm::vec4)) glm::vec3 position;
  float intensity;
  alignas(sizeof(glm::vec4)) glm::vec3 direction;
  float cos_inner;
  alignas(sizeof(glm::vec4)) glm::vec3 color;
  float cos_outer;
};
BUBBLE_UNIFORM_ALIGNED(SpotLightUniform, position);
BUBBLE_UNIFORM_ALIGNED(SpotLightUniform, direction);
BUBBLE_UNIFORM_ALIGNED(SpotLightUniform, color);

struct FogUniform {
  alignas(sizeof(glm::vec4)) glm::vec3 color;
  float start;
  float end;
  float max_density;
};

BUBBLE_UNIFORM_ALIGNED(FogUniform, color);


struct TextureUniform {
  glm::mat4 model;
  glm::mat4 view;
  glm::mat4 projection;

  HemisphereLightUniform hemisphere_light;
  DirectionalLightUniform directional_light;
  PointLightUniform point_lights[max_point_lights];
  SpotLightUniform spot_lights[max_spot_lights];
  FogUniform fog;
};

BUBBLE_UNIFORM_ALIGNED(TextureUniform, model);
BUBBLE_UNIFORM_ALIGNED(TextureUniform, view);
BUBBLE_UNIFORM_ALIGNED(TextureUniform, projection);
BUBBLE_UNIFORM_ALIGNED(TextureUniform, hemisphere_light);
BUBBLE_UNIFORM_ALIGNED(TextureUniform, directional_light);
BUBBLE_UNIFORM_ALIGNED(TextureUniform, point_lights);
BUBBLE_UNIFORM_ALIGNED(TextureUniform, spot_lights);
BUBBLE_UNIFORM_ALIGNED(TextureUniform, fog);

struct AnimatedUniform {
  glm::mat4 model;
  glm::mat4 view;
  glm::mat4 projection;

  HemisphereLightUniform hemisphere_light;
  DirectionalLightUniform directional_light;
  PointLightUniform point_lights[max_point_lights];
  SpotLightUniform spot_lights[max_spot_lights];
  FogUniform fog;

  glm::mat4 animation_bones[max_animation_bones];
};

BUBBLE_UNIFORM_ALIGNED(AnimatedUniform, model);
BUBBLE_UNIFORM_ALIGNED(AnimatedUniform, view);
BUBBLE_UNIFORM_ALIGNED(AnimatedUniform, projection);
BUBBLE_UNIFORM_ALIGNED(AnimatedUniform, hemisphere_light);
BUBBLE_UNIFORM_ALIGNED(AnimatedUniform, directional_light);
BUBBLE_UNIFORM_ALIGNED(AnimatedUniform, point_lights);
BUBBLE_UNIFORM_ALIGNED(AnimatedUniform, spot_lights);
BUBBLE_UNIFORM_ALIGNED(AnimatedUniform, fog);
BUBBLE_UNIFORM_ALIGNED(AnimatedUniform, animation_bones);

class RendererImpl {
public:
  friend Renderer;
  static auto instance() -> RendererImpl &;

  [[nodiscard]]
  static auto initialize(const InitializeConfig &config) -> bool;

  static auto destroy() -> void;

  static auto begin_frame() -> void;

  static auto end_frame() -> void;

  Timer deltatime_timer;
  double deltatime{0};
  double fixed_update_max_safe_deltatime{0.25};
  double fixed_update_accumulated_time{0.0};
  double fixed_update_deltatime{1.0 / 60.0};
  std::uint32_t fixed_update_max_steps{8};

  Color clearcolor{255, 0, 0, 255};
  Fog default_fog{};
  Camera camera{glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 1.0f)};
  bool swapchain_dirty{false};
  bool frame_acquired{false};

  std::vector<TaskGraph> rendergraphs;
  std::vector<UniformArena> uniform_arenas;

  vk::SurfaceFormatKHR swapchain_format;
  vk::UniqueSwapchainKHR swapchain;
  vk::Extent2D swapchain_extent;
  std::vector<vk::Image> swapchain_images;
  std::vector<vk::UniqueImageView> swapchain_imageviews;
  std::vector<vk::UniqueSemaphore> render_finished;
  std::vector<vk::UniqueSemaphore> image_available;
  std::vector<vk::UniqueFence> in_flight;
  std::vector<vk::UniqueCommandBuffer> presentbuffers;
  std::uint32_t flightframe{0};
  std::uint32_t image_index{0};

  struct {
    vk::Extent2D extent;
    vk::UniqueRenderPass renderpass;
    std::vector<Texture> color_attachments;
    std::vector<Texture> depth_attachments;
    std::vector<vk::UniqueFramebuffer> framebuffers;
  } mainpass;

  struct {
    vk::UniqueDescriptorPool pool;

    struct {
      vk::UniquePipelineLayout layout;
      vk::UniquePipeline pipeline;
      vk::UniqueDescriptorSetLayout modelinfo_layout;
      std::vector<vk::DescriptorSet> modelinfo_sets;
    } flatcolor;

    struct {
      vk::UniquePipelineLayout layout;
      vk::UniquePipeline pipeline;
      vk::UniquePipeline cutout_pipeline;
      vk::UniquePipeline blended_pipeline;
      vk::UniqueDescriptorSetLayout modelinfo_layout;
      vk::UniqueDescriptorSetLayout diffuse_layout;
      std::vector<vk::DescriptorSet> modelinfo_sets;
    } texture;

    struct {
      vk::UniquePipelineLayout layout;
      vk::UniquePipeline pipeline;
      vk::UniqueDescriptorSetLayout modelinfo_layout;
      vk::UniqueDescriptorSetLayout diffuse_layout;
      std::vector<vk::DescriptorSet> modelinfo_sets;
    } animation;

    struct {
      vk::UniqueDescriptorPool pool;
      float ui_scale{1.0f};
    } imgui;

  } pipe;

  struct Frame {
    FlatSortedSet<vk::DescriptorSet> texture_diffuse_sets;
    FlatSortedSet<vk::DescriptorSet> animation_diffuse_sets;
    vk::UniqueDescriptorPool diffuse_pool;
    std::vector<DrawFlatColor> drawflatcolor;
    std::vector<DrawTexture> drawtexture;
    std::vector<DrawAnimation> drawanimation;
    std::vector<HemisphereLight> hemisphere_lights;
    std::vector<DirectionalLight> directional_lights;
    std::vector<PointLight> point_lights;
    std::vector<SpotLight> spot_lights;
  };

  std::vector<Frame> frames;

private:
  RendererImpl() = default;
};

} // namespace bubble
