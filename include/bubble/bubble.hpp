#pragma once

#include "initialize_config.hpp"

#include <functional>

namespace bubble {

[[nodiscard]]
auto initialize(const InitializeConfig &config) -> bool;

auto begin_frame() -> void;

auto requested_close() -> bool;

auto deltatime() -> double;

auto fixed_update_alpha() -> double;

using FixedUpdateFn = std::function<void(double fixed_update_deltatime)>;

auto fixed_update_evaluate(const FixedUpdateFn& fixed_update) -> void;

auto end_frame() -> void;

auto destroy() -> void;

} // namespace bubble
