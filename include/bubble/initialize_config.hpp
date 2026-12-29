#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace bubble {

enum class LogType { info, warn, error };
using LogCallback = void (*)(LogType, std::string_view);

enum class PresentationMode { VSync, Uncapped, LowLatency };

enum class WindowMode { Static, Resizeable };

template <typename T, T Init, typename Tag> struct Extent {
  T width{Init};
  T height{Init};
};

using InitializeExtent = Extent<std::int32_t, 0, struct InitializeExtentTag>;

struct InitializeConfig {
  InitializeExtent extent{480, 320};
  std::string name{"bubble"};

  struct {
    std::optional<LogCallback> log_callback;
    bool graphics_validation{false};
    WindowMode window_size_mode{WindowMode::Resizeable};
    PresentationMode presentation_mode{PresentationMode::VSync};
    bool gamecontroller_support{true};
    std::uint32_t fixed_update_rate{60};
    std::uint32_t fixed_update_max_steps{8};
    double fixed_update_max_safe_deltatime{0.25};
  } options;
};

} // namespace bubble
