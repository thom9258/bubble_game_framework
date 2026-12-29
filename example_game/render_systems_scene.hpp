#pragma once

#include <bubble/bubble.hpp>
#include <bubble/input.hpp>
#include <bubble/model.hpp>
#include <bubble/renderer.hpp>

#include <format>

struct RenderSystemsScene {
  constexpr void init() {
    auto loaded_fox = bubble::load_model(
        "/home/th/Assets/glTF-Sample-Models/2.0/Fox/glTF-Binary/Fox.glb");
    if (!loaded_fox) {
      throw std::runtime_error(
          std::format("Fox load error: '{}'", loaded_fox.error()));
    }

    fox = std::move(loaded_fox.value());
    fox_animator = bubble::Animator(fox);
    fox_animator.play(fox_animations[current_fox_animation]);

    auto loaded_lamp = bubble::load_model(
        "/home/th/Assets/glTF-Sample-Models/2.0/LightsPunctualLamp/glTF-Binary/"
        "LightsPunctualLamp.glb");
    if (!loaded_lamp) {
      throw std::runtime_error(
          std::format("lamp load error: '{}'", loaded_lamp.error()));
    }

    lamp = std::move(loaded_lamp.value());

    auto tree_scene = bubble::load_gltf_scene(
        "/home/th/Assets/tree_pack_1.1/models/tree07.glb");
    if (!tree_scene) {
      throw std::runtime_error(
          std::format("tree load error: '{}'", tree_scene.error()));
    }

    auto tree_bitmap = bubble::load_bitmap(
        "/home/th/Assets/tree_pack_1.1/textures/tree07.png");
    if (!tree_bitmap) {
      throw std::runtime_error(
          std::format("Tree bitmap load error: '{}'", tree_bitmap.error()));
    }

    tree_scene->bitmaps.push_back(std::move(*tree_bitmap));
    const auto tree_bitmap_index = tree_scene->bitmaps.size() - 1;
    for (auto &mat : tree_scene->materials) {
      mat.diffuse = tree_bitmap_index;
      mat.alpha_mode = bubble::GltfAlphaMode::Mask;
      mat.is_double_sided = true;
    }

    auto tree_model = bubble::create_model_tree(*tree_scene);

    if (!tree_model) {

      throw std::runtime_error(
          std::format("Tree load error: '{}'", tree_model.error()));
    }

    tree = bubble::Model{std::move(*tree_scene), std::move(*tree_model)};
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
      current_fox_animation++;
      if (current_fox_animation >= fox_animations.size()) {
        current_fox_animation = 0;
      }

      fox_animator.play(fox_animations[current_fox_animation]);
    }

    const auto fox_transform = glm::scale(
        glm::translate(glm::mat4(1.0f), glm::vec3(-1.0f, 0.0f, 0.0f)),
        glm::vec3(0.02f));

    fox_animator.update(static_cast<float>(deltatime));

    bubble::draw_model(fox, fox_transform, fox_animator);

    const auto lamp_transform =
        glm::translate(glm::mat4(1.0f), glm::vec3(-2.5f, 0.0f, 0.0f));
    bubble::draw_model(lamp, lamp_transform);
    bubble::draw_model_lights(lamp, lamp_transform, 0.05f);

    const auto tree_transform =
        glm::scale(glm::translate(glm::mat4(1.0f), glm::vec3(2.0f, 0.0f, 0.0f)),
                   glm::vec3(0.003f));

    bubble::draw_model(tree, tree_transform);

    bubble::Renderer::draw_light(directional_light);
    bubble::Renderer::draw_light(hemisphere_light);

    bubble::Renderer::draw_flatcolor(
        glm::scale(glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.5f, 0.0f)),
                   glm::vec3(0.5f)),
        bubble::Assets::default_mesh(), bubble::color::ugly_pink);

    bubble::Renderer::draw_textured(
        glm::scale(glm::translate(glm::mat4(1.0f), glm::vec3(1.0f, 0.5f, 0.0f)),
                   glm::vec3(0.5f)),
        bubble::Assets::default_mesh(), bubble::Assets::default_texture());
  }

  constexpr void destroy() {}

  bubble::Color clearcolor{bubble::color::pleasant_blue};

  bubble::DirectionalLight directional_light{};
  bubble::HemisphereLight hemisphere_light{};

  bubble::Model fox;
  bubble::Animator fox_animator;
  const std::vector<const char *> fox_animations{"Survey", "Walk", "Run"};
  std::size_t current_fox_animation{0};

  bubble::Model lamp;
  bubble::Model tree;
};
