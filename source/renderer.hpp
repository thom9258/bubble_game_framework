#pragma once

#include <bubble/animation.hpp>
#include <bubble/internal/glm.hpp>
#include <bubble/internal/imgui.hpp>
#include <bubble/renderer.hpp>
#include <bubble/timer.hpp>

#include "uniform.hpp"
#include "flat_sorted_set.hpp"
#include "task_graph.hpp"
#include "texture.hpp"
#include "uniform_arena.hpp"

#include <cstddef>
#include <vulkan/vulkan_enums.hpp>

namespace bubble {

struct DrawFlatColor {
  glm::mat4 location;
  MeshRef mesh;
  Color color;
  DrawOptions options;
};

struct DrawTexture {
  glm::mat4 location;
  MeshRef mesh;
  TextureRef diffuse;
  DrawOptions options;
};

struct DrawAnimation {
  glm::mat4 location;
  AnimatedMeshRef mesh;
  TextureRef diffuse;
  std::vector<glm::mat4> bone_matrices;
  DrawOptions options;
};

class RendererImpl {
public:
  friend Renderer;
  static auto instance() -> RendererImpl &;

  [[nodiscard]]
  static auto initialize(const InitializeConfig &config) -> bool;

  static auto reinitialize() -> void;

  static auto destroy() -> void;

  static auto begin_frame() -> void;

  static auto end_frame() -> void;

  vk::PresentModeKHR present_mode{vk::PresentModeKHR::eFifo};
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
