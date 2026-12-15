#pragma once

#include <bubble/color.hpp>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace bubble {

class Bitmap {
public:
  Bitmap(std::uint32_t width, std::uint32_t height);
  Bitmap(std::uint32_t width, std::uint32_t height, Color color);

  auto width() const -> std::uint32_t;
  auto height() const -> std::uint32_t;
  auto at(std::uint32_t x, std::uint32_t y) -> Color *;
  auto pixels() -> Color *;
  auto memory_size() const -> std::size_t;

private:
  std::uint32_t _width{0};
  std::uint32_t _height{0};
  std::vector<Color> _pixels;
};

auto load_bitmap(std::filesystem::path path)
    -> std::expected<Bitmap, std::string>;

} // namespace bubble
