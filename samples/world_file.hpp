// Reads the files that tools/export.mjs writes, and hands them to the engine.
#pragma once
#include <iso/iso.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

inline void check(iso_result result) {
  if (result != ISO_OK) throw std::runtime_error(iso_last_error());
}

// Walks through a file that lies in memory as a whole.
class File {
 public:
  explicit File(const std::filesystem::path& path) : bytes_(std::filesystem::file_size(path)) {
    std::ifstream(path, std::ios::binary).read(bytes_.data(), std::streamsize(bytes_.size()));
  }
  template <typename T>
  const T* take(size_t count) {
    const char* start = bytes_.data() + at_;
    at_ += count * sizeof(T);
    if (at_ > bytes_.size()) throw std::runtime_error("A file is shorter than it says");
    return reinterpret_cast<const T*>(start);
  }
  template <typename T = uint32_t>
  T next() { return *take<T>(1); }
  std::string text() {
    const uint32_t length = next();
    return {take<char>((length + 3) / 4 * 4), length};
  }

 private:
  std::vector<char> bytes_;
  size_t at_ = 0;
};

class WorldFile {
 public:
  WorldFile(std::filesystem::path folder, const std::string& place)
      : folder_(std::move(folder)), land_(folder_ / "land" / (place + ".bin")) {}

  void createWorld(iso_engine* engine) {
    std::vector<File> files;
    std::vector<iso_soil> soils;
    for (int i = 0; i < ISO_SOILS; i++) files.emplace_back(folder_ / "soils" / (std::to_string(i) + ".bin"));
    for (File& file : files) {
      const uint32_t size = file.next();
      const auto* albedo = file.take<uint8_t>(size_t(size) * size * 4);
      soils.push_back({{albedo, size, size, 0}, {file.take<uint8_t>(size_t(size) * size * 4), size, size, 0}});
    }
    iso_world_desc world = ISO_INIT(iso_world_desc);
    world.soils = soils.data();
    world.soil_count = uint32_t(soils.size());
    const float absorption[] = {1.25f, 0.46f, 0.5f}, tint[] = {0.0022f, 0.0105f, 0.0125f};
    std::memcpy(world.absorption, absorption, sizeof absorption);
    std::memcpy(world.tint, tint, sizeof tint);
    world.reflectivity = 2.2f;
    world.ripple = 0.105f;
    check(iso_world_create(engine, &world));
  }

  void addSpecies(iso_engine* engine) {
    const uint32_t count = land_.next();
    for (uint32_t i = 0; i < count; i++) {
      const std::string name = land_.text();
      iso_species_desc desc = ISO_INIT(iso_species_desc);
      desc.name = name.c_str();
      desc.flags = land_.next();
      desc.close_density = float(land_.next());
      File file(folder_ / "species" / (name + ".bin"));
      std::vector<iso_part> parts(file.next());
      for (iso_part& part : parts) {
        part.leaf = file.next();
        part.vertex_count = file.next();
        part.index_count = file.next();
        part.positions = file.take<float>(part.vertex_count * 3);
        part.normals = file.take<float>(part.vertex_count * 3);
        part.uvs = file.take<float>(part.vertex_count * 2);
        part.colours = file.take<float>(part.vertex_count * 3);
        part.indices = file.take<uint32_t>(part.index_count);
        for (iso_image* image : {&part.albedo, &part.normal, &part.orm}) *image = imageIn(file);
      }
      desc.parts = parts.data();
      desc.part_count = uint32_t(parts.size());
      check(iso_species_add(engine, &desc, &species_.emplace_back()));
    }
  }

  // Whether every species is ready to be planted.
  bool isGrown(iso_engine* engine) const {
    for (const iso_species species : species_) {
      const iso_result result = iso_species_state(engine, species);
      if (result == ISO_ERROR_NOT_READY) return false;
      check(result);
    }
    return true;
  }

  void showLand(iso_engine* engine) {
    const int i0 = land_.next<int>(), j0 = land_.next<int>(), count = land_.next<int>();
    struct Chunk {
      std::vector<iso_plant> plants;
      const float* heights;
      const uint8_t* soil;
    };
    std::map<std::pair<int, int>, Chunk> all;
    for (int k = 0; k < count; k++) {
      const int i = land_.next<int>(), j = land_.next<int>(), plants = land_.next<int>();
      Chunk& chunk = all[{i, j}];
      const auto* first = land_.take<iso_plant>(size_t(plants));
      chunk.plants.assign(first, first + plants);
      for (iso_plant& plant : chunk.plants) plant.species = species_.at(plant.species - 1);
      chunk.heights = land_.take<float>(ISO_CHUNK_TEXELS * ISO_CHUNK_TEXELS * 2);
      chunk.soil = land_.take<uint8_t>(ISO_CHUNK_TEXELS * ISO_CHUNK_TEXELS * 8);
    }
    std::vector<iso_chunk> chunks;
    std::vector<std::vector<iso_plant>> around(ISO_WINDOW_CHUNKS * ISO_WINDOW_CHUNKS);
    for (int j = j0; j < j0 + ISO_WINDOW_CHUNKS; j++)
      for (int i = i0; i < i0 + ISO_WINDOW_CHUNKS; i++) {
        auto& neighbours = around[chunks.size()];
        for (int dj = -1; dj <= 1; dj++)
          for (int di = -1; di <= 1; di++)
            if (di || dj) neighbours.append_range(all.at({i + di, j + dj}).plants);
        const Chunk& chunk = all.at({i, j});
        chunks.push_back({i, j, chunk.heights, chunk.soil, chunk.plants.data(), uint32_t(chunk.plants.size()),
                          neighbours.data(), uint32_t(neighbours.size())});
      }
    check(iso_window_show(engine, i0, j0, chunks.data(), uint32_t(chunks.size())));
  }

 private:
  static iso_image imageIn(File& file) {
    iso_image image{};
    image.width = file.next();
    image.height = file.next();
    const uint32_t levels = file.next();
    if (!levels) return image;
    image.levels = levels - 1;
    size_t bytes = 0;
    for (uint32_t level = 0; level < levels; level++)
      bytes += size_t(std::max(1u, image.width >> level)) * std::max(1u, image.height >> level) * 4;
    image.texels = file.take<uint8_t>(bytes);
    return image;
  }

  std::filesystem::path folder_;
  File land_;
  std::vector<iso_species> species_;
};
