#pragma once

#include "cdefs.h"

#include <cstddef>
#include <cstdint>

namespace bubble {

inline constexpr const auto frames_in_flight =
    std::uint32_t{BUBBLE_FRAMES_IN_FLIGHT};

inline constexpr const auto max_point_lights =
    std::size_t{BUBBLE_MAX_POINTLIGHTS};

inline constexpr const auto max_spot_lights =
    std::size_t{BUBBLE_MAX_SPOTLIGHTS};

inline constexpr const auto max_animation_bones =
    std::size_t{BUBBLE_MAX_ANIMATION_BONES};

inline constexpr const auto max_gpu_textures =
    std::size_t{BUBBLE_MAX_GPU_TEXTURES};

inline constexpr const auto max_gpu_meshes =
    std::size_t{BUBBLE_MAX_GPU_MESHES};

inline constexpr const auto max_gpu_animated_meshes =
    std::size_t{BUBBLE_MAX_GPU_ANIMATED_MESHES};

inline constexpr const auto max_flatcolor_draws =
    std::size_t{BUBBLE_MAX_FLATCOLOR_DRAWS};

inline constexpr const auto max_texture_draws =
    std::size_t{BUBBLE_MAX_TEXTURE_DRAWS};

inline constexpr const auto max_animation_draws =
    std::size_t{BUBBLE_MAX_ANIMATION_DRAWS};

} // namespace bubble
