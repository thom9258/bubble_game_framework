#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace bubble {

enum class LogType { info, warn, error };
using LogCallback = void (*)(LogType, std::string_view);

enum class PresentationMode { VSync, Uncapped, LowLatency };

struct InitializeConfig {
  std::int32_t width{480};
  std::int32_t height{320};
  std::string name{"bubble"};

  struct {
    std::optional<LogCallback> log_callback;
    bool graphics_validation{false};
    PresentationMode presentation_mode{PresentationMode::VSync};
    bool gamecontroller_support{true};
    std::uint32_t fixed_update_rate{60};
    std::uint32_t fixed_update_max_steps{8};
    double fixed_update_max_safe_deltatime{0.25};
  } options;
};

} // namespace bubble
