#include "render/land.hpp"

#include <numeric>

namespace iso {

using namespace gpu;

namespace {

constexpr int window_chunks = int(WINDOW_CHUNKS);
constexpr uint32_t slots = WINDOW_CHUNKS * WINDOW_CHUNKS;
constexpr int chunk_texels = int(CHUNK_TEXELS);
constexpr int side_texels = chunk_texels * window_chunks;
constexpr double tall = 2.2;   // metres of card that can hide a person
constexpr double close_up = 1.4;  // screen pixels per texel of a usual card, from where on finer ones are used

ImageDesc mapOf(VkFormat format, uint32_t layers) {
  return {.format = format, .width = uint32_t(side_texels), .height = uint32_t(side_texels), .layers = layers};
}

double along(const Vec3& axis, double x, double y, double z) {
  return x * axis.x + y * axis.y + z * axis.z;
}

}  // namespace

Land::Land(Device& device, Frames& frames, Jobs& jobs, std::span<Soil> soils, const std::optional<Water>& water)
    : device_(device),
      frames_(frames),
      jobs_(jobs),
      has_water(water.has_value()),
      info(device.buffer(sizeof(World))),
      instances(device.buffer(VkDeviceSize(slots) * MAX_PLANTS * sizeof(Instance))),
      species_table(device.buffer(MAX_SPECIES * sizeof(Species))),
      cells(device.buffer(WINDOW_CELLS * WINDOW_CELLS * sizeof(Cell))),
      brick_parts(device.buffer(VkDeviceSize(slots) * MAX_PARTS * sizeof(BrickPart))),
      heights(device.image(mapOf(VK_FORMAT_R32G32_SFLOAT, 1))),
      soil(device.image(mapOf(VK_FORMAT_R8G8B8A8_UNORM, 2))),
      ground_albedo(upload(soils, &Soil::albedo, VK_FORMAT_R8G8B8A8_SRGB)),
      ground_normal(upload(soils, &Soil::normal, VK_FORMAT_R8G8B8A8_UNORM)),
      bricks(device, frames),
      water_(water.value_or(Water{})),
      all_heights_(size_t(side_texels) * side_texels),
      all_cells_(size_t(WINDOW_CELLS) * WINDOW_CELLS) {
  frames.commands().ready({&heights, &soil});
}

Image Land::upload(std::span<Soil> soils, Picture Soil::*picture, VkFormat format) {
  jobs_.each(soils.size(), [&](size_t i) { completeMips(soils[i].*picture); });
  const Picture& first = soils[0].*picture;
  Image image = device_.image({.format = format,
                               .width = first.width,
                               .height = first.height,
                               .layers = GROUND_LAYERS,
                               .mips = uint32_t(first.smaller.size() + 1)});
  Commands& commands = frames_.commands();
  commands.ready({&image});
  for (uint32_t layer = 0; layer < soils.size(); layer++)
    for (uint32_t mip = 0; mip <= first.smaller.size(); mip++) {
      const Picture& whole = soils[layer].*picture;
      const Picture& level = mip ? whole.smaller[mip - 1] : whole;
      const Region region{.width = level.width, .height = level.height, .layer = layer, .mip = mip};
      frames_.uploads().write(commands, image, region, level.texels.data(), level.texels.size());
    }
  return image;
}

// --- Species ----------------------------------------------------------------

uint32_t Land::reserve(std::string name) {
  if (kinds_.size() == MAX_SPECIES) fail(ISO_ERROR_FULL, "There is no room for more than {} species", MAX_SPECIES);
  kinds_.push_back(std::make_unique<Kind>());
  kinds_.back()->name = std::move(name);
  return uint32_t(kinds_.size() - 1);
}

void Land::adopt(Prepared species) {
  Kind& kind = *kinds_[species.number];
  kind.error = std::move(species.error);
  if (!kind.error.empty()) return;
  kind.follows_ground = species.follows_ground;
  kind.card = std::move(species.card);
  kind.close = std::move(species.close);
  if (species.brick) {
    Brick& brick = *species.brick;
    kind.planted = {true, brick.min, brick.voxel, brick.size, std::move(brick.filled), bricks.add(brick)};
  }
  describe(species.number);
  kind.is_ready = true;
}

void Land::useCardsFor(double pixels_per_metre) {
  const bool is_close = pixels_per_metre > close_up * texels_per_metre;
  if (is_close == is_close_) return;
  is_close_ = is_close;
  for (uint32_t i = 0; i < kinds_.size(); i++)
    if (kinds_[i]->close.tiles) describe(i);
}

void Land::describe(uint32_t number) {
  const Kind& kind = *kinds_[number];
  const Card& card = cardOf(kind);
  const Species row{card.rect, card.depth_radius, card.texels_per_metre, kind.follows_ground, 0, card.tiles.address, 0};
  frames_.uploads().write(frames_.commands(), species_table, number * sizeof row, &row, sizeof row);
  frames_.commands().sync();
}

uint64_t Land::cardBytes() const {
  uint64_t bytes = 0;
  for (const auto& kind : kinds_) bytes += kind->card.tiles.size + kind->close.tiles.size;
  return bytes;
}

// --- Chunks -----------------------------------------------------------------

uint32_t Land::slotOf(int i, int j) {
  return uint32_t(wrap(j, window_chunks) * window_chunks + wrap(i, window_chunks));
}

bool Land::holds(int i, int j) const {
  const auto& chunk = chunks_[slotOf(i, j)];
  return chunk && chunk->i == i && chunk->j == j;
}

bool Land::covers(double x, double z) const {
  return holds(int(std::floor(x / CHUNK)), int(std::floor(z / CHUNK)));
}

void Land::show(int i, int j, std::span<const iso_chunk> arrivals) {
  std::vector<const Planted*> planted;
  for (const auto& kind : kinds_) planted.push_back(&kind->planted);
  for (const iso_chunk& desc : arrivals) {
    expect(desc.heights && desc.soil, "Chunk {} {} lacks its heights or soils", desc.i, desc.j);
    expect(desc.i >= i && desc.j >= j && desc.i < i + window_chunks && desc.j < j + window_chunks,
           "Chunk {} {} lies outside of the window", desc.i, desc.j);
    for (const auto& plants : {std::span(desc.plants, desc.plant_count), std::span(desc.around, desc.around_count)})
      for (const iso_plant& plant : plants)
        expect(plant.species - 1 < kinds_.size() && kinds_[plant.species - 1]->is_ready, "Species {} is not ready",
               plant.species);
  }
  std::vector<Chunk> packed(arrivals.size());
  jobs_.each(arrivals.size(), [&](size_t n) { packed[n] = packChunk(arrivals[n], planted); });

  origin_ = {i, j};
  for (Chunk& chunk : packed) store(std::move(chunk));
  World world{{float(i * CHUNK), float(j * CHUNK)}, 0, 0, water_.absorption, water_.ripple, water_.tint, water_.reflectivity};
  for (const auto& chunk : chunks_) {
    if (!chunk) continue;
    world.top = std::max(world.top, float(chunk->top));
    world.steepest = std::max(world.steepest, float(chunk->steepest));
  }
  Commands& commands = frames_.commands();
  Uploads& uploads = frames_.uploads();
  uploads.write(commands, cells, 0, std::span<const Cell>(all_cells_));
  uploads.write(commands, info, 0, &world, sizeof world);
  commands.sync();
  version++;
}

void Land::store(Chunk chunk) {
  Commands& commands = frames_.commands();
  Uploads& uploads = frames_.uploads();
  auto loaded = std::make_unique<Loaded>(std::move(chunk));
  const uint32_t slot = loaded->slot = slotOf(loaded->i, loaded->j);
  const int column = wrap(loaded->i, window_chunks), row = wrap(loaded->j, window_chunks);
  for (int line = 0; line < chunk_texels; line++)
    std::copy_n(&loaded->heights[size_t(line) * chunk_texels], chunk_texels,
                &all_heights_[(size_t(row) * chunk_texels + line) * side_texels + size_t(column) * chunk_texels]);
  Region region{.x = uint32_t(column * chunk_texels),
                .y = uint32_t(row * chunk_texels),
                .width = CHUNK_TEXELS,
                .height = CHUNK_TEXELS};
  uploads.write(commands, heights, region, loaded->heights.data(), loaded->heights.size() * sizeof(Float2));
  const size_t soil_bytes = loaded->soil.size() / 2;
  for (region.layer = 0; region.layer < 2; region.layer++)
    uploads.write(commands, soil, region, &loaded->soil[region.layer * soil_bytes], soil_bytes);
  uploads.write(commands, instances, VkDeviceSize(slot) * MAX_PLANTS * sizeof(Instance),
                std::span<const Instance>(loaded->instances));
  uploads.write(commands, brick_parts, VkDeviceSize(slot) * MAX_PARTS * sizeof(BrickPart),
                std::span<const BrickPart>(loaded->parts));
  // Lists of parts start at the chunk's own stretch of the buffer.
  for (int line = 0; line < CHUNK_CELLS; line++)
    for (int k = 0; k < CHUNK_CELLS; k++) {
      Cell cell = loaded->cells[line * CHUNK_CELLS + k];
      cell.first += slot * MAX_PARTS;
      all_cells_[(row * CHUNK_CELLS + line) * WINDOW_CELLS + column * CHUNK_CELLS + k] = cell;
    }
  for (const Instance& item : loaded->instances) {
    const Kind& kind = *kinds_[item.kind & 0xffff];
    const Float4& rect = kind.card.rect;
    if (kind.planted.solid && (rect.w - rect.y) * item.scale > tall)
      loaded->tall.push_back({item.position, item.scale, &rect});
  }
  // Tilting moves only the card. Its shadow can extend far beyond it and changes only once the chunk
  // is packed again.
  if (chunks_[slot] && chunks_[slot]->tilted)
    changes.push_back({chunks_[slot]->tilted->first, chunks_[slot]->tilted->second, true});
  loaded->heights = {};
  loaded->soil = {};
  loaded->parts = {};
  chunks_[slot] = std::move(loaded);
}

void Land::tilt(int i, int j, uint32_t plant, double angle, double heading) {
  if (!holds(i, j)) return;
  Loaded& chunk = *chunks_[slotOf(i, j)];
  expect(plant < chunk.order.size(), "Chunk {} {} has no plant {}", i, j, plant);
  const uint32_t index = chunk.order[plant];
  if (index == Chunk::gone) return;
  Instance& item = chunk.instances[index];
  if (angle == 0 && item.tilt == 0) return;
  item.tilt = float(angle);
  item.tiltHeading = float(heading);
  frames_.uploads().write(frames_.commands(), instances,
                          (VkDeviceSize(chunk.slot) * MAX_PLANTS + index) * sizeof item, &item, sizeof item);
  frames_.commands().sync();
  const Float4& edge = kinds_[item.kind & 0xffff]->card.rect;
  const double radius =
      std::hypot(std::max(-edge.x, edge.z), edge.w / std::sqrt(2.0 / 3)) * item.scale;
  const Vec3 position{item.position.x, item.position.y, item.position.z};
  changes.push_back({position, radius, false});
  chunk.tilted.reset();
  if (angle != 0) chunk.tilted = {position, radius};
}

// --- Questions --------------------------------------------------------------

double Land::height(double x, double z) const {
  return std::max(read(x, z, &Float2::x), read(x, z, &Float2::y));
}

double Land::read(double x, double z, float Float2::*part) const {
  const double u = x / WINDOW * side_texels - 0.5, v = z / WINDOW * side_texels - 0.5;
  const int i = int(std::floor(u)), j = int(std::floor(v));
  const double s = u - i, t = v - j;
  const auto at = [&](int a, int b) {
    return double(all_heights_[size_t(wrap(b, side_texels)) * side_texels + wrap(a, side_texels)].*part);
  };
  return mix(mix(at(i, j), at(i + 1, j), s), mix(at(i, j + 1), at(i + 1, j + 1), s), t);
}

bool Land::isCovered(Vec3 spot, const Basis& basis) const {
  const int ci = int(std::floor(spot.x / CHUNK)), cj = int(std::floor(spot.z / CHUNK));
  for (int j = cj - 1; j <= cj + 1; j++)
    for (int i = ci - 1; i <= ci + 1; i++) {
      if (!holds(i, j)) continue;
      for (const auto& [position, scale, rect] : chunks_[slotOf(i, j)]->tall) {
        const double x = spot.x - position.x, y = spot.y - position.y, z = spot.z - position.z;
        if (along(basis.to_eye, x, y, z) > 0) continue;
        const double across = along(basis.right, x, y, z) / scale, rise = along(basis.up, x, y, z) / scale;
        const double inset = 0.12 * (rect->z - rect->x);  // the corners of a card are mostly empty
        if (across > rect->x + inset && across < rect->z - inset && rise > rect->y && rise < rect->w - inset)
          return true;
      }
    }
  return false;
}

}  // namespace iso
