#include "renderer.hpp"
#include <bubble/bubble.hpp>
#include <bubble/context.hpp>
#include <bubble/initialize_config.hpp>
#include <bubble/renderer.hpp>

#include "context.hpp"
#include "flat_sorted_set.hpp"
#include "assets.hpp"
#include "texture_pipeline.hpp"
#include "uniform_arena.hpp"

#include "embedded_shaders/animation_frag.hpp"
#include "embedded_shaders/animation_vert.hpp"
#include "embedded_shaders/flatcolor_frag.hpp"
#include "embedded_shaders/flatcolor_vert.hpp"
#include "embedded_shaders/texture_blended_frag.hpp"
#include "embedded_shaders/texture_cutout_frag.hpp"
#include "embedded_shaders/texture_frag.hpp"
#include "embedded_shaders/texture_vert.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <print>
#include <ranges>

#include <type_traits>
#include <vulkan/vulkan_core.h>
#include <vulkan/vulkan_enums.hpp>
#include <vulkan/vulkan_handles.hpp>
#include <vulkan/vulkan_structs.hpp>

namespace bubble {

namespace {

auto get_best_swapchain_surface_format(
    const std::span<vk::SurfaceFormatKHR> availables) -> vk::SurfaceFormatKHR {
  for (const auto &available : availables) {
    if (available.format == vk::Format::eB8G8R8A8Srgb &&
        available.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear) {
      return available;
    }
  }

  return availables.front();
}

auto initialize_fixed_update(const InitializeConfig &config) -> bool {
  RendererImpl::instance().fixed_update_deltatime =
      1.0 / static_cast<double>(config.options.fixed_update_rate);

  RendererImpl::instance().fixed_update_max_steps =
      config.options.fixed_update_max_steps;
  RendererImpl::instance().fixed_update_max_safe_deltatime =
      config.options.fixed_update_max_safe_deltatime;
  return true;
}

auto initialize_rendergraphs() -> bool {
  for (std::size_t i = 0; i < frames_in_flight; i++) {
    RendererImpl::instance().rendergraphs.push_back(TaskGraph{});
  }

  return true;
}

auto initialize_uniform_arenas() -> bool {
  static constexpr const auto uniform_arena_size = 1024 * 1024; // 1 mb
  for (std::size_t i = 0; i < frames_in_flight; i++) {
    RendererImpl::instance().uniform_arenas.emplace_back(uniform_arena_size);
  }

  return true;
}

[[nodiscard]]
auto choose_present_mode(PresentationMode wanted) -> vk::PresentModeKHR {
  const auto available =
      ContextImpl::physical_device().getSurfacePresentModesKHR(
          ContextImpl::instance().surface.get());
  const auto supports = [&](vk::PresentModeKHR mode) {
    return std::ranges::find(available, mode) != available.end();
  };

  const auto preference = std::invoke([&]() -> std::vector<vk::PresentModeKHR> {
    switch (wanted) {
    case PresentationMode::VSync:
      return {vk::PresentModeKHR::eFifo};
    case PresentationMode::Uncapped:
      return {vk::PresentModeKHR::eImmediate, vk::PresentModeKHR::eMailbox,
              vk::PresentModeKHR::eFifo};
    case PresentationMode::LowLatency:
      return {vk::PresentModeKHR::eMailbox, vk::PresentModeKHR::eFifo};
    }
    return {vk::PresentModeKHR::eFifo};
  });

  for (const auto mode : preference) {
    if (supports(mode)) {
      if (mode != preference.front()) {
        LOG_WARN("Present mode {} not available, using {}",
                 vk::to_string(preference.front()), vk::to_string(mode));
      }
      return mode;
    }
  }
  return vk::PresentModeKHR::eFifo; // the spec guarantees FIFO
}

auto initialize_swapchain(const InitializeConfig &config) -> bool {
  vk::SurfaceCapabilitiesKHR window_capabilities =
      ContextImpl::physical_device().getSurfaceCapabilitiesKHR(
          ContextImpl::instance().surface.get());

  if (window_capabilities.currentExtent.width ==
      std::numeric_limits<uint32_t>::max()) {
    LOG_ERROR("Provided window surface has a undefined size!");
    return false;
  }

  auto extent = window_capabilities.currentExtent;
  if (extent.width == std::numeric_limits<std::uint32_t>::max()) {
    extent.width = std::clamp(ContextImpl::instance().window_extent.width,
                              window_capabilities.minImageExtent.width,
                              window_capabilities.maxImageExtent.width);
    extent.height = std::clamp(ContextImpl::instance().window_extent.height,
                               window_capabilities.minImageExtent.height,
                               window_capabilities.maxImageExtent.height);
  }
  RendererImpl::instance().swapchain_extent = extent;

  std::uint32_t surface_format_count{0};
  vk::Result result = ContextImpl::physical_device().getSurfaceFormatsKHR(
      ContextImpl::instance().surface.get(), &surface_format_count, nullptr);
  if (result != vk::Result::eSuccess) {
    LOG_ERROR("could not get surface format count!");
    return false;
  }

  std::vector<vk::SurfaceFormatKHR> available_surface_formats(
      surface_format_count);

  result = ContextImpl::physical_device().getSurfaceFormatsKHR(
      ContextImpl::instance().surface.get(), &surface_format_count,
      available_surface_formats.data());
  if (result != vk::Result::eSuccess) {
    LOG_ERROR("could not get surface format count!");
    return false;
  }

  RendererImpl::instance().swapchain_format =
      get_best_swapchain_surface_format(available_surface_formats);

  RendererImpl::instance().present_mode =
      choose_present_mode(config.options.presentation_mode);

  const auto supports_identity =
      static_cast<bool>(window_capabilities.supportedTransforms &
                        vk::SurfaceTransformFlagBitsKHR::eIdentity);

  const vk::SurfaceTransformFlagBitsKHR preTransform =
      (supports_identity) ? vk::SurfaceTransformFlagBitsKHR::eIdentity
                          : window_capabilities.currentTransform;

  // this spaghetti determines the best compositealpha flags....
  vk::CompositeAlphaFlagBitsKHR compositeAlpha =
      (window_capabilities.supportedCompositeAlpha &
       vk::CompositeAlphaFlagBitsKHR::ePreMultiplied)
          ? vk::CompositeAlphaFlagBitsKHR::ePreMultiplied
      : (window_capabilities.supportedCompositeAlpha &
         vk::CompositeAlphaFlagBitsKHR::ePostMultiplied)
          ? vk::CompositeAlphaFlagBitsKHR::ePostMultiplied
      : (window_capabilities.supportedCompositeAlpha &
         vk::CompositeAlphaFlagBitsKHR::eInherit)
          ? vk::CompositeAlphaFlagBitsKHR::eInherit
          : vk::CompositeAlphaFlagBitsKHR::eOpaque;

  std::uint32_t image_count{0};
  if (window_capabilities.maxImageCount > 0) {
    image_count =
        std::clamp(frames_in_flight, window_capabilities.minImageCount,
                   window_capabilities.maxImageCount);
  } else {
    image_count = window_capabilities.minImageCount;
  }

  auto swapChainCreateInfo =
      vk::SwapchainCreateInfoKHR{}
          .setFlags(vk::SwapchainCreateFlagsKHR())
          .setSurface(ContextImpl::instance().surface.get())
          .setMinImageCount(image_count)
          .setImageFormat(RendererImpl::instance().swapchain_format.format)
          .setImageColorSpace(
              RendererImpl::instance().swapchain_format.colorSpace)
          .setImageExtent(RendererImpl::instance().swapchain_extent)
          .setImageArrayLayers(1)
          .setImageUsage(vk::ImageUsageFlagBits::eColorAttachment |
                         vk::ImageUsageFlagBits::eTransferSrc |
                         vk::ImageUsageFlagBits::eTransferDst |
                         vk::ImageUsageFlagBits::eSampled)
          .setClipped(true)
          .setPreTransform(preTransform)
          .setCompositeAlpha(compositeAlpha)
          .setPresentMode(RendererImpl::instance().present_mode)
          .setImageSharingMode(vk::SharingMode::eExclusive);

  RendererImpl::instance().swapchain =
      ContextImpl::device().createSwapchainKHRUnique(swapChainCreateInfo,
                                                     nullptr);
  return true;
}

auto initialize_swapchain_images() -> bool {
  std::uint32_t image_count{0};
  vk::Result result = ContextImpl::device().getSwapchainImagesKHR(
      RendererImpl::instance().swapchain.get(), &image_count, nullptr);

  if (result != vk::Result::eSuccess) {
    LOG_ERROR("could not get swapchain image count!");
  }

  RendererImpl::instance().swapchain_images.resize(image_count);
  result = ContextImpl::device().getSwapchainImagesKHR(
      RendererImpl::instance().swapchain.get(), &image_count,
      RendererImpl::instance().swapchain_images.data());

  if (result != vk::Result::eSuccess) {
    LOG_ERROR("could not get surface formats!");
  }

  return true;
}

auto initialize_swapchain_imageviews() -> bool {
  RendererImpl::instance().swapchain_imageviews.resize(
      RendererImpl::instance().swapchain_images.size());
  auto subresourceRange = vk::ImageSubresourceRange{}
                              .setAspectMask(vk::ImageAspectFlagBits::eColor)
                              .setBaseMipLevel(0)
                              .setLevelCount(1)
                              .setBaseArrayLayer(0)
                              .setLayerCount(1);

  auto componentMapping = vk::ComponentMapping{}
                              .setR(vk::ComponentSwizzle::eIdentity)
                              .setG(vk::ComponentSwizzle::eIdentity)
                              .setB(vk::ComponentSwizzle::eIdentity)
                              .setA(vk::ComponentSwizzle::eIdentity);

  auto imageViewCreateInfo =
      vk::ImageViewCreateInfo{}
          .setSubresourceRange(subresourceRange)
          .setViewType(vk::ImageViewType::e2D)
          .setFormat(RendererImpl::instance().swapchain_format.format)
          .setComponents(componentMapping);

  for (auto [i, view] :
       RendererImpl::instance().swapchain_imageviews | std::views::enumerate) {
    imageViewCreateInfo.setImage(
        RendererImpl::instance().swapchain_images[static_cast<std::size_t>(i)]);
    view = ContextImpl::device().createImageViewUnique(imageViewCreateInfo);
  }

  return true;
}

auto initialize_synchronization() -> bool {
  RendererImpl::instance().render_finished.resize(
      RendererImpl::instance().swapchain_images.size());
  for (vk::UniqueSemaphore &semaphore :
       RendererImpl::instance().render_finished) {
    semaphore = ContextImpl::device().createSemaphoreUnique(
        vk::SemaphoreCreateInfo{}, nullptr);
  }

  RendererImpl::instance().image_available.resize(frames_in_flight);
  for (vk::UniqueSemaphore &semaphore :
       RendererImpl::instance().image_available) {
    semaphore = ContextImpl::device().createSemaphoreUnique(
        vk::SemaphoreCreateInfo{}, nullptr);
  }

  // Note: fences starts off as signaled because we preemptively need to wait
  // for the first frame fence
  const auto fence_create_info =
      vk::FenceCreateInfo{}.setFlags(vk::FenceCreateFlagBits::eSignaled);
  RendererImpl::instance().in_flight.resize(frames_in_flight);
  for (vk::UniqueFence &fence : RendererImpl::instance().in_flight) {
    fence = ContextImpl::device().createFenceUnique(fence_create_info, nullptr);
  }

  RendererImpl::instance().presentbuffers.resize(
      RendererImpl::instance().swapchain_images.size());

  auto init_commandbuffer_alloc_info =
      vk::CommandBufferAllocateInfo{}
          .setCommandPool(ContextImpl::instance().commandpool.get())
          .setLevel(vk::CommandBufferLevel::ePrimary)
          .setCommandBufferCount(1);

  for (auto &commandbuffer : RendererImpl::instance().presentbuffers) {
    commandbuffer = std::move(
        ContextImpl::device()
            .allocateCommandBuffersUnique(init_commandbuffer_alloc_info)
            .front());
  }

  return true;
}

auto initialize_descriptorpool() -> bool {
  const auto uniform_buffer_count = 32 * frames_in_flight;
  const auto total_count = uniform_buffer_count;
  const auto sizes =
      std::array{vk::DescriptorPoolSize{}
                     .setDescriptorCount(uniform_buffer_count)
                     .setType(vk::DescriptorType::eUniformBufferDynamic)};

  const auto pool_info =
      vk::DescriptorPoolCreateInfo{}.setPoolSizes(sizes).setMaxSets(
          total_count);

  RendererImpl::instance().pipe.pool =
      ContextImpl::device().createDescriptorPoolUnique(pool_info);

  return true;
}

auto initialize_mainpass_attachments() -> bool {
  RendererImpl::instance().mainpass.extent =
      ContextImpl::instance().window_extent;

  for (std::size_t i = 0; i < frames_in_flight; i++) {
    const auto color_usage = vk::ImageUsageFlagBits::eTransferDst |
                             vk::ImageUsageFlagBits::eTransferSrc |
                             vk::ImageUsageFlagBits::eSampled |
                             vk::ImageUsageFlagBits::eColorAttachment;

    RendererImpl::instance().mainpass.color_attachments.emplace_back(
        RendererImpl::instance().mainpass.extent, color_usage,
        vk::Format::eR8G8B8A8Srgb, vk::ImageAspectFlagBits::eColor);

    const auto depth_usage = vk::ImageUsageFlagBits::eTransferDst |
                             vk::ImageUsageFlagBits::eTransferSrc |
                             vk::ImageUsageFlagBits::eSampled |
                             vk::ImageUsageFlagBits::eDepthStencilAttachment;

    RendererImpl::instance().mainpass.depth_attachments.emplace_back(
        RendererImpl::instance().mainpass.extent, depth_usage,
        vk::Format::eD32Sfloat, vk::ImageAspectFlagBits::eDepth);
  }

  return true;
}

auto initialize_mainpass() -> bool {
  const auto color_attachment =
      vk::AttachmentDescription{}
          .setFlags(vk::AttachmentDescriptionFlags())
          .setFormat(vk::Format::eR8G8B8A8Srgb)
          .setSamples(vk::SampleCountFlagBits::e1)
          .setLoadOp(vk::AttachmentLoadOp::eClear)
          .setStoreOp(vk::AttachmentStoreOp::eStore)
          .setStencilLoadOp(vk::AttachmentLoadOp::eDontCare)
          .setStencilStoreOp(vk::AttachmentStoreOp::eDontCare)
          .setInitialLayout(vk::ImageLayout::eUndefined)
          .setFinalLayout(vk::ImageLayout::eColorAttachmentOptimal);

  const auto depth_attachment =
      vk::AttachmentDescription{}
          .setFlags(vk::AttachmentDescriptionFlags())
          .setFormat(vk::Format::eD32Sfloat)
          .setSamples(vk::SampleCountFlagBits::e1)
          .setLoadOp(vk::AttachmentLoadOp::eClear)
          .setStoreOp(vk::AttachmentStoreOp::eDontCare)
          .setStencilLoadOp(vk::AttachmentLoadOp::eDontCare)
          .setStencilStoreOp(vk::AttachmentStoreOp::eDontCare)
          .setInitialLayout(vk::ImageLayout::eUndefined)
          .setFinalLayout(vk::ImageLayout::eDepthStencilAttachmentOptimal);

  const auto color_reference =
      vk::AttachmentReference{}.setAttachment(0).setLayout(
          vk::ImageLayout::eColorAttachmentOptimal);

  const auto depth_reference =
      vk::AttachmentReference{}.setAttachment(1).setLayout(
          vk::ImageLayout::eDepthStencilAttachmentOptimal);

  const auto subpass =
      vk::SubpassDescription{}
          .setFlags(vk::SubpassDescriptionFlags())
          .setPipelineBindPoint(vk::PipelineBindPoint::eGraphics)
          .setInputAttachments({})
          .setResolveAttachments({})
          .setColorAttachments(color_reference)
          .setPDepthStencilAttachment(&depth_reference);

  const auto color_depth_dependency =
      vk::SubpassDependency{}
          .setSrcSubpass(vk::SubpassExternal)
          .setDstSubpass(0)
          .setSrcStageMask(vk::PipelineStageFlagBits::eColorAttachmentOutput |
                           vk::PipelineStageFlagBits::eEarlyFragmentTests)
          .setSrcAccessMask(vk::AccessFlags())
          .setDstStageMask(vk::PipelineStageFlagBits::eColorAttachmentOutput |
                           vk::PipelineStageFlagBits::eEarlyFragmentTests)
          .setDstAccessMask(vk::AccessFlagBits::eColorAttachmentWrite |
                            vk::AccessFlagBits::eDepthStencilAttachmentWrite);

  std::array<vk::AttachmentDescription, 2> attachments{color_attachment,
                                                       depth_attachment};

  const auto dependencies = std::array{color_depth_dependency};
  const auto renderPassCreateInfo = vk::RenderPassCreateInfo{}
                                        .setFlags(vk::RenderPassCreateFlags())
                                        .setAttachments(attachments)
                                        .setDependencies(dependencies)
                                        .setSubpasses(subpass);

  RendererImpl::instance().mainpass.renderpass =
      ContextImpl::device().createRenderPassUnique(renderPassCreateInfo);

  for (std::size_t i = 0; i < frames_in_flight; i++) {
    const auto mainpass_attachments = std::array{
        RendererImpl::instance().mainpass.color_attachments[i].view(),
        RendererImpl::instance().mainpass.depth_attachments[i].view()};

    auto framebuffer_info =
        vk::FramebufferCreateInfo{}
            .setAttachments(mainpass_attachments)
            .setWidth(RendererImpl::instance().mainpass.extent.width)
            .setHeight(RendererImpl::instance().mainpass.extent.height)
            .setLayers(1)
            .setRenderPass(RendererImpl::instance().mainpass.renderpass.get());

    RendererImpl::instance().mainpass.framebuffers.push_back(
        ContextImpl::device().createFramebufferUnique(framebuffer_info));
  }

  return true;
}

auto initialize_flatcolor_pipe() -> bool {
  const auto vertex_module_info =
      vk::ShaderModuleCreateInfo{}
          .setFlags(vk::ShaderModuleCreateFlags())
          .setCode(embedded_shaders::flatcolor_vert::spirv);

  const auto fragment_module_info =
      vk::ShaderModuleCreateInfo{}
          .setFlags(vk::ShaderModuleCreateFlags())
          .setCode(embedded_shaders::flatcolor_frag::spirv);

  auto vertex_module =
      ContextImpl::device().createShaderModuleUnique(vertex_module_info);
  auto fragment_module =
      ContextImpl::device().createShaderModuleUnique(fragment_module_info);

  const auto shaderstage_infos =
      std::array{vk::PipelineShaderStageCreateInfo{}
                     .setStage(vk::ShaderStageFlagBits::eVertex)
                     .setFlags(vk::PipelineShaderStageCreateFlags())
                     .setModule(vertex_module.get())
                     .setPName("main"),
                 vk::PipelineShaderStageCreateInfo{}
                     .setStage(vk::ShaderStageFlagBits::eFragment)
                     .setFlags(vk::PipelineShaderStageCreateFlags())
                     .setModule(fragment_module.get())
                     .setPName("main")};

  const auto dynamic_states =
      std::array{vk::DynamicState::eViewport, vk::DynamicState::eScissor};

  const auto dynamic_state_info =
      vk::PipelineDynamicStateCreateInfo{}.setDynamicStates(dynamic_states);

  const auto vertex_bindings =
      std::array{vk::VertexInputBindingDescription{}
                     .setBinding(0)
                     .setStride(sizeof(Vertex))
                     .setInputRate(vk::VertexInputRate::eVertex)};

  const auto vertex_attributes =
      std::array{vk::VertexInputAttributeDescription{}
                     .setBinding(0)
                     .setLocation(0)
                     .setFormat(vk::Format::eR32G32B32Sfloat)
                     .setOffset(offsetof(Vertex, position)),
                 vk::VertexInputAttributeDescription{}
                     .setBinding(0)
                     .setLocation(1)
                     .setFormat(vk::Format::eR32G32B32Sfloat)
                     .setOffset(offsetof(Vertex, normal)),
                 vk::VertexInputAttributeDescription{}
                     .setBinding(0)
                     .setLocation(2)
                     .setFormat(vk::Format::eR32G32Sfloat)
                     .setOffset(offsetof(Vertex, texture_coordinate))};

  const auto vertex_input_state_info =
      vk::PipelineVertexInputStateCreateInfo{}
          .setFlags(vk::PipelineVertexInputStateCreateFlags())
          .setVertexBindingDescriptions(vertex_bindings)
          .setVertexAttributeDescriptions(vertex_attributes);

  const auto input_assembly_state_info =
      vk::PipelineInputAssemblyStateCreateInfo{}
          .setFlags(vk::PipelineInputAssemblyStateCreateFlags())
          .setPrimitiveRestartEnable(vk::False)
          .setTopology(vk::PrimitiveTopology::eTriangleList);

  const auto initial_viewport =
      vk::Viewport{}
          .setX(0.0f)
          .setY(0.0f)
          .setWidth(static_cast<float>(
              RendererImpl::instance().mainpass.extent.width))
          .setHeight(static_cast<float>(
              RendererImpl::instance().mainpass.extent.height))
          .setMinDepth(0.0f)
          .setMaxDepth(1.0f);

  const auto initial_scissor =
      vk::Rect2D{}.setOffset(vk::Offset2D{}.setX(0.0f).setY(0.0f));

  const auto viewport_state_info =
      vk::PipelineViewportStateCreateInfo{}
          .setFlags(vk::PipelineViewportStateCreateFlags())
          .setViewports(initial_viewport)
          .setScissors(initial_scissor);

  const auto rasterization_state_info =
      vk::PipelineRasterizationStateCreateInfo{}
          .setFlags(vk::PipelineRasterizationStateCreateFlags())
          .setDepthClampEnable(false)
          .setRasterizerDiscardEnable(false)
          .setPolygonMode(vk::PolygonMode::eFill)
          .setCullMode(vk::CullModeFlagBits::eBack)
          .setFrontFace(vk::FrontFace::eCounterClockwise)
          .setDepthBiasEnable(false)
          .setDepthBiasConstantFactor(0.0f)
          .setDepthBiasClamp(0.0f)
          .setDepthBiasSlopeFactor(0.0f)
          .setLineWidth(1.0f);

  auto multisample_state_info =
      vk::PipelineMultisampleStateCreateInfo{}
          .setFlags(vk::PipelineMultisampleStateCreateFlags())
          .setSampleShadingEnable(false)
          .setRasterizationSamples(vk::SampleCountFlagBits::e1);

  const auto color_component_flags =
      vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
      vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA;

  auto color_blend_attachment_state =
      vk::PipelineColorBlendAttachmentState{}
          .setBlendEnable(false)
          .setSrcColorBlendFactor(vk::BlendFactor::eOne)
          .setDstColorBlendFactor(vk::BlendFactor::eZero)
          .setColorBlendOp(vk::BlendOp::eAdd)
          .setSrcAlphaBlendFactor(vk::BlendFactor::eOne)
          .setDstAlphaBlendFactor(vk::BlendFactor::eZero)
          .setAlphaBlendOp(vk::BlendOp::eAdd)
          .setColorWriteMask(color_component_flags);

  auto color_blend_state_info =
      vk::PipelineColorBlendStateCreateInfo{}
          .setFlags(vk::PipelineColorBlendStateCreateFlags())
          .setLogicOpEnable(false)
          .setLogicOp(vk::LogicOp::eNoOp)
          .setAttachments(color_blend_attachment_state)
          .setBlendConstants({1.0f, 1.0f, 1.0f, 1.0f});

  const auto modelinfo_bindings = std::array{
      vk::DescriptorSetLayoutBinding{}
          .setStageFlags(vk::ShaderStageFlagBits::eVertex)
          .setDescriptorType(vk::DescriptorType::eUniformBufferDynamic)
          .setBinding(0)
          .setDescriptorCount(1),
  };

  const auto modelinfo_layout_info =
      vk::DescriptorSetLayoutCreateInfo{}
          .setFlags(vk::DescriptorSetLayoutCreateFlags())
          .setBindings(modelinfo_bindings);

  RendererImpl::instance().pipe.flatcolor.modelinfo_layout =
      ContextImpl::device().createDescriptorSetLayoutUnique(
          modelinfo_layout_info, nullptr);

  auto layout_info =
      vk::PipelineLayoutCreateInfo{}
          .setFlags(vk::PipelineLayoutCreateFlags())
          .setSetLayouts(
              RendererImpl::instance().pipe.flatcolor.modelinfo_layout.get());

  RendererImpl::instance().pipe.flatcolor.layout =
      ContextImpl::device().createPipelineLayoutUnique(layout_info, nullptr);

  auto depth_stencil_state_info = vk::PipelineDepthStencilStateCreateInfo{}
                                      .setDepthTestEnable(true)
                                      .setDepthWriteEnable(true)
                                      .setDepthCompareOp(vk::CompareOp::eLess)
                                      .setDepthBoundsTestEnable(false)
                                      .setMinDepthBounds(0.0f)
                                      .setMaxDepthBounds(1.0f)
                                      .setStencilTestEnable(false);

  auto pipeline_info =
      vk::GraphicsPipelineCreateInfo{}
          .setFlags(vk::PipelineCreateFlags())
          .setStages(shaderstage_infos)
          .setPVertexInputState(&vertex_input_state_info)
          .setPInputAssemblyState(&input_assembly_state_info)
          .setPTessellationState(nullptr)
          .setPViewportState(&viewport_state_info)
          .setPRasterizationState(&rasterization_state_info)
          .setPMultisampleState(&multisample_state_info)
          .setPDepthStencilState(&depth_stencil_state_info)
          .setPColorBlendState(&color_blend_state_info)
          .setPDynamicState(&dynamic_state_info)
          .setLayout(RendererImpl::instance().pipe.flatcolor.layout.get())
          .setRenderPass(RendererImpl::instance().mainpass.renderpass.get());

  auto result = ContextImpl::device().createGraphicsPipelineUnique(
      nullptr, pipeline_info);

  if (result.result != vk::Result::eSuccess) {
    LOG_ERROR("Could not create graphics pipeline");
    return false;
  }

  RendererImpl::instance().pipe.flatcolor.pipeline = std::move(result.value);
  return true;
}

auto initialize_flatcolor_sets() -> bool {
  RendererImpl::instance().pipe.flatcolor.modelinfo_sets.resize(2);
  std::vector<vk::DescriptorBufferInfo> buffer_infos;
  buffer_infos.reserve(frames_in_flight);
  std::vector<vk::WriteDescriptorSet> writes;
  for (std::size_t i = 0; i < frames_in_flight; i++) {
    const auto alloc_info =
        vk::DescriptorSetAllocateInfo{}
            .setDescriptorSetCount(1)
            .setDescriptorPool(RendererImpl::instance().pipe.pool.get())
            .setSetLayouts(
                RendererImpl::instance().pipe.flatcolor.modelinfo_layout.get())
            .setDescriptorPool(RendererImpl::instance().pipe.pool.get());

    RendererImpl::instance().pipe.flatcolor.modelinfo_sets[i] =
        ContextImpl::device().allocateDescriptorSets(alloc_info).front();

    buffer_infos.push_back(
        vk::DescriptorBufferInfo{}
            .setBuffer(RendererImpl::instance().uniform_arenas[i].buffer())
            .setRange(sizeof(FlatColorUniform))
            .setOffset(0));

    const auto write =
        vk::WriteDescriptorSet{}
            .setDescriptorType(vk::DescriptorType::eUniformBufferDynamic)
            .setDstSet(
                RendererImpl::instance().pipe.flatcolor.modelinfo_sets[i])
            .setDstBinding(0)
            .setDescriptorCount(1)
            .setBufferInfo(buffer_infos.back());

    writes.push_back(write);
  }

  ContextImpl::device().updateDescriptorSets(
      static_cast<std::uint32_t>(writes.size()), writes.data(), 0, nullptr);
  return true;
}

auto initialize_texture_pipe() -> bool {
  const auto modelinfo_bindings = std::array{
      vk::DescriptorSetLayoutBinding{}
          .setStageFlags(vk::ShaderStageFlagBits::eVertex |
                         vk::ShaderStageFlagBits::eFragment)
          .setDescriptorType(vk::DescriptorType::eUniformBufferDynamic)
          .setBinding(0)
          .setDescriptorCount(1),
  };

  const auto modelinfo_layout_info =
      vk::DescriptorSetLayoutCreateInfo{}
          .setFlags(vk::DescriptorSetLayoutCreateFlags())
          .setBindings(modelinfo_bindings);

  RendererImpl::instance().pipe.texture.modelinfo_layout =
      ContextImpl::device().createDescriptorSetLayoutUnique(
          modelinfo_layout_info, nullptr);

  const auto diffuse_bindings = std::array{
      vk::DescriptorSetLayoutBinding{}
          .setStageFlags(vk::ShaderStageFlagBits::eFragment)
          .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
          .setBinding(0)
          .setDescriptorCount(1),
  };

  const auto diffuse_layout_info =
      vk::DescriptorSetLayoutCreateInfo{}
          .setFlags(vk::DescriptorSetLayoutCreateFlags())
          .setBindings(diffuse_bindings);

  RendererImpl::instance().pipe.texture.diffuse_layout =
      ContextImpl::device().createDescriptorSetLayoutUnique(diffuse_layout_info,
                                                            nullptr);

  const auto set_layouts =
      std::array{RendererImpl::instance().pipe.texture.modelinfo_layout.get(),
                 RendererImpl::instance().pipe.texture.diffuse_layout.get()};

  const auto layout_info = vk::PipelineLayoutCreateInfo{}
                               .setFlags(vk::PipelineLayoutCreateFlags())
                               .setSetLayouts(set_layouts);

  RendererImpl::instance().pipe.texture.layout =
      ContextImpl::device().createPipelineLayoutUnique(layout_info, nullptr);

  {
    auto create_info = TexturePipelineCreateInfo{};
    create_info.vertex_spirv = embedded_shaders::texture_vert::spirv;
    create_info.fragment_spirv = embedded_shaders::texture_frag::spirv;
    create_info.pipeline_layout =
        RendererImpl::instance().pipe.texture.layout.get();
    create_info.renderpass = RendererImpl::instance().mainpass.renderpass.get();
    create_info.cull_mode_flags = vk::CullModeFlagBits::eBack;
    create_info.depth_write = true;
    create_info.blend = vk::PipelineColorBlendAttachmentState{}
                            .setBlendEnable(false)
                            .setSrcColorBlendFactor(vk::BlendFactor::eOne)
                            .setDstColorBlendFactor(vk::BlendFactor::eZero)
                            .setColorBlendOp(vk::BlendOp::eAdd)
                            .setSrcAlphaBlendFactor(vk::BlendFactor::eOne)
                            .setDstAlphaBlendFactor(vk::BlendFactor::eZero)
                            .setAlphaBlendOp(vk::BlendOp::eAdd)
                            .setColorWriteMask(vk::ColorComponentFlagBits::eR |
                                               vk::ColorComponentFlagBits::eG |
                                               vk::ColorComponentFlagBits::eB |
                                               vk::ColorComponentFlagBits::eA);

    auto pipeline = create_texture_pipeline(create_info);
    if (!pipeline.has_value()) {
      LOG_ERROR("Could not create opaque pipeline");
      return false;
    }

    RendererImpl::instance().pipe.texture.pipeline =
        std::move(pipeline.value());
  }

  {
    auto create_info = TexturePipelineCreateInfo{};
    create_info.vertex_spirv = embedded_shaders::texture_vert::spirv;
    create_info.fragment_spirv = embedded_shaders::texture_cutout_frag::spirv;
    create_info.pipeline_layout =
        RendererImpl::instance().pipe.texture.layout.get();
    create_info.renderpass = RendererImpl::instance().mainpass.renderpass.get();
    create_info.cull_mode_flags = vk::CullModeFlagBits::eNone;
    create_info.depth_write = true;
    create_info.blend = vk::PipelineColorBlendAttachmentState{}
                            .setBlendEnable(false)
                            .setSrcColorBlendFactor(vk::BlendFactor::eOne)
                            .setDstColorBlendFactor(vk::BlendFactor::eZero)
                            .setColorBlendOp(vk::BlendOp::eAdd)
                            .setSrcAlphaBlendFactor(vk::BlendFactor::eOne)
                            .setDstAlphaBlendFactor(vk::BlendFactor::eZero)
                            .setAlphaBlendOp(vk::BlendOp::eAdd)
                            .setColorWriteMask(vk::ColorComponentFlagBits::eR |
                                               vk::ColorComponentFlagBits::eG |
                                               vk::ColorComponentFlagBits::eB |
                                               vk::ColorComponentFlagBits::eA);

    auto pipeline = create_texture_pipeline(create_info);
    if (!pipeline.has_value()) {
      LOG_ERROR("Could not create cutout pipeline");
      return false;
    }

    RendererImpl::instance().pipe.texture.cutout_pipeline =
        std::move(pipeline.value());
  }

  {
    auto create_info = TexturePipelineCreateInfo{};
    create_info.vertex_spirv = embedded_shaders::texture_vert::spirv;
    create_info.fragment_spirv = embedded_shaders::texture_blended_frag::spirv;
    create_info.pipeline_layout =
        RendererImpl::instance().pipe.texture.layout.get();
    create_info.renderpass = RendererImpl::instance().mainpass.renderpass.get();
    create_info.cull_mode_flags = vk::CullModeFlagBits::eNone;
    create_info.depth_write = false;
    create_info.blend =
        vk::PipelineColorBlendAttachmentState{}
            .setBlendEnable(true)
            .setSrcColorBlendFactor(vk::BlendFactor::eSrcAlpha)
            .setDstColorBlendFactor(vk::BlendFactor::eOneMinusSrcAlpha)
            .setColorBlendOp(vk::BlendOp::eAdd)
            .setSrcAlphaBlendFactor(vk::BlendFactor::eOne)
            .setDstAlphaBlendFactor(vk::BlendFactor::eOneMinusSrcAlpha)
            .setAlphaBlendOp(vk::BlendOp::eAdd)
            .setColorWriteMask(vk::ColorComponentFlagBits::eR |
                               vk::ColorComponentFlagBits::eG |
                               vk::ColorComponentFlagBits::eB);

    auto pipeline = create_texture_pipeline(create_info);
    if (!pipeline.has_value()) {
      LOG_ERROR("Could not create blended pipeline");
      return false;
    }

    RendererImpl::instance().pipe.texture.blended_pipeline =
        std::move(pipeline.value());
  }

  return true;
}

auto initialize_texture_sets() -> bool {
  RendererImpl::instance().pipe.texture.modelinfo_sets.resize(2);

  std::vector<vk::DescriptorBufferInfo> buffer_infos;
  buffer_infos.reserve(frames_in_flight);
  std::vector<vk::WriteDescriptorSet> writes;
  for (std::size_t i = 0; i < frames_in_flight; i++) {
    const auto alloc_info =
        vk::DescriptorSetAllocateInfo{}
            .setDescriptorSetCount(1)
            .setSetLayouts(
                RendererImpl::instance().pipe.texture.modelinfo_layout.get())
            .setDescriptorPool(RendererImpl::instance().pipe.pool.get());

    RendererImpl::instance().pipe.texture.modelinfo_sets[i] =
        ContextImpl::device().allocateDescriptorSets(alloc_info).front();

    buffer_infos.push_back(
        vk::DescriptorBufferInfo{}
            .setBuffer(RendererImpl::instance().uniform_arenas[i].buffer())
            .setRange(sizeof(TextureUniform))
            .setOffset(0));

    const auto write =
        vk::WriteDescriptorSet{}
            .setDescriptorType(vk::DescriptorType::eUniformBufferDynamic)
            .setDstSet(RendererImpl::instance().pipe.texture.modelinfo_sets[i])
            .setDstBinding(0)
            .setDescriptorCount(1)
            .setBufferInfo(buffer_infos.back());

    writes.push_back(write);
  }

  ContextImpl::device().updateDescriptorSets(
      static_cast<std::uint32_t>(writes.size()), writes.data(), 0, nullptr);
  return true;
}

auto initialize_animation_pipe() -> bool {
  const auto vertex_module_info =
      vk::ShaderModuleCreateInfo{}
          .setFlags(vk::ShaderModuleCreateFlags())
          .setCode(embedded_shaders::animation_vert::spirv);

  const auto fragment_module_info =
      vk::ShaderModuleCreateInfo{}
          .setFlags(vk::ShaderModuleCreateFlags())
          .setCode(embedded_shaders::animation_frag::spirv);

  auto vertex_module =
      ContextImpl::device().createShaderModuleUnique(vertex_module_info);
  auto fragment_module =
      ContextImpl::device().createShaderModuleUnique(fragment_module_info);

  const auto shaderstage_infos =
      std::array{vk::PipelineShaderStageCreateInfo{}
                     .setStage(vk::ShaderStageFlagBits::eVertex)
                     .setFlags(vk::PipelineShaderStageCreateFlags())
                     .setModule(vertex_module.get())
                     .setPName("main"),
                 vk::PipelineShaderStageCreateInfo{}
                     .setStage(vk::ShaderStageFlagBits::eFragment)
                     .setFlags(vk::PipelineShaderStageCreateFlags())
                     .setModule(fragment_module.get())
                     .setPName("main")};

  const auto dynamic_states =
      std::array{vk::DynamicState::eViewport, vk::DynamicState::eScissor};

  const auto dynamic_state_info =
      vk::PipelineDynamicStateCreateInfo{}.setDynamicStates(dynamic_states);

  const auto vertex_bindings =
      std::array{vk::VertexInputBindingDescription{}
                     .setBinding(0)
                     .setStride(sizeof(AnimatedVertex))
                     .setInputRate(vk::VertexInputRate::eVertex)};

  const auto vertex_attributes =
      std::array{vk::VertexInputAttributeDescription{}
                     .setBinding(0)
                     .setLocation(0)
                     .setFormat(vk::Format::eR32G32B32Sfloat)
                     .setOffset(offsetof(AnimatedVertex, position)),
                 vk::VertexInputAttributeDescription{}
                     .setBinding(0)
                     .setLocation(1)
                     .setFormat(vk::Format::eR32G32B32Sfloat)
                     .setOffset(offsetof(AnimatedVertex, normal)),
                 vk::VertexInputAttributeDescription{}
                     .setBinding(0)
                     .setLocation(2)
                     .setFormat(vk::Format::eR32G32Sfloat)
                     .setOffset(offsetof(AnimatedVertex, texture_coordinate)),
                 vk::VertexInputAttributeDescription{}
                     .setBinding(0)
                     .setLocation(3)
                     .setFormat(vk::Format::eR32G32B32A32Sint)
                     .setOffset(offsetof(AnimatedVertex, bone_ids)),
                 vk::VertexInputAttributeDescription{}
                     .setBinding(0)
                     .setLocation(4)
                     .setFormat(vk::Format::eR32G32B32A32Sfloat)
                     .setOffset(offsetof(AnimatedVertex, bone_weights))};

  const auto vertex_input_state_info =
      vk::PipelineVertexInputStateCreateInfo{}
          .setFlags(vk::PipelineVertexInputStateCreateFlags())
          .setVertexBindingDescriptions(vertex_bindings)
          .setVertexAttributeDescriptions(vertex_attributes);

  const auto input_assembly_state_info =
      vk::PipelineInputAssemblyStateCreateInfo{}
          .setFlags(vk::PipelineInputAssemblyStateCreateFlags())
          .setPrimitiveRestartEnable(vk::False)
          .setTopology(vk::PrimitiveTopology::eTriangleList);

  const auto initial_viewport =
      vk::Viewport{}
          .setX(0.0f)
          .setY(0.0f)
          .setWidth(static_cast<float>(
              RendererImpl::instance().mainpass.extent.width))
          .setHeight(static_cast<float>(
              RendererImpl::instance().mainpass.extent.height))
          .setMinDepth(0.0f)
          .setMaxDepth(1.0f);

  const auto initial_scissor =
      vk::Rect2D{}.setOffset(vk::Offset2D{}.setX(0.0f).setY(0.0f));

  const auto viewport_state_info =
      vk::PipelineViewportStateCreateInfo{}
          .setFlags(vk::PipelineViewportStateCreateFlags())
          .setViewports(initial_viewport)
          .setScissors(initial_scissor);

  const auto rasterization_state_info =
      vk::PipelineRasterizationStateCreateInfo{}
          .setFlags(vk::PipelineRasterizationStateCreateFlags())
          .setDepthClampEnable(false)
          .setRasterizerDiscardEnable(false)
          .setPolygonMode(vk::PolygonMode::eFill)
          .setCullMode(vk::CullModeFlagBits::eBack)
          .setFrontFace(vk::FrontFace::eCounterClockwise)
          .setDepthBiasEnable(false)
          .setDepthBiasConstantFactor(0.0f)
          .setDepthBiasClamp(0.0f)
          .setDepthBiasSlopeFactor(0.0f)
          .setLineWidth(1.0f);

  auto multisample_state_info =
      vk::PipelineMultisampleStateCreateInfo{}
          .setFlags(vk::PipelineMultisampleStateCreateFlags())
          .setSampleShadingEnable(false)
          .setRasterizationSamples(vk::SampleCountFlagBits::e1);

  const auto color_component_flags =
      vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
      vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA;

  auto color_blend_attachment_state =
      vk::PipelineColorBlendAttachmentState{}
          .setBlendEnable(false)
          .setSrcColorBlendFactor(vk::BlendFactor::eOne)
          .setDstColorBlendFactor(vk::BlendFactor::eZero)
          .setColorBlendOp(vk::BlendOp::eAdd)
          .setSrcAlphaBlendFactor(vk::BlendFactor::eOne)
          .setDstAlphaBlendFactor(vk::BlendFactor::eZero)
          .setAlphaBlendOp(vk::BlendOp::eAdd)
          .setColorWriteMask(color_component_flags);

  auto color_blend_state_info =
      vk::PipelineColorBlendStateCreateInfo{}
          .setFlags(vk::PipelineColorBlendStateCreateFlags())
          .setLogicOpEnable(false)
          .setLogicOp(vk::LogicOp::eNoOp)
          .setAttachments(color_blend_attachment_state)
          .setBlendConstants({1.0f, 1.0f, 1.0f, 1.0f});

  const auto modelinfo_bindings = std::array{
      vk::DescriptorSetLayoutBinding{}
          .setStageFlags(vk::ShaderStageFlagBits::eVertex |
                         vk::ShaderStageFlagBits::eFragment)
          .setDescriptorType(vk::DescriptorType::eUniformBufferDynamic)
          .setBinding(0)
          .setDescriptorCount(1),
  };

  const auto modelinfo_layout_info =
      vk::DescriptorSetLayoutCreateInfo{}
          .setFlags(vk::DescriptorSetLayoutCreateFlags())
          .setBindings(modelinfo_bindings);

  RendererImpl::instance().pipe.animation.modelinfo_layout =
      ContextImpl::device().createDescriptorSetLayoutUnique(
          modelinfo_layout_info, nullptr);

  const auto diffuse_bindings = std::array{
      vk::DescriptorSetLayoutBinding{}
          .setStageFlags(vk::ShaderStageFlagBits::eFragment)
          .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
          .setBinding(0)
          .setDescriptorCount(1),
  };

  const auto diffuse_layout_info =
      vk::DescriptorSetLayoutCreateInfo{}
          .setFlags(vk::DescriptorSetLayoutCreateFlags())
          .setBindings(diffuse_bindings);

  RendererImpl::instance().pipe.animation.diffuse_layout =
      ContextImpl::device().createDescriptorSetLayoutUnique(diffuse_layout_info,
                                                            nullptr);

  const auto set_layouts =
      std::array{RendererImpl::instance().pipe.animation.modelinfo_layout.get(),
                 RendererImpl::instance().pipe.animation.diffuse_layout.get()};

  const auto layout_info = vk::PipelineLayoutCreateInfo{}
                               .setFlags(vk::PipelineLayoutCreateFlags())
                               .setSetLayouts(set_layouts);

  RendererImpl::instance().pipe.animation.layout =
      ContextImpl::device().createPipelineLayoutUnique(layout_info, nullptr);

  auto depth_stencil_state_info = vk::PipelineDepthStencilStateCreateInfo{}
                                      .setDepthTestEnable(true)
                                      .setDepthWriteEnable(true)
                                      .setDepthCompareOp(vk::CompareOp::eLess)
                                      .setDepthBoundsTestEnable(false)
                                      .setMinDepthBounds(0.0f)
                                      .setMaxDepthBounds(1.0f)
                                      .setStencilTestEnable(false);

  auto pipeline_info =
      vk::GraphicsPipelineCreateInfo{}
          .setFlags(vk::PipelineCreateFlags())
          .setStages(shaderstage_infos)
          .setPVertexInputState(&vertex_input_state_info)
          .setPInputAssemblyState(&input_assembly_state_info)
          .setPTessellationState(nullptr)
          .setPViewportState(&viewport_state_info)
          .setPRasterizationState(&rasterization_state_info)
          .setPMultisampleState(&multisample_state_info)
          .setPDepthStencilState(&depth_stencil_state_info)
          .setPColorBlendState(&color_blend_state_info)
          .setPDynamicState(&dynamic_state_info)
          .setLayout(RendererImpl::instance().pipe.animation.layout.get())
          .setRenderPass(RendererImpl::instance().mainpass.renderpass.get());

  auto result = ContextImpl::device().createGraphicsPipelineUnique(
      nullptr, pipeline_info);

  if (result.result != vk::Result::eSuccess) {
    LOG_ERROR("Could not create graphics pipeline");
    return false;
  }

  RendererImpl::instance().pipe.animation.pipeline = std::move(result.value);
  return true;
}

auto initialize_animation_sets() -> bool {
  RendererImpl::instance().pipe.animation.modelinfo_sets.resize(2);
  std::vector<vk::DescriptorBufferInfo> buffer_infos;
  buffer_infos.reserve(frames_in_flight);
  std::vector<vk::WriteDescriptorSet> writes;
  for (std::size_t i = 0; i < frames_in_flight; i++) {
    const auto alloc_info =
        vk::DescriptorSetAllocateInfo{}
            .setDescriptorSetCount(1)
            .setSetLayouts(
                RendererImpl::instance().pipe.animation.modelinfo_layout.get())
            .setDescriptorPool(RendererImpl::instance().pipe.pool.get());

    RendererImpl::instance().pipe.animation.modelinfo_sets[i] =
        ContextImpl::device().allocateDescriptorSets(alloc_info).front();

    buffer_infos.push_back(
        vk::DescriptorBufferInfo{}
            .setBuffer(RendererImpl::instance().uniform_arenas[i].buffer())
            .setRange(sizeof(AnimatedUniform))
            .setOffset(0));

    const auto write =
        vk::WriteDescriptorSet{}
            .setDescriptorType(vk::DescriptorType::eUniformBufferDynamic)
            .setDstSet(
                RendererImpl::instance().pipe.animation.modelinfo_sets[i])
            .setDstBinding(0)
            .setDescriptorCount(1)
            .setBufferInfo(buffer_infos.back());

    writes.push_back(write);
  }

  ContextImpl::device().updateDescriptorSets(
      static_cast<std::uint32_t>(writes.size()), writes.data(), 0, nullptr);
  return true;
}

auto initialize_frames() -> bool {
  RendererImpl::instance().frames.resize(frames_in_flight);

  const auto diffuse_sets_count = 100;
  const auto sizes =
      std::array{vk::DescriptorPoolSize{}
                     .setDescriptorCount(diffuse_sets_count)
                     .setType(vk::DescriptorType::eCombinedImageSampler)};

  const auto pool_info =
      vk::DescriptorPoolCreateInfo{}.setPoolSizes(sizes).setMaxSets(
          diffuse_sets_count);

  for (auto &frame : RendererImpl::instance().frames) {
    frame.diffuse_pool =
        ContextImpl::device().createDescriptorPoolUnique(pool_info);
  }

  return true;
}

static void imgui_check_vk_result(VkResult err) {
  if (err == VK_SUCCESS) {
    return;
  }

  LOG_ERROR("[ImGui vulkan] Error: VkResult = {}",
            vk::to_string(vk::Result(err)));
}

auto initialize_imgui() -> bool {
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();

  // Enable Keyboard Controls
  ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

  // Enable Gamepad Controls
  ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;

  // Disable layout caching
  ImGui::GetIO().IniFilename = nullptr;

  ImGui::StyleColorsDark();

  // Use the scale of the display the window is currently on.
  float font_scale = ImGui_ImplSDL2_GetContentScaleForWindow(
                         ContextImpl::instance().window.get()) *
                     RendererImpl::instance().pipe.imgui.ui_scale;

  ImGuiStyle &style = ImGui::GetStyle();
  style.ScaleAllSizes(font_scale);
  style.FontScaleDpi = font_scale;

  auto const pool_sizes = std::vector<vk::DescriptorPoolSize>{
      vk::DescriptorPoolSize{}
          .setType(vk::DescriptorType::eSampler)
          .setDescriptorCount(1000),
      vk::DescriptorPoolSize{}
          .setType(vk::DescriptorType::eCombinedImageSampler)
          .setDescriptorCount(1000),
      vk::DescriptorPoolSize{}
          .setType(vk::DescriptorType::eSampledImage)
          .setDescriptorCount(1000),
      vk::DescriptorPoolSize{}
          .setType(vk::DescriptorType::eStorageImage)
          .setDescriptorCount(1000),
      vk::DescriptorPoolSize{}
          .setType(vk::DescriptorType::eUniformTexelBuffer)
          .setDescriptorCount(1000),
      vk::DescriptorPoolSize{}
          .setType(vk::DescriptorType::eStorageTexelBuffer)
          .setDescriptorCount(1000),
      vk::DescriptorPoolSize{}
          .setType(vk::DescriptorType::eUniformBuffer)
          .setDescriptorCount(1000),
      vk::DescriptorPoolSize{}
          .setType(vk::DescriptorType::eStorageBuffer)
          .setDescriptorCount(1000),
      vk::DescriptorPoolSize{}
          .setType(vk::DescriptorType::eUniformBufferDynamic)
          .setDescriptorCount(1000),
      vk::DescriptorPoolSize{}
          .setType(vk::DescriptorType::eStorageBufferDynamic)
          .setDescriptorCount(1000),
      vk::DescriptorPoolSize{}
          .setType(vk::DescriptorType::eInputAttachment)
          .setDescriptorCount(1000),
  };

  auto const pool_info =
      vk::DescriptorPoolCreateInfo{}
          .setPoolSizes(pool_sizes)
          .setMaxSets(10000)
          .setFlags(vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet);

  RendererImpl::instance().pipe.imgui.pool =
      ContextImpl::device().createDescriptorPoolUnique(pool_info);

  ImGui_ImplSDL2_InitForVulkan(ContextImpl::instance().window.get());
  ImGui_ImplVulkan_InitInfo init_info = {};
  init_info.Instance = ContextImpl::instance().vkinstance.get();
  init_info.PhysicalDevice = ContextImpl::physical_device();
  init_info.Device = ContextImpl::device();
  init_info.QueueFamily = ContextImpl::instance().queuefamily_index;
  init_info.Queue = ContextImpl::instance().queue;
  init_info.DescriptorPool = RendererImpl::instance().pipe.imgui.pool.get();
  init_info.MinImageCount = static_cast<std::uint32_t>(
      RendererImpl::instance().swapchain_images.size());
  init_info.ImageCount = static_cast<std::uint32_t>(
      RendererImpl::instance().swapchain_images.size());
  init_info.Allocator = nullptr;
  init_info.PipelineInfoMain.RenderPass =
      RendererImpl::instance().mainpass.renderpass.get();
  init_info.PipelineInfoMain.Subpass = 0;
  init_info.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
  init_info.CheckVkResultFn = imgui_check_vk_result;
  ImGui_ImplVulkan_Init(&init_info);
  return true;
}

auto destroy_imgui() -> void {
  ImGui_ImplVulkan_Shutdown();
  ImGui_ImplSDL2_Shutdown();
  ImGui::DestroyContext();
}

auto process_events_imgui() -> void {
  const auto events = ContextImpl::instance().events;
  for (auto event : events) {
    ImGui_ImplSDL2_ProcessEvent(&event);
  }
}

auto render_imgui(vk::CommandBuffer commandbuffer) -> void {
  ImGui::Render();
  ImDrawData *draw_data = ImGui::GetDrawData();
  auto imgui_pipeline = VkPipeline{VK_NULL_HANDLE};
  ImGui_ImplVulkan_RenderDrawData(draw_data, commandbuffer, imgui_pipeline);
}

enum class RenderFrame { Yes, No };

[[nodiscard]]
auto wait_for_next_frame() -> RenderFrame {
  const auto fences =
      std::array{RendererImpl::instance()
                     .in_flight[RendererImpl::instance().flightframe]
                     .get()};
  const auto max_wait = std::numeric_limits<std::uint64_t>::max();
  vk::Result wait_result =
      ContextImpl::device().waitForFences(fences, true, max_wait);
  if (wait_result != vk::Result::eSuccess) {
    LOG_ERROR("Could not wait for swapchain");
    return RenderFrame::No;
  }

  const auto no_timeout = std::numeric_limits<uint64_t>::max();
  auto image_index = std::uint32_t{0};
  const vk::Result result = ContextImpl::device().acquireNextImageKHR(
      RendererImpl::instance().swapchain.get(), no_timeout,
      RendererImpl::instance()
          .image_available[RendererImpl::instance().flightframe]
          .get(),
      nullptr, &image_index);

  switch (result) {
  case vk::Result::eSuccess:
    break;
  case vk::Result::eSuboptimalKHR:
    // Image *was* acquired and the semaphore will signal: render this frame,
    // recreate before the next one.
    RendererImpl::instance().swapchain_dirty = true;
    break;
  case vk::Result::eErrorOutOfDateKHR:
    // Nothing acquired, semaphore not signaled, fence untouched: just skip.
    RendererImpl::instance().swapchain_dirty = true;
    return RenderFrame::No;
  default:
    LOG_ERROR("acquireNextImageKHR failed: {}", vk::to_string(result));
    return RenderFrame::No;
  }

  ContextImpl::device().resetFences(fences);
  RendererImpl::instance().image_index = image_index;
  return RenderFrame::Yes;
}

auto view_matrix() -> glm::mat4 {
  const auto camera = RendererImpl::instance().camera;
  const auto target = camera.position() + camera.forward();
  return glm::lookAt(camera.position(), target, camera.up());
}

auto projection_matrix() -> glm::mat4 {
  const auto camera = RendererImpl::instance().camera;
  const auto extent = RendererImpl::instance().mainpass.extent;
  float aspect =
      static_cast<float>(extent.width) / static_cast<float>(extent.height);
  glm::mat4 proj =
      glm::perspective(camera.fov_y(), aspect, camera.near(), camera.far());
  proj[1][1] *= -1.0f;
  return proj;
}

template <typename T>
auto bind_mesh(T &mesh, vk::CommandBuffer commandbuffer) -> void {
  const auto vertex_buffers = std::array{mesh.vertices.buffer()};
  const auto vertex_offsets =
      std::array<vk::DeviceSize, vertex_buffers.size()>{0};

  commandbuffer.bindVertexBuffers(
      0, static_cast<std::uint32_t>(vertex_buffers.size()),
      vertex_buffers.data(), vertex_offsets.data());

  vk::DeviceSize indices_offset = 0;
  vk::Buffer indices_buffer = mesh.indices.buffer();
  commandbuffer.bindIndexBuffer(indices_buffer, indices_offset,
                                vk::IndexType::eUint32);
}

template <typename T>
  requires std::is_trivially_copyable_v<T>
[[nodiscard]]
auto push_and_bind_uniform(vk::CommandBuffer commandbuffer,
                           vk::PipelineLayout layout, std::uint32_t set_index,
                           vk::DescriptorSet set, UniformArena &arena,
                           const T &data) -> bool {
  auto allocation = arena.allocate(sizeof(T));
  if (!allocation.has_value()) {
    LOG_ERROR("Ran out of uniform arena memory");
    return false;
  }

  std::memcpy(allocation->ptr, &data, sizeof(T));

  const auto offset = static_cast<std::uint32_t>(allocation->dynamic_offset);

  commandbuffer.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, layout,
                                   set_index, 1, &set, 1, &offset);
  return true;
}

template <typename U>
auto set_uniform_lighting(U &uniform, const RendererImpl::Frame &frame,
                          const DrawOptions &options) -> void {
  auto &hemisphere_lights = frame.hemisphere_lights;
  auto &directional_lights = frame.directional_lights;
  auto &point_lights = frame.point_lights;
  auto &spot_lights = frame.spot_lights;

  if (!hemisphere_lights.empty()) {
    uniform.hemisphere_light = to_uniform(hemisphere_lights[0]);
  }

  if (!directional_lights.empty()) {
    uniform.directional_light = to_uniform(directional_lights[0]);
  }

  const auto point_lights_size =
      std::min(point_lights.size(), max_point_lights);
  for (std::size_t i = 0; i < point_lights_size; i++) {
    uniform.point_lights[i] = to_uniform(point_lights[i]);
  }

  const auto spot_lights_size = std::min(spot_lights.size(), max_spot_lights);
  for (std::size_t i = 0; i < spot_lights_size; i++) {
    uniform.spot_lights[i] = to_uniform(spot_lights[i]);
  }

  uniform.fog =
      to_uniform(options.fog.value_or(RendererImpl::instance().default_fog));

  uniform.alpha_cutoff = options.alpha_cutoff;
  uniform.tint = to_uniform(options.tint);
  uniform.uv_offset = options.uv_offset;
  uniform.uv_scale = options.uv_scale;
}

auto set_uniform_animation_bones(AnimatedUniform &uniform,
                                 std::span<const glm::mat4> bones) -> void {
  for (std::size_t curr_bone = 0;
       curr_bone < std::min(max_animation_bones, bones.size()); curr_bone++) {
    uniform.animation_bones[curr_bone] = bones[curr_bone];
  }
}

auto get_diffuse_set(TextureRef ref, FlatSortedSet<vk::DescriptorSet> &cache,
                     vk::DescriptorPool pool, vk::DescriptorSetLayout layout)
    -> std::optional<vk::DescriptorSet> {
  const auto key = hash_combine({ref.index(), ref.generation()});
  if (auto *cached = cache.find(key)) {
    return *cached;
  }

  auto *diffuse = AssetsImpl::instance().get(ref);
  if (!diffuse) {
    LOG_ERROR("Got invalid diffuse in draw commands");
    return std::nullopt;
  }

  const auto allocate_info =
      vk::DescriptorSetAllocateInfo{}.setDescriptorPool(pool).setSetLayouts(
          layout);
  const auto set =
      ContextImpl::device().allocateDescriptorSets(allocate_info)[0];

  const auto image_info =
      vk::DescriptorImageInfo{}
          .setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal)
          .setSampler(diffuse->texture.sampler())
          .setImageView(diffuse->texture.view());
  const auto write =
      vk::WriteDescriptorSet{}
          .setDstSet(set)
          .setDstBinding(0)
          .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
          .setImageInfo(image_info);
  ContextImpl::device().updateDescriptorSets(write, nullptr);

  cache.insert(key, set);
  return set;
}

} // namespace

static std::unique_ptr<RendererImpl> g_instance{nullptr};

auto RendererImpl::instance() -> RendererImpl & { return *g_instance; }

auto RendererImpl::destroy() -> void {
  if (g_instance == nullptr) {
    return;
  }

  ContextImpl::device().waitIdle();
  destroy_imgui();
  g_instance.reset();
}

[[nodiscard]]
auto RendererImpl::initialize(const InitializeConfig &config) -> bool {
  if (g_instance != nullptr) {
    destroy();
  }

  g_instance.reset(new RendererImpl);

  if (!initialize_fixed_update(config)) {
    return false;
  }

  if (!initialize_rendergraphs()) {
    return false;
  }

  if (!initialize_uniform_arenas()) {
    return false;
  }

  if (!initialize_swapchain(config)) {
    return false;
  }

  if (!initialize_swapchain_images()) {
    return false;
  }

  if (!initialize_swapchain_imageviews()) {
    return false;
  }

  if (!initialize_synchronization()) {
    return false;
  }

  if (!initialize_descriptorpool()) {
    return false;
  }

  if (!initialize_mainpass_attachments()) {
    return false;
  }

  if (!initialize_mainpass()) {
    return false;
  }

  if (!initialize_flatcolor_pipe()) {
    return false;
  }

  if (!initialize_flatcolor_sets()) {
    return false;
  }

  if (!initialize_texture_pipe()) {
    return false;
  }

  if (!initialize_texture_sets()) {
    return false;
  }

  if (!initialize_animation_pipe()) {
    return false;
  }

  if (!initialize_animation_sets()) {
    return false;
  }

  if (!initialize_frames()) {
    return false;
  }

  if (!initialize_imgui()) {
    return false;
  }

  return true;
}

namespace {

auto choose_composite_alpha(vk::CompositeAlphaFlagsKHR supported)
    -> vk::CompositeAlphaFlagBitsKHR {
  constexpr auto preferred = std::array{
      vk::CompositeAlphaFlagBitsKHR::eOpaque,
      vk::CompositeAlphaFlagBitsKHR::eInherit,
      vk::CompositeAlphaFlagBitsKHR::ePreMultiplied,
      vk::CompositeAlphaFlagBitsKHR::ePostMultiplied,
  };

  for (const auto mode : preferred) {
    if (supported & mode) {
      return mode;
    }
  }

  return vk::CompositeAlphaFlagBitsKHR::eOpaque;
}

auto recreate_swapchain(vk::SwapchainKHR old_swapchain) -> bool {
  const auto window_capabilities =
      ContextImpl::physical_device().getSurfaceCapabilitiesKHR(
          ContextImpl::instance().surface.get());

  auto &renderer = RendererImpl::instance();

  const auto supports_identity =
      static_cast<bool>(window_capabilities.supportedTransforms &
                        vk::SurfaceTransformFlagBitsKHR::eIdentity);

  const auto pre_transform = (supports_identity)
                                 ? vk::SurfaceTransformFlagBitsKHR::eIdentity
                                 : window_capabilities.currentTransform;

  const auto composite_alpha =
      choose_composite_alpha(window_capabilities.supportedCompositeAlpha);

  auto extent = window_capabilities.currentExtent;
  if (extent.width ==
      std::numeric_limits<std::uint32_t>::max()) { // Wayland: we pick
    const auto window = ContextImpl::instance().window_extent;
    extent.width =
        std::clamp(window.width, window_capabilities.minImageExtent.width,
                   window_capabilities.maxImageExtent.width);
    extent.height =
        std::clamp(window.height, window_capabilities.minImageExtent.height,
                   window_capabilities.maxImageExtent.height);
  }

  if (extent.width == 0 || extent.height == 0) {
    return false; // minimized meanwhile, stays dirty
  }

  renderer.swapchain_extent = extent;

  const auto create_info =
      vk::SwapchainCreateInfoKHR{}
          .setFlags(vk::SwapchainCreateFlagsKHR())
          .setSurface(ContextImpl::instance().surface.get())
          .setMinImageCount(
              static_cast<std::uint32_t>(renderer.swapchain_images.size()))
          .setImageFormat(renderer.swapchain_format.format)
          .setImageColorSpace(renderer.swapchain_format.colorSpace)
          .setImageExtent(renderer.swapchain_extent)
          .setImageArrayLayers(1)
          .setImageUsage(vk::ImageUsageFlagBits::eColorAttachment |
                         vk::ImageUsageFlagBits::eTransferSrc |
                         vk::ImageUsageFlagBits::eTransferDst |
                         vk::ImageUsageFlagBits::eSampled)
          .setClipped(true)
          .setPreTransform(pre_transform)
          .setCompositeAlpha(composite_alpha)
          .setPresentMode(RendererImpl::instance().present_mode)
          .setImageSharingMode(vk::SharingMode::eExclusive)
          .setOldSwapchain(old_swapchain);

  renderer.swapchain =
      ContextImpl::device().createSwapchainKHRUnique(create_info, nullptr);

  return true;
}

auto recreate_present_resources() -> bool {
  RendererImpl::instance().render_finished.clear();
  for (vk::UniqueSemaphore &semaphore :
       RendererImpl::instance().render_finished) {
    semaphore = ContextImpl::device().createSemaphoreUnique(
        vk::SemaphoreCreateInfo{}, nullptr);
  }

  return true;
}

auto initialize_mainpass_framebuffers() -> bool { return true; }

} // namespace

auto RendererImpl::reinitialize() -> void {
  auto &renderer = RendererImpl::instance();
  ContextImpl::device().waitIdle();

  if (!recreate_swapchain(
          renderer.swapchain.get()) || // old one as oldSwapchain
      !initialize_swapchain_images() ||
      !initialize_swapchain_imageviews() ||
      !recreate_present_resources() ||       // render_finished + presentbuffers
      !initialize_mainpass_attachments() ||  // with clear() first
      !initialize_mainpass_framebuffers()) { // with clear() first
    LOG_ERROR("Could not recreate swapchain");
    return; // stays dirty, retried next frame
  }

  ImGui_ImplVulkan_SetMinImageCount(
      static_cast<std::uint32_t>(renderer.swapchain_images.size()));
  renderer.swapchain_dirty = false;
}

auto RendererImpl::begin_frame() -> void {
  auto &renderer = RendererImpl::instance();
  auto &frame = renderer.frames[renderer.flightframe];

  const auto extent = ContextImpl::instance().window_extent;
  const bool can_render =
      !window_hidden() && extent.width != 0 && extent.height != 0;

  if (can_render && renderer.swapchain_dirty) {
    reinitialize();
  }

  renderer.frame_acquired =
      can_render && (wait_for_next_frame() == RenderFrame::Yes);

  ImGui_ImplVulkan_NewFrame();
  ImGui_ImplSDL2_NewFrame();
  ImGui::NewFrame();
  process_events_imgui();

  const auto duration = renderer.deltatime_timer.stop();
  if (duration.has_value()) {
    renderer.deltatime = duration.value().count();
  } else {
    renderer.deltatime = 0;
  }

  renderer.deltatime_timer.start();
  frame.drawflatcolor.clear();
  frame.drawtexture.clear();
  frame.drawanimation.clear();
  frame.hemisphere_lights.clear();
  frame.directional_lights.clear();
  frame.point_lights.clear();
  frame.spot_lights.clear();

  // Only reset gpu resources if the frame is ready to be used
  if (renderer.frame_acquired) {
    frame.texture_diffuse_sets.reset();
    frame.animation_diffuse_sets.reset();
    ContextImpl::device().resetDescriptorPool(frame.diffuse_pool.get());
  }
}

auto RendererImpl::end_frame() -> void {

  auto &renderer = RendererImpl::instance();
  auto &pipe = renderer.pipe;
  auto &frame = renderer.frames[RendererImpl::instance().flightframe];
  auto &uniform_arena =
      RendererImpl::instance()
          .uniform_arenas[RendererImpl::instance().flightframe];

  auto &rendergraph = RendererImpl::instance()
                          .rendergraphs[RendererImpl::instance().flightframe];

  if (!renderer.frame_acquired) {
    ImGui::EndFrame();
    return;
  }

  uniform_arena.reset();

  const auto draw_task = TaskID{0};

  rendergraph = TaskGraph{};
  rendergraph.set_end(draw_task);
  rendergraph.add_task(draw_task, [&](vk::CommandBuffer commandbuffer) {
    const auto render_area =
        vk::Rect2D{}
            .setOffset(vk::Offset2D{}.setX(0.0f).setY(0.0f))
            .setExtent(renderer.mainpass.extent);

    auto clearcolor = renderer.clearcolor;
    const auto clearvalues = std::array<vk::ClearValue, 2>{
        vk::ClearColorValue{static_cast<float>(clearcolor.r) / 255.0f,
                            static_cast<float>(clearcolor.g) / 255.0f,
                            static_cast<float>(clearcolor.b) / 255.0f,
                            static_cast<float>(clearcolor.a) / 255.0f},
        vk::ClearDepthStencilValue{1.0f, 0}};

    const auto view = view_matrix();
    const auto projection = projection_matrix();

    const auto renderpass_begin_info =
        vk::RenderPassBeginInfo{}
            .setRenderPass(renderer.mainpass.renderpass.get())
            .setFramebuffer(
                renderer.mainpass
                    .framebuffers[RendererImpl::instance().flightframe]
                    .get())
            .setRenderArea(render_area)
            .setClearValues(clearvalues);

    commandbuffer.beginRenderPass(renderpass_begin_info,
                                  vk::SubpassContents::eInline);
    const auto extent = renderer.mainpass.extent;

    const auto viewport = vk::Viewport{}
                              .setX(0)
                              .setY(0)
                              .setWidth(static_cast<float>(extent.width))
                              .setHeight(static_cast<float>(extent.height))
                              .setMinDepth(0.0f)
                              .setMaxDepth(1.0f);

    const auto scissor =
        vk::Rect2D{}.setOffset({0, 0}).setExtent({extent.width, extent.height});

    commandbuffer.setViewport(0, viewport);
    commandbuffer.setScissor(0, scissor);
    commandbuffer.bindPipeline(
        vk::PipelineBindPoint::eGraphics,
        RendererImpl::instance().pipe.flatcolor.pipeline.get());

    for (auto &command : frame.drawflatcolor) {
      auto *mesh = AssetsImpl::instance().get(command.mesh);
      if (!mesh) {
        // TODO: make it go back to the default mesh
        LOG_ERROR("Got invalid mesh in draw commands");
        continue;
      }

      bind_mesh(*mesh, commandbuffer);

      auto uniform = FlatColorUniform{};
      uniform.model = command.location;
      uniform.view = view;
      uniform.projection = projection;
      uniform.color = glm::vec3{static_cast<float>(command.color.r) / 255,
                                static_cast<float>(command.color.g) / 255,
                                static_cast<float>(command.color.b) / 255} *
                      glm::vec3(to_uniform(command.options.tint));

      const auto layout = pipe.flatcolor.layout.get();

      const auto set_index = std::uint32_t{0};
      const auto set =
          renderer.pipe.flatcolor
              .modelinfo_sets[RendererImpl::instance().flightframe];

      auto ok = push_and_bind_uniform(commandbuffer, layout, set_index, set,
                                      uniform_arena, uniform);
      if (!ok) {
        continue;
      }

      commandbuffer.drawIndexed(mesh->indices_count, 1, 0, 0, 0);
    }

    commandbuffer.bindPipeline(vk::PipelineBindPoint::eGraphics,
                               renderer.pipe.texture.pipeline.get());

    for (auto &command : frame.drawtexture) {
      if (command.options.render_mode != RenderMode::Opaque) {
        continue;
      }

      auto *mesh = AssetsImpl::instance().get(command.mesh);
      if (!mesh) {
        LOG_ERROR("Got invalid mesh in draw commands");
        continue;
      }

      bind_mesh(*mesh, commandbuffer);

      auto diffuse_set = get_diffuse_set(
          command.diffuse, frame.texture_diffuse_sets, frame.diffuse_pool.get(),
          renderer.pipe.texture.diffuse_layout.get());
      if (!diffuse_set) {
        continue;
      }

      commandbuffer.bindDescriptorSets(vk::PipelineBindPoint::eGraphics,
                                       renderer.pipe.texture.layout.get(), 1,
                                       *diffuse_set, nullptr);

      auto uniform = TextureUniform{};
      uniform.model = command.location;
      uniform.view = view;
      uniform.projection = projection;

      set_uniform_lighting(uniform, frame, command.options);

      const auto layout = RendererImpl::instance().pipe.texture.layout.get();
      const auto set_index = std::uint32_t{0};
      const auto set =
          renderer.pipe.texture
              .modelinfo_sets[RendererImpl::instance().flightframe];

      auto ok = push_and_bind_uniform(commandbuffer, layout, set_index, set,
                                      uniform_arena, uniform);
      if (!ok) {
        continue;
      }

      commandbuffer.drawIndexed(mesh->indices_count, 1, 0, 0, 0);
    }

    commandbuffer.bindPipeline(vk::PipelineBindPoint::eGraphics,
                               renderer.pipe.texture.cutout_pipeline.get());

    for (auto &command : frame.drawtexture) {
      if (command.options.render_mode != RenderMode::Cutout) {
        continue;
      }

      auto *mesh = AssetsImpl::instance().get(command.mesh);
      if (!mesh) {
        LOG_ERROR("Got invalid mesh in draw commands");
        continue;
      }

      bind_mesh(*mesh, commandbuffer);

      auto diffuse_set = get_diffuse_set(
          command.diffuse, frame.texture_diffuse_sets, frame.diffuse_pool.get(),
          renderer.pipe.texture.diffuse_layout.get());
      if (!diffuse_set) {
        continue;
      }

      commandbuffer.bindDescriptorSets(vk::PipelineBindPoint::eGraphics,
                                       renderer.pipe.texture.layout.get(), 1,
                                       *diffuse_set, nullptr);

      auto uniform = TextureUniform{};
      uniform.model = command.location;
      uniform.view = view;
      uniform.projection = projection;

      set_uniform_lighting(uniform, frame, command.options);

      const auto layout = RendererImpl::instance().pipe.texture.layout.get();
      const auto set_index = std::uint32_t{0};
      const auto set =
          renderer.pipe.texture
              .modelinfo_sets[RendererImpl::instance().flightframe];

      auto ok = push_and_bind_uniform(commandbuffer, layout, set_index, set,
                                      uniform_arena, uniform);
      if (!ok) {
        continue;
      }

      commandbuffer.drawIndexed(mesh->indices_count, 1, 0, 0, 0);
    }

    commandbuffer.bindPipeline(vk::PipelineBindPoint::eGraphics,
                               renderer.pipe.animation.pipeline.get());

    for (auto &command : frame.drawanimation) {
      auto *mesh = AssetsImpl::instance().get(command.mesh);
      if (!mesh) {
        LOG_ERROR("Got invalid mesh in draw commands");
        continue;
      }

      bind_mesh(*mesh, commandbuffer);

      auto diffuse_set =
          get_diffuse_set(command.diffuse, frame.animation_diffuse_sets,
                          frame.diffuse_pool.get(),
                          renderer.pipe.animation.diffuse_layout.get());
      if (!diffuse_set) {
        continue;
      }

      commandbuffer.bindDescriptorSets(vk::PipelineBindPoint::eGraphics,
                                       renderer.pipe.animation.layout.get(), 1,
                                       *diffuse_set, nullptr);

      auto uniform = AnimatedUniform{};
      uniform.model = command.location;
      uniform.view = view;
      uniform.projection = projection;
      set_uniform_lighting(uniform, frame, command.options);
      set_uniform_animation_bones(uniform, command.bone_matrices);

      const auto set =
          pipe.animation.modelinfo_sets[RendererImpl::instance().flightframe];

      auto ok = push_and_bind_uniform(commandbuffer,
                                      renderer.pipe.animation.layout.get(), 0,
                                      set, uniform_arena, uniform);
      if (!ok) {
        continue;
      }

      commandbuffer.drawIndexed(mesh->indices_count, 1, 0, 0, 0);
    }

    render_imgui(commandbuffer);
    commandbuffer.endRenderPass();
  });

  auto rendergraph_finished_signal = rendergraph.evaluate();

  vk::CommandBuffer commandbuffer =
      RendererImpl::instance()
          .presentbuffers[RendererImpl::instance().flightframe]
          .get();

  commandbuffer.reset();
  auto begin_info = vk::CommandBufferBeginInfo{};
  commandbuffer.begin(begin_info);

  {
    auto range = vk::ImageSubresourceRange{}
                     .setAspectMask(vk::ImageAspectFlagBits::eColor)
                     .setBaseMipLevel(0)
                     .setLevelCount(1)
                     .setBaseArrayLayer(0)
                     .setLayerCount(1);

    auto barrier =
        vk::ImageMemoryBarrier{}
            .setImage(
                RendererImpl::instance()
                    .swapchain_images[RendererImpl::instance().image_index])
            .setSubresourceRange(range)
            .setOldLayout(vk::ImageLayout::eUndefined)
            .setNewLayout(vk::ImageLayout::eTransferDstOptimal)
            .setSrcAccessMask(vk::AccessFlags())
            .setDstAccessMask(vk::AccessFlagBits::eTransferWrite)
            .setSrcQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
            .setDstQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED);

    commandbuffer.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer,
                                  vk::PipelineStageFlagBits::eTransfer,
                                  vk::DependencyFlags(), nullptr, nullptr,
                                  barrier);
  }

  Texture &texture_to_present =
      RendererImpl::instance()
          .mainpass.color_attachments[RendererImpl::instance().flightframe];

  {
    auto range = vk::ImageSubresourceRange{}
                     .setAspectMask(vk::ImageAspectFlagBits::eColor)
                     .setBaseMipLevel(0)
                     .setLevelCount(1)
                     .setBaseArrayLayer(0)
                     .setLayerCount(1);

    auto barrier = vk::ImageMemoryBarrier{}
                       .setImage(texture_to_present.image())
                       .setSubresourceRange(range)
                       .setOldLayout(vk::ImageLayout::eColorAttachmentOptimal)
                       .setNewLayout(vk::ImageLayout::eTransferSrcOptimal)
                       .setSrcAccessMask(vk::AccessFlags())
                       .setDstAccessMask(vk::AccessFlagBits::eTransferRead)
                       .setSrcQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
                       .setDstQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED);

    commandbuffer.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer,
                                  vk::PipelineStageFlagBits::eTransfer,
                                  vk::DependencyFlags(), nullptr, nullptr,
                                  barrier);
  }
  {
    auto src_subresource = vk::ImageSubresourceLayers{}
                               .setAspectMask(vk::ImageAspectFlagBits::eColor)
                               .setBaseArrayLayer(0)
                               .setLayerCount(1)
                               .setMipLevel(0);

    const auto src_offsets =
        std::array{vk::Offset3D{}.setX(0).setY(0).setZ(0),
                   vk::Offset3D{}
                       .setX(static_cast<std::int32_t>(
                           RendererImpl::instance().mainpass.extent.width))
                       .setY(static_cast<std::int32_t>(
                           RendererImpl::instance().mainpass.extent.height))
                       .setZ(1)};

    auto dst_subresource = vk::ImageSubresourceLayers{}
                               .setAspectMask(vk::ImageAspectFlagBits::eColor)
                               .setBaseArrayLayer(0)
                               .setLayerCount(1)
                               .setMipLevel(0);

    const auto dst_offsets =
        std::array{vk::Offset3D{}.setX(0).setY(0).setZ(0),
                   vk::Offset3D{}
                       .setX(static_cast<std::int32_t>(
                           RendererImpl::instance().mainpass.extent.width))
                       .setY(static_cast<std::int32_t>(
                           RendererImpl::instance().mainpass.extent.height))
                       .setZ(1)};

    auto image_blit = vk::ImageBlit{}
                          .setSrcOffsets(src_offsets)
                          .setSrcSubresource(src_subresource)
                          .setDstOffsets(dst_offsets)
                          .setDstSubresource(dst_subresource);

    commandbuffer.blitImage(
        texture_to_present.image(), vk::ImageLayout::eTransferSrcOptimal,
        RendererImpl::instance()
            .swapchain_images[RendererImpl::instance().image_index],
        vk::ImageLayout::eTransferDstOptimal, image_blit, vk::Filter::eLinear);
  }
  {
    // Here we transfer the color attachment of the renderpass into
    // transfersrc so we can blit it to the swapchain
    auto to_present_range = vk::ImageSubresourceRange{}
                                .setAspectMask(vk::ImageAspectFlagBits::eColor)
                                .setBaseMipLevel(0)
                                .setLevelCount(1)
                                .setBaseArrayLayer(0)
                                .setLayerCount(1);

    auto to_present_barrier =
        vk::ImageMemoryBarrier{}
            .setImage(
                RendererImpl::instance()
                    .swapchain_images[RendererImpl::instance().image_index])
            .setSubresourceRange(to_present_range)
            .setOldLayout(vk::ImageLayout::eTransferDstOptimal)
            .setNewLayout(vk::ImageLayout::ePresentSrcKHR)
            .setSrcAccessMask(vk::AccessFlagBits::eTransferWrite)
            .setDstAccessMask(vk::AccessFlags())
            .setSrcQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
            .setDstQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED);

    commandbuffer.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer,
                                  vk::PipelineStageFlagBits::eBottomOfPipe,
                                  vk::DependencyFlags(), nullptr, nullptr,
                                  to_present_barrier);
  }
  commandbuffer.end();

  const auto wait_semaphores =
      std::array{RendererImpl::instance()
                     .image_available[RendererImpl::instance().flightframe]
                     .get(),
                 rendergraph_finished_signal};
  const auto wait_dst_stage_masks = std::array<vk::PipelineStageFlags, 2>{
      vk::PipelineStageFlagBits::eTransfer,
      vk::PipelineStageFlagBits::eTransfer};

  const auto queue_signal_semaphores =
      std::array{RendererImpl::instance()
                     .render_finished[RendererImpl::instance().image_index]
                     .get()};
  auto submit_info = vk::SubmitInfo{}
                         .setWaitSemaphores(wait_semaphores)
                         .setWaitDstStageMask(wait_dst_stage_masks)
                         .setCommandBuffers({commandbuffer})
                         .setSignalSemaphores(queue_signal_semaphores);

  ContextImpl::instance().queue.submit(
      submit_info, RendererImpl::instance()
                       .in_flight[RendererImpl::instance().flightframe]
                       .get());

  const auto swapchains = std::array{RendererImpl::instance().swapchain.get()};
  const auto image_indices = std::array{RendererImpl::instance().image_index};
  const auto present_wait_semaphores = queue_signal_semaphores;
  const auto present_info = vk::PresentInfoKHR{}
                                .setWaitSemaphores(present_wait_semaphores)
                                .setSwapchains(swapchains)
                                .setImageIndices(image_indices);

  const auto present_result =
      ContextImpl::instance().queue.presentKHR(&present_info);
  if (present_result == vk::Result::eSuboptimalKHR ||
      present_result == vk::Result::eErrorOutOfDateKHR) {
    RendererImpl::instance().swapchain_dirty = true;
  } else if (present_result != vk::Result::eSuccess) {
    LOG_ERROR("presentKHR failed: {}", vk::to_string(present_result));
  }

  RendererImpl::instance().flightframe =
      (RendererImpl::instance().flightframe + 1) % frames_in_flight;
}

auto Renderer::set_clearcolor(Color color) -> void {
  RendererImpl::instance().clearcolor = color;
}

auto Renderer::set_camera(Camera camera) -> void {
  RendererImpl::instance().camera = camera;
}

auto Renderer::draw_flatcolor(glm::mat4 location, MeshRef mesh, Color color,
                              DrawOptions options) -> void {
  RendererImpl::instance()
      .frames[RendererImpl::instance().flightframe]
      .drawflatcolor.emplace_back(location, mesh, color, options);
}

auto Renderer::draw_textured(glm::mat4 location, MeshRef mesh,
                             TextureRef texture, DrawOptions options) -> void {
  RendererImpl::instance()
      .frames[RendererImpl::instance().flightframe]
      .drawtexture.emplace_back(location, mesh, texture, options);
}

auto Renderer::draw_animated(glm::mat4 location, AnimatedMeshRef mesh,
                             TextureRef texture,
                             std::span<const glm::mat4> bone_matrices,
                             DrawOptions options) -> void {
  RendererImpl::instance()
      .frames[RendererImpl::instance().flightframe]
      .drawanimation.emplace_back(
          location, mesh, texture,
          bone_matrices | std::ranges::to<std::vector>(), options);
}

auto Renderer::draw_light(HemisphereLight light, float intensity) -> void {
  auto &lights = RendererImpl::instance()
                     .frames[RendererImpl::instance().flightframe]
                     .hemisphere_lights;

  lights.push_back(light);
  lights.back().intensity *= intensity;
}

auto Renderer::draw_light(DirectionalLight light, float intensity) -> void {
  auto &lights = RendererImpl::instance()
                     .frames[RendererImpl::instance().flightframe]
                     .directional_lights;

  lights.push_back(light);
  lights.back().intensity *= intensity;
}

auto Renderer::draw_light(PointLight light, float intensity) -> void {
  auto &lights = RendererImpl::instance()
                     .frames[RendererImpl::instance().flightframe]
                     .point_lights;

  lights.push_back(light);
  lights.back().intensity *= intensity;
}

auto Renderer::draw_light(SpotLight light, float intensity) -> void {
  auto &lights = RendererImpl::instance()
                     .frames[RendererImpl::instance().flightframe]
                     .spot_lights;

  lights.push_back(light);
  lights.back().intensity *= intensity;
}

auto Renderer::set_default_fog(Fog fog) -> void {
  RendererImpl::instance().default_fog = fog;
}

} // namespace bubble
