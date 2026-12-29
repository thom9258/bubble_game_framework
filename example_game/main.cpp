#include "bubble/initialize_config.hpp"
#include <bubble/animation.hpp>
#include <bubble/bitmap.hpp>
#include <bubble/bubble.hpp>
#include <bubble/context.hpp>
#include <bubble/input.hpp>
#include <bubble/model.hpp>
#include <bubble/renderer.hpp>
#include <bubble/assets.hpp>
#include <bubble/timer.hpp>

#include <bubble/internal/glm.hpp>
#include <bubble/internal/imgui.hpp>
#include <bubble/internal/sdl.hpp>

#include "render_systems_scene.hpp"
#include "dnd_party.hpp"

#include <print>
#include <thread>

int main(int argc, char **argv) {
  static_cast<void>(argc);
  static_cast<void>(argv);

  bubble::Timer init_timer;
  init_timer.start();
  auto config = bubble::InitializeConfig{};
  config.extent.height = 600;
  config.extent.width = static_cast<int>(
      static_cast<float>(config.extent.height) * (4.0f / 3.0f));
  config.options.graphics_validation = true;
  config.options.presentation_mode = bubble::PresentationMode::VSync;

  if (!bubble::initialize(config)) {
    return 1;
  }

  auto duration = init_timer.stop();
  if (duration.has_value()) {
    std::println("Initialized '{}' {}x{} in {}s", config.name,
                 config.extent.width, config.extent.height,
                 duration.value().count());
  }

  bubble::Timer scene_init_timer;
  auto render_systems_scene = RenderSystemsScene{};
  render_systems_scene.init();
  auto scene_init_duration = scene_init_timer.stop();
  if (scene_init_duration.has_value()) {
    std::println("Scene Initialized in {}s",
                 scene_init_duration.value().count());
  }

  auto dioramas_scene = DnDPartyScene{};
  dioramas_scene.init();

  auto camera = bubble::Camera(glm::vec3(0.0f, 1.0f, 5.0f),
                               glm::vec3(0.0f, 0.0f, -1.0f));

  auto should_run = true;
  while (should_run) {
    bubble::begin_frame();
    should_run = !bubble::requested_close();

    if (bubble::window_hidden()) {
      bubble::end_frame();
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
      continue;
    }

    bubble::Input::mouse_set_locked(
        bubble::Input::down(bubble::MouseButton::Right));

    if (bubble::Input::mouse_locked()) {
      const auto mouse_delta = bubble::Input::mouse_delta();
      const auto rotation = glm::vec2(static_cast<float>(mouse_delta.dx),
                                      static_cast<float>(mouse_delta.dy));
      const auto mouse_rotate_speed = 0.0013f;
      camera.rotate(rotation * mouse_rotate_speed);
    }

    if (bubble::Input::gamepad_connected()) {
      const auto rotation_x = bubble::Input::axis(bubble::GamepadAxis::RightX);
      const auto rotation_y = bubble::Input::axis(bubble::GamepadAxis::RightY);
      const auto gamepad_rotate_speed = 0.02f;
      camera.rotate(glm::vec2(rotation_x, rotation_y) * gamepad_rotate_speed);
    }

    if (bubble::Input::pressed(bubble::Key::F) ||
        bubble::Input::pressed(bubble::GamepadButton::South)) {
      camera.look_at(glm::vec3(0.0f));
    }

    const auto axis_x = bubble::Input::axis(bubble::Key::D, bubble::Key::A) -
                        bubble::Input::axis(bubble::GamepadAxis::LeftX);
    const auto axis_z = bubble::Input::axis(bubble::Key::S, bubble::Key::W) -
                        bubble::Input::axis(bubble::GamepadAxis::LeftY);
    const auto move_direction = glm::normalize(glm::vec3(axis_x, 0.0f, axis_z));
    if (glm::length(move_direction) > 0.1f) {
      const auto move_speed = 2.0f;
      camera.translate_local(move_direction *
                             static_cast<float>(bubble::deltatime()) *
                             move_speed);
    }

    bubble::Renderer::set_camera(camera);

    dioramas_scene.update(bubble::deltatime());
    //render_systems_scene.update(bubble::deltatime());

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::Begin("Debug", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoSavedSettings);

    if (ImGui::Button("Exit")) {
      should_run = false;
    }

    ImGui::SameLine();
    const float fps = ImGui::GetIO().Framerate;
    ImGui::Text("%.0f FPS (%.2f ms)", fps, 1000.0f / fps);
    ImGui::End();
    bubble::end_frame();
  }

  // if (fox.has_value()) {
  //   bubble::unload_model(*fox);
  // }

  bubble::destroy();
  return 0;
}
