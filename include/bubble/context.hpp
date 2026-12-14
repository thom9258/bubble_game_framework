#pragma once

#include <filesystem>
#include <optional>
#include <vector>

namespace bubble {

enum class GPUMemoryUsageType { CPU, GPU };

struct GPUMemoryUsage {
  GPUMemoryUsageType type{GPUMemoryUsageType::CPU};
  std::size_t usage{0};
  std::size_t budget{0};
  std::size_t total{0};
};

class Context {
public:
  [[nodiscard]]
  static auto program_path() -> std::optional<std::filesystem::path>;

  [[nodiscard]]
  static auto memory_usage() -> std::vector<GPUMemoryUsage>;

private:
  Context() = delete;
};

} // namespace bubble
