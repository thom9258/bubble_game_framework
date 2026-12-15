#pragma once

#include <cstdint>

namespace bubble {

struct Color {
  std::uint8_t r{255};
  std::uint8_t g{255};
  std::uint8_t b{255};
  std::uint8_t a{255};
};

namespace color {
// basics
inline constexpr const auto red = Color{255, 0, 0, 255};
inline constexpr const auto green = Color{0, 255, 0, 255};
inline constexpr const auto blue = Color{0, 0, 255, 255};
inline constexpr const auto yellow = Color{255, 255, 0, 255};
inline constexpr const auto cyan = Color{0, 255, 255, 255};
inline constexpr const auto magenta = Color{255, 0, 255, 255};
inline constexpr const auto orange = Color{255, 128, 0, 255};
inline constexpr const auto purple = Color{128, 0, 160, 255};
inline constexpr const auto brown = Color{120, 80, 40, 255};
inline constexpr const auto black = Color{0, 0, 0, 255};
inline constexpr const auto dark_grey = Color{64, 64, 64, 255};
inline constexpr const auto grey = Color{128, 128, 128, 255};
inline constexpr const auto light_grey = Color{192, 192, 192, 255};
inline constexpr const auto white = Color{255, 255, 255, 255};
inline constexpr const auto transparent = Color{0, 0, 0, 0};
inline constexpr const auto ugly_pink = Color{254, 1, 177, 255};
inline constexpr const auto pleasant_blue = Color{56, 147, 193, 255};

// lighting
inline constexpr const auto sun = Color{255, 244, 214, 255};   // midday sun
inline constexpr const auto sunset = Color{255, 160, 90, 255}; // low golden sun
inline constexpr const auto moon = Color{170, 190, 230, 255};  // cool moonlight
inline constexpr const auto sky = Color{150, 175, 210, 255};   // hemisphere sky
inline constexpr const auto ground =
    Color{70, 64, 58, 255}; // hemisphere ground
inline constexpr const auto warm_light =
    Color{255, 197, 143, 255}; // incandescent bulb
inline constexpr const auto cool_light =
    Color{200, 220, 255, 255}; // fluorescent / overcast
inline constexpr const auto fire = Color{255, 130, 40, 255}; // torch / campfire

// atmosphere
inline constexpr const auto haze =
    Color{175, 185, 200, 255}; // daytime fog / clear colour
inline constexpr const auto night_sky =
    Color{12, 16, 32, 255}; // night clear colour
} // namespace color

} // namespace bubble
