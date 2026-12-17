// Dresses an English man from the game's models and lets him stand, walk or run.
#pragma once
#include <array>

#include "base/check.hpp"
#include "base/file.hpp"

class Hero {
 public:
  Hero(iso_engine* engine, const std::filesystem::path& folder) : engine_(engine), folder_(folder) {
    const iso_model human = load("human", 0);
    const iso_model cote = load("cote", human);
    check(iso_actor_create(engine, human, &actor_));
    const std::array<float, 3> plain{1, 1, 1}, skin{0.5f, 0.29f, 0.19f}, hair{0.113f, 0.061f, 0.033f};
    for (const char* name : {"head", "neck", "hands", "arms"}) add(human, name, skin, ISO_MATERIAL_SKIN);
    add(human, "eyes", plain, ISO_MATERIAL_PLAIN);
    add(load("hose", human), nullptr, {1.5f, 1.5f, 1.5f}, ISO_MATERIAL_CLOTH);
    iso_actor_part& coat = add(cote, "cote", {1.12f, 1.06f, 1.04f}, ISO_MATERIAL_CLOTH);
    coat.drape_pin = 0.99f;
    coat.drape_edge = 0.65f;
    add(load("belt", human), nullptr, {1.2f, 1.2f, 1.2f}, ISO_MATERIAL_LEATHER);
    add(load("boots", human), nullptr, {1.25f, 1.25f, 1.25f}, ISO_MATERIAL_LEATHER);
    for (const char* name : {"brows", "hair-cropped", "beard-short"})
      add(load(name, human), nullptr, hair, ISO_MATERIAL_PLAIN).hair = 1;
    check(iso_actor_dress(engine, actor_, parts_.data(), uint32_t(parts_.size())));
  }

  void stand(const double (&place)[3], float heading, const char* clip, float phase) {
    const iso_layer layer{clip, phase, 1};
    check(iso_actor_move(engine_, actor_, place, heading, &layer, 1));
  }

 private:
  using File = game::File;
  static void check(iso_result result) { game::check(result); }
  iso_model load(const std::string& name, iso_model skeleton) {
    const auto path = folder_ / (name + ".glb");
    const size_t bytes = std::filesystem::file_size(path);
    iso_model model = 0;
    check(iso_model_load(engine_, File(path).take<char>(bytes), bytes, skeleton, &model));
    return model;
  }
  iso_actor_part& add(iso_model model, const char* mesh, std::array<float, 3> tint, iso_material material) {
    iso_actor_part& part = parts_.emplace_back();
    part.model = model;
    part.mesh = mesh;
    part.material = material;
    std::copy(tint.begin(), tint.end(), part.tint);
    return part;
  }

  iso_engine* engine_;
  std::filesystem::path folder_;
  iso_actor actor_ = 0;
  std::vector<iso_actor_part> parts_;
};
