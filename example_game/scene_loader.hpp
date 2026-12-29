#pragma once

#include <bubble/model.hpp>

#include <expected>
#include <filesystem>

namespace scene_loader {

struct Entity {
  std::string name;
  bubble::Model model;
  std::optional<bubble::Animator> animator;
};

struct Scene {
  std::vector<Entity> entities;
};

auto load(std::filesystem::path path) -> std::expected<Scene, std::string>;

} // namespace scene_loader
