#include "texture.hpp"
#include "context.hpp"

#include <bubble/resources.hpp>
#include <vulkan/vulkan_enums.hpp>
#include <vulkan/vulkan_structs.hpp>

namespace bubble {

namespace {

auto to_vk_filter(TextureFilter f) -> vk::Filter {
  switch (f) {
  case TextureFilter::Linear:
    return vk::Filter::eLinear;
  case TextureFilter::Nearest:
    return vk::Filter::eNearest;
  }

  std::unreachable();
}

auto to_vk_address_mode(TextureAddressMode a) -> vk::SamplerAddressMode {
  switch (a) {
  case TextureAddressMode::ClampToEdge:
    return vk::SamplerAddressMode::eClampToEdge;
  case TextureAddressMode::Repeat:
    return vk::SamplerAddressMode::eRepeat;
  }

  std::unreachable();
}

} // namespace

Texture::Texture(vk::Extent2D extent, vk::ImageUsageFlags usage,
                 vk::Format format, vk::ImageAspectFlags aspect,
                 TextureOptions options) {
  const auto imageCreateInfo =
      vk::ImageCreateInfo{}
          .setImageType(vk::ImageType::e2D)
          .setFormat(format)
          .setExtent(vk::Extent3D(extent, 1))
          .setMipLevels(1)
          .setArrayLayers(1)
          .setTiling(vk::ImageTiling::eOptimal)
          .setUsage(usage)
          .setInitialLayout(vk::ImageLayout::eUndefined)
          .setSharingMode(vk::SharingMode::eExclusive)
          .setSamples(vk::SampleCountFlagBits::e1);

  _image = ContextImpl::instance().device().createImageUnique(imageCreateInfo);

  vk::PhysicalDeviceMemoryProperties memProperties =
      ContextImpl::instance().physical_device().getMemoryProperties();

  vk::MemoryRequirements memRequirements =
      ContextImpl::instance().device().getImageMemoryRequirements(_image.get());

  const auto memoryTypeIndex = ContextImpl::find_memory_type(
      memProperties, memRequirements.memoryTypeBits,
      vk::MemoryPropertyFlagBits::eDeviceLocal);

  auto allocInfo = vk::MemoryAllocateInfo{}
                       .setAllocationSize(memRequirements.size)
                       .setMemoryTypeIndex(memoryTypeIndex);
  _memory =
      ContextImpl::instance().device().allocateMemoryUnique(allocInfo, nullptr);

  ContextImpl::instance().device().bindImageMemory(_image.get(), _memory.get(),
                                                   0);

  auto subresourceRange = vk::ImageSubresourceRange{}
                              .setAspectMask(aspect)
                              .setBaseMipLevel(0)
                              .setLevelCount(1)
                              .setBaseArrayLayer(0)
                              .setLayerCount(1);

  auto componentMapping = vk::ComponentMapping{}
                              .setR(vk::ComponentSwizzle::eIdentity)
                              .setG(vk::ComponentSwizzle::eIdentity)
                              .setB(vk::ComponentSwizzle::eIdentity)
                              .setA(vk::ComponentSwizzle::eIdentity);

  auto imageViewCreateInfo = vk::ImageViewCreateInfo{}
                                 .setSubresourceRange(subresourceRange)
                                 .setViewType(vk::ImageViewType::e2D)
                                 .setFormat(format)
                                 .setComponents(componentMapping)
                                 .setImage(_image.get());

  _view = ContextImpl::instance().device().createImageViewUnique(
      imageViewCreateInfo);

  const auto features = ContextImpl::physical_device().getFeatures();
  const auto properties = ContextImpl::physical_device().getProperties();

  const auto enable_anisotropy =
      features.samplerAnisotropy && options.max_anisotrophy > 1.0f;

  const auto max_anisotropy =
      std::min(options.max_anisotrophy, properties.limits.maxSamplerAnisotropy);

  const auto filter = to_vk_filter(options.filter);
  const auto address_mode = to_vk_address_mode(options.address_mode);
  const auto sampler_info =
      vk::SamplerCreateInfo{}
          .setMagFilter(filter)
          .setMinFilter(filter)
          .setAddressModeU(address_mode)
          .setAddressModeV(address_mode)
          .setAddressModeW(address_mode)
          .setAnisotropyEnable(enable_anisotropy)
          .setMaxAnisotropy(max_anisotropy)
          .setBorderColor(vk::BorderColor::eIntOpaqueBlack)
          .setUnnormalizedCoordinates(false)
          .setCompareEnable(false)
          .setCompareOp(vk::CompareOp::eAlways)
          .setMipmapMode(vk::SamplerMipmapMode::eNearest)
          .setMipLodBias(0.0f)
          .setMinLod(0.0f)
          .setMaxLod(0.0f);

  _sampler = ContextImpl::device().createSamplerUnique(sampler_info);
}

auto Texture::memory() -> vk::DeviceMemory { return _memory.get(); }

auto Texture::view() -> vk::ImageView { return _view.get(); }

auto Texture::image() -> vk::Image { return _image.get(); }

auto Texture::sampler() -> vk::Sampler { return _sampler.get(); }

} // namespace bubble
