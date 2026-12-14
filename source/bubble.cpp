#include <bubble/bubble.hpp>

#include "context.hpp"
#include "input.hpp"
#include "renderer.hpp"
#include "resources.hpp"

namespace bubble {

auto initialize(const InitializeConfig &config) -> bool {
  if (!ContextImpl::initialize(config)) {
    return false;
  }
  if (!RendererImpl::initialize(config)) {
    ContextImpl::destroy();
    return false;
  }
  if (!InputImpl::initialize(config)) {
    RendererImpl::destroy();
    ContextImpl::destroy();
    return false;
  }
  if (!ResourcesImpl::initialize(config)) {
    InputImpl::destroy();
    RendererImpl::destroy();
    ContextImpl::destroy();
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

auto deltatime() -> double { return RendererImpl::instance().deltatime; }

auto end_frame() -> void { RendererImpl::end_frame(); }

auto destroy() -> void {
  ResourcesImpl::destroy();
  InputImpl::destroy();
  RendererImpl::destroy();
  ContextImpl::destroy();
}

} // namespace bubble
