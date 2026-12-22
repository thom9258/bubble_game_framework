#pragma once

#include "context.hpp"
#include <bubble/resources.hpp>

namespace bubble {

class Texture {
public:
  Texture(vk::Extent2D extent, vk::ImageUsageFlags usage, vk::Format format,
          vk::ImageAspectFlags aspect, TextureOptions options = {});

  auto memory() -> vk::DeviceMemory;

  auto view() -> vk::ImageView;

  auto image() -> vk::Image;

  auto sampler() -> vk::Sampler;

private:
  vk::UniqueImage _image;
  vk::UniqueImageView _view;
  vk::UniqueDeviceMemory _memory;
  vk::UniqueSampler _sampler;
};

} // namespace bubble
