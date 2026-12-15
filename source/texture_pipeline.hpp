#pragma once

#include "context.hpp"

#include <cstdint>
#include <optional>
#include <span>

namespace bubble {

struct TexturePipelineCreateInfo {
  std::span<const std::uint32_t> vertex_spirv;
  std::span<const std::uint32_t> fragment_spirv;
  vk::PipelineLayout pipeline_layout;
  vk::RenderPass renderpass;
  vk::CullModeFlags cull_mode_flags;
  bool depth_write;
  vk::PipelineColorBlendAttachmentState blend;
};

auto create_texture_pipeline(const TexturePipelineCreateInfo &info)
    -> std::optional<vk::UniquePipeline>;

} // namespace bubble
