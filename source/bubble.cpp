#include <bubble/bubble.hpp>

#include "context.hpp"
#include "input.hpp"
#include "renderer.hpp"
#include "assets.hpp"

#include <algorithm>

namespace bubble {

auto initialize(const InitializeConfig &config) -> bool {
  if (!ContextImpl::initialize(config)) {
    return false;
  }
  if (!AssetsImpl::initialize(config)) {
    destroy();
    return false;
  }
  if (!RendererImpl::initialize(config)) {
    destroy();
    return false;
  }
  if (!InputImpl::initialize(config)) {
    destroy();
    return false;
  }

  return true;
}

auto begin_frame() -> void {
  ContextImpl::begin_frame();
  RendererImpl::begin_frame();
  InputImpl::begin_frame();
}

auto requested_close() -> bool {
  return ContextImpl::instance().requested_close;
}

auto window_resized() -> std::optional<NewWindowExtent> {
  return ContextImpl::instance().resized;
}

auto window_size() -> WindowExtent {
  return WindowExtent{
      static_cast<std::int32_t>(ContextImpl::instance().window_extent.width),
      static_cast<std::int32_t>(ContextImpl::instance().window_extent.height)};
}

auto window_hidden() -> bool {
  const auto flags = SDL_GetWindowFlags(ContextImpl::instance().window.get());
  return (flags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) != 0;
}

auto deltatime() -> double { return RendererImpl::instance().deltatime; }

auto fixed_update_alpha() -> double {
  return RendererImpl::instance().fixed_update_accumulated_time /
         RendererImpl::instance().fixed_update_deltatime;
}

auto fixed_update_evaluate(const FixedUpdateFn &fixed_update) -> void {
  auto &renderer = RendererImpl::instance();
  const auto max_safe_deltatime = renderer.fixed_update_max_safe_deltatime;
  const auto safe_deltatime = std::min(max_safe_deltatime, deltatime());
  renderer.fixed_update_accumulated_time += safe_deltatime;
  auto iterations = std::size_t{0};
  const auto should_call_fixed_update = [&]() -> bool {
    const auto has_enough_time = renderer.fixed_update_accumulated_time >=
                                 renderer.fixed_update_deltatime;

    const auto has_iterations_left =
        iterations < renderer.fixed_update_max_steps;
    return has_enough_time && has_iterations_left;
  };

  while (should_call_fixed_update()) {
    renderer.fixed_update_accumulated_time -= renderer.fixed_update_deltatime;
    fixed_update(renderer.fixed_update_deltatime);
    iterations++;
  }

  if (iterations <= renderer.fixed_update_max_steps) {
    renderer.fixed_update_accumulated_time =
        std::fmod(renderer.fixed_update_accumulated_time,
                  renderer.fixed_update_deltatime);
  }
}

auto end_frame() -> void { RendererImpl::end_frame(); }

auto destroy() -> void {
  InputImpl::destroy();
  RendererImpl::destroy();
  AssetsImpl::destroy();
  ContextImpl::destroy();
}

} // namespace bubble
