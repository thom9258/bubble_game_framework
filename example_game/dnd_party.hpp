#pragma once

#include <bubble/bubble.hpp>
#include <bubble/input.hpp>
#include <bubble/model.hpp>
#include <bubble/renderer.hpp>

#include <format>

struct DnDPartyScene {
  constexpr void init() {
    auto loaded_road_travel =
        bubble::load_model("/home/th/Assets/DnD_party/knight_idle.glb");
    if (!loaded_road_travel) {
      throw std::runtime_error(std::format("road_travel load error: '{}'",
                                           loaded_road_travel.error()));
    }

    dioramas.emplace_back();
    dioramas.back().model = std::move(loaded_road_travel.value());
    dioramas.back().animator = bubble::Animator(dioramas.back().model);
    dioramas.back().animator.play("loop");
  }

  constexpr void update(double deltatime) {

    auto fog = bubble::Fog{};
    fog.color = bubble::color::black;
    fog.start = 2.0f;
    fog.end = 20.0f;
    fog.max_density = 0.9f;
    bubble::Renderer::set_default_fog(fog);

    bubble::Renderer::set_clearcolor(clearcolor);

    if (bubble::Input::pressed(bubble::Key::N) ||
        bubble::Input::pressed(bubble::GamepadButton::East)) {
      current_diorama++;
      if (current_diorama >= dioramas.size()) {
        current_diorama = 0;
      }
    }

    const auto transform =
        glm::scale(glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 0.0f)),
                   glm::vec3(1.0f));

    dioramas[current_diorama].animator.update(static_cast<float>(deltatime));

    bubble::Renderer::draw_light(hemisphere_light);

    bubble::draw_model(dioramas[current_diorama].model, transform,
                       dioramas[current_diorama].animator);
    bubble::draw_model_lights(dioramas[current_diorama].model, transform);
  }

  constexpr void destroy() {}

  bubble::Color clearcolor{bubble::color::pleasant_blue};

  bubble::DirectionalLight directional_light{};
  bubble::HemisphereLight hemisphere_light{};
  struct Diorama {
    bubble::Model model;
    bubble::Animator animator;
  };

  std::vector<Diorama> dioramas;
  std::size_t current_diorama{0};
};
