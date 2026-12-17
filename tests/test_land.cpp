// Plants the land anew and compares it with the files that the JavaScript version wrote.
#include <chrono>
#include <cstdio>

#include "land/planter.hpp"
#include "world_file.hpp"

using namespace game;

static int compare(const std::filesystem::path& path) {
  File file(path);
  std::vector<std::string> names;
  for (uint32_t count = file.next(); count > 0; count--) {
    names.push_back(file.text());
    file.take<uint32_t>(2);
  }
  file.take<int>(2);
  const int count = file.next<int>();
  struct Expected {
    Place2 chunk;
    const iso_plant* plants;
    int plant_count;
    const float* heights;
    const uint8_t* soil;
  };
  std::vector<Expected> all;
  std::vector<Place2> chunks;
  constexpr size_t texels = ISO_CHUNK_TEXELS * ISO_CHUNK_TEXELS;
  for (int k = 0; k < count; k++) {
    const int i = file.next<int>(), j = file.next<int>(), plants = file.next<int>();
    chunks.push_back({i, j});
    const auto* first = file.take<iso_plant>(size_t(plants));
    const auto* heights = file.take<float>(texels * 2);
    all.push_back({{i, j}, first, plants, heights, file.take<uint8_t>(texels * 8)});
  }
  Planter planter;
  const auto start = std::chrono::steady_clock::now();
  planter.grow(chunks);
  const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

  double worst_height = 0, worst_place = 0;
  int worst_soil = 0, wrong = 0, total = 0;
  for (const Expected& expected : all) {
    const Planted& planted = planter.at(expected.chunk);
    total += expected.plant_count;
    if (int(planted.plants.size()) != expected.plant_count) {
      std::printf("chunk %d %d has %zu plants instead of %d\n", expected.chunk.first, expected.chunk.second,
                  planted.plants.size(), expected.plant_count);
      wrong++;
      continue;
    }
    for (int n = 0; n < expected.plant_count; n++) {
      const iso_plant& a = expected.plants[n];
      const Plant& b = planted.plants[size_t(n)];
      if (names[a.species - 1] != all_species[b.species].name || int(a.heading) != b.heading) wrong++;
      worst_place = std::max({worst_place, std::abs(a.x - b.x), std::abs(a.y - b.y), std::abs(a.z - b.z),
                              std::abs(a.scale - b.scale), std::abs(a.tint - b.tint)});
    }
    std::vector<float> heights;
    std::vector<uint8_t> soil;
    planted.patch->paint(heights, soil);
    for (size_t n = 0; n < heights.size(); n++)
      worst_height = std::max(worst_height, double(std::abs(heights[n] - expected.heights[n])));
    for (size_t n = 0; n < soil.size(); n++) worst_soil = std::max(worst_soil, std::abs(int(soil[n]) - expected.soil[n]));
  }
  std::printf("%s: %d plants in %d chunks, %d wrong, off by at most %.2g m, ground by %.2g m, soil by %d of 255, %.0f ms\n",
              path.filename().string().c_str(), total, count, wrong, worst_place, worst_height, worst_soil, seconds * 1000);
  // A few millimetres are allowed: browsers round lengths in their own way, so that a curve of a road may be
  // made of one piece more.
  return wrong + (worst_place > 0.01) + (worst_height > 0.005) + (worst_soil > 3);
}

int main() {
  int bad = 0;
  const auto folder = std::filesystem::path(__FILE__).parent_path().parent_path() / "cache" / "land";
  for (const auto& entry : std::filesystem::directory_iterator(folder)) bad += compare(entry.path());
  return bad != 0;
}
