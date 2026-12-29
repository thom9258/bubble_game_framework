#pragma once

#include "initialize_config.hpp"

#include <functional>

namespace bubble {

using WindowExtent = Extent<std::int32_t, 0, struct WindowExtentTag>;
using NewWindowExtent = Extent<std::int32_t, 0, struct NewWindowExtentTag>;
using FixedUpdateFn = std::function<void(double fixed_update_deltatime)>;

[[nodiscard]]
auto initialize(const InitializeConfig &config) -> bool;

auto begin_frame() -> void;

auto requested_close() -> bool;

auto window_resized() -> std::optional<NewWindowExtent>;

auto window_size() -> WindowExtent;

auto window_hidden() -> bool;

auto deltatime() -> double;

auto fixed_update_alpha() -> double;

auto fixed_update_evaluate(const FixedUpdateFn &fixed_update) -> void;

auto end_frame() -> void;

auto destroy() -> void;

} // namespace bubble
