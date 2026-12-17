/* The smallest world there is: a hill, a pond and some grass, drawn without a window and written to a
 * picture. Shows every step that a program has to take, in plain C. */
#include <iso/iso.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

enum { WIDTH = 1280, HEIGHT = 720, TEXELS = ISO_CHUNK_TEXELS, BLADES = 60 };

static void check(iso_result result) {
  if (result == ISO_OK) return;
  fprintf(stderr, "%s\n", iso_last_error());
  exit(1);
}

static void on_message(void* user, iso_log_level level, const char* message) {
  (void)user;
  fprintf(level == ISO_LOG_INFO ? stdout : stderr, "%s\n", message);
}

static float height_at(float x, float z) {
  return 1.6f * sinf(x * 0.11f) * cosf(z * 0.09f) + 0.3f * sinf(x * 0.31f + z * 0.27f);
}

static float chance(void) { return (float)rand() / (float)RAND_MAX; }

/* A tuft of bent blades, each made of two triangles. */
static iso_species plant_grass(iso_engine* engine) {
  static float positions[BLADES * 4][3], normals[BLADES * 4][3], uvs[BLADES * 4][2], colours[BLADES * 4][3];
  static uint32_t indices[BLADES * 6];
  for (int i = 0; i < BLADES; i++) {
    const float turn = 6.2832f * chance(), away = 0.22f * sqrtf(chance()), lean = 0.12f * chance();
    const float tall = 0.2f + 0.25f * chance(), wide = 0.006f + 0.005f * chance();
    const float x = away * sinf(turn * 7), z = away * cosf(turn * 7), s = sinf(turn), c = cosf(turn);
    for (int k = 0; k < 4; k++) {
      const float side = (float)(k % 2) * 2 - 1, up = (float)(k / 2), width = wide * (1 - 0.8f * up);
      float* p = positions[i * 4 + k];
      p[0] = x + c * side * width + s * lean * up;
      p[1] = tall * up;
      p[2] = z - s * side * width + c * lean * up;
      normals[i * 4 + k][0] = s;
      normals[i * 4 + k][2] = c;
      colours[i * 4 + k][0] = 0.16f + 0.1f * up;
      colours[i * 4 + k][1] = 0.28f + 0.14f * up;
      colours[i * 4 + k][2] = 0.05f;
    }
    const uint32_t order[6] = {0, 1, 2, 2, 1, 3};
    for (int k = 0; k < 6; k++) indices[i * 6 + k] = (uint32_t)i * 4 + order[k];
  }
  const iso_part part = {.positions = positions[0], .normals = normals[0], .uvs = uvs[0], .colours = colours[0],
                         .vertex_count = BLADES * 4, .indices = indices, .index_count = BLADES * 6, .leaf = 1};
  iso_species_desc desc = ISO_INIT(iso_species_desc);
  desc.name = "grass";
  desc.parts = &part;
  desc.part_count = 1;
  desc.flags = ISO_SPECIES_FOLLOWS_GROUND;
  iso_species grass;
  check(iso_species_add(engine, &desc, &grass));
  return grass;
}

static void write_picture(const char* path, const uint8_t* pixels) {
  FILE* file = fopen(path, "wb");
  if (!file) exit(1);
  fprintf(file, "P6 %d %d 255\n", WIDTH, HEIGHT);
  for (int i = 0; i < WIDTH * HEIGHT; i++) fwrite(pixels + i * 4, 1, 3, file);
  fclose(file);
}

int main(int count, char** words) {
  iso_engine_desc desc = ISO_INIT(iso_engine_desc);
  desc.width = WIDTH;
  desc.height = HEIGHT;
  desc.log = on_message;
  for (int i = 2; i < count; i++) desc.flags |= (uint32_t)atoi(words[i]);
  iso_engine* engine;
  check(iso_engine_create(&desc, &engine));

  /* One soil: plain brown earth. */
  const uint8_t earth[4] = {124, 104, 78, 128}, flat[4] = {128, 128, 255, 255};
  const iso_soil soil = {{earth, 1, 1}, {flat, 1, 1}};
  iso_world_desc world = ISO_INIT(iso_world_desc);
  world.soils = &soil;
  world.soil_count = 1;
  world.absorption[0] = 0.9f, world.absorption[1] = 0.35f, world.absorption[2] = 0.3f;
  world.tint[0] = 0.02f, world.tint[1] = 0.05f, world.tint[2] = 0.04f;
  world.reflectivity = 1;
  world.ripple = 0.06f;
  check(iso_world_create(engine, &world));
  const iso_species grass = plant_grass(engine);

  iso_frame frame = ISO_INIT(iso_frame);
  frame.camera.target[0] = 16, frame.camera.target[2] = 16;
  frame.camera.heading = 1;
  frame.camera.view_height = 16;
  frame.sun_elevation = 0.6f;
  frame.sun_azimuth = 2.4f;

  while (iso_species_state(engine, grass) == ISO_ERROR_NOT_READY) check(iso_render(engine, &frame, NULL));
  check(iso_species_state(engine, grass));

  /* Nine chunks around the middle. */
  static float heights[TEXELS * TEXELS][2];
  static uint8_t soils[2][TEXELS * TEXELS][4];
  static iso_plant plants[ISO_MAX_PLANTS];
  for (int i = 0; i < TEXELS * TEXELS; i++) soils[0][i][0] = 255;
  for (int j = -1; j <= 1; j++)
    for (int i = -1; i <= 1; i++) {
      const float left = (float)i * ISO_CHUNK_METRES, back = (float)j * ISO_CHUNK_METRES;
      const float step = (float)ISO_CHUNK_METRES / TEXELS;
      for (int t = 0; t < TEXELS * TEXELS; t++) {
        heights[t][0] = height_at(left + ((float)(t % TEXELS) + 0.5f) * step, back + ((float)(t / TEXELS) + 0.5f) * step);
        heights[t][1] = -0.9f;
      }
      uint32_t planted = 0;
      for (int p = 0; p < ISO_MAX_PLANTS; p++) {
        const float x = left + chance() * ISO_CHUNK_METRES, z = back + chance() * ISO_CHUNK_METRES, y = height_at(x, z);
        if (y < -0.8f) continue;
        plants[planted++] = (iso_plant){x, y, z, 0.7f + 0.6f * chance(), grass, (uint32_t)(chance() * 7.99f), chance()};
      }
      const iso_chunk chunk = {.i = i, .j = j, .heights = heights[0], .soil = soils[0][0], .plants = plants, .plant_count = planted};
      check(iso_window_show(engine, -4, -4, &chunk, 1));
    }

  uint32_t still = 0;
  for (int i = 0; !still; i++) {
    frame.time = i / 60.0;
    check(iso_render(engine, &frame, &still));
  }
  iso_stats stats = ISO_INIT(iso_stats);
  check(iso_get_stats(engine, &stats));
  printf("%u plants, %u samples, %.2f ms on the graphics card, %.2f ms on the processor\n", stats.plants, stats.samples,
         stats.gpu_milliseconds, stats.cpu_milliseconds);

  static uint8_t pixels[WIDTH * HEIGHT * 4];
  check(iso_read_pixels(engine, pixels, sizeof pixels));
  write_picture(count > 1 ? words[1] : "meadow.ppm", pixels);
  iso_engine_destroy(engine);
  return 0;
}
