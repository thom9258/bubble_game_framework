#include "texture_pipeline.hpp"

#include <bubble/renderer.hpp>

namespace bubble {

auto create_texture_pipeline(const TexturePipelineCreateInfo &info)
    -> std::optional<vk::UniquePipeline> {

  const auto vertex_module_info = vk::ShaderModuleCreateInfo{}
                                      .setFlags(vk::ShaderModuleCreateFlags())
                                      .setCode(info.vertex_spirv);

  const auto fragment_module_info = vk::ShaderModuleCreateInfo{}
                                        .setFlags(vk::ShaderModuleCreateFlags())
                                        .setCode(info.fragment_spirv);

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

  const auto viewport_state_info =
      vk::PipelineViewportStateCreateInfo{}
          .setFlags(vk::PipelineViewportStateCreateFlags())
          .setViewportCount(1)
          .setScissorCount(1);

  const auto rasterization_state_info =
      vk::PipelineRasterizationStateCreateInfo{}
          .setFlags(vk::PipelineRasterizationStateCreateFlags())
          .setDepthClampEnable(false)
          .setRasterizerDiscardEnable(false)
          .setPolygonMode(vk::PolygonMode::eFill)
          .setCullMode(info.cull_mode_flags)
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

  auto color_blend_state_info =
      vk::PipelineColorBlendStateCreateInfo{}
          .setFlags(vk::PipelineColorBlendStateCreateFlags())
          .setLogicOpEnable(false)
          .setLogicOp(vk::LogicOp::eNoOp)
          .setAttachments(info.blend)
          .setBlendConstants({1.0f, 1.0f, 1.0f, 1.0f});

  auto depth_stencil_state_info = vk::PipelineDepthStencilStateCreateInfo{}
                                      .setDepthTestEnable(true)
                                      .setDepthWriteEnable(info.depth_write)
                                      .setDepthCompareOp(vk::CompareOp::eLess)
                                      .setDepthBoundsTestEnable(false)
                                      .setMinDepthBounds(0.0f)
                                      .setMaxDepthBounds(1.0f)
                                      .setStencilTestEnable(false);

  auto pipeline_info = vk::GraphicsPipelineCreateInfo{}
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
                           .setLayout(info.pipeline_layout)
                           .setRenderPass(info.renderpass);

  auto result = ContextImpl::device().createGraphicsPipelineUnique(
      nullptr, pipeline_info);

  if (result.result != vk::Result::eSuccess) {
    return std::nullopt;
  }

  return std::move(result.value);
}

} // namespace bubble
