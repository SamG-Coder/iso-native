// Shows a piece of the game's world in a window.
//   explorer <place> [--at x z] [--height metres] [--heading 0-7] [--sun elevation azimuth]
//            [--flags n] [--debug view] [--size w h] [--picture file.ppm [frames]] [--walk seconds]
//            [--hero clip phase heading] [--things]
// Arrow keys or WASD move, Q and E turn, the wheel zooms, page up and down move the sun.
#include <windows.h>
#include <windowsx.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string_view>

#include <map>
#include <optional>
#include <thread>

#include "hero.hpp"
#include "realm/realm.hpp"

using game::check, game::File;

namespace {

double wheel = 0;
bool is_open = true;
uint32_t width = 1920, height = 1080;

LRESULT CALLBACK onEvent(HWND window, UINT event, WPARAM w, LPARAM l) {
  if (event == WM_MOUSEWHEEL) wheel += GET_WHEEL_DELTA_WPARAM(w) / 120.0;
  if (event == WM_DESTROY) is_open = false;
  if (event == WM_SIZE && LOWORD(l) && HIWORD(l)) width = LOWORD(l), height = HIWORD(l);
  return DefWindowProcW(window, event, w, l);
}

HWND openWindow() {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  WNDCLASSW kind{};
  kind.lpfnWndProc = onEvent;
  kind.hInstance = GetModuleHandleW(nullptr);
  kind.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));  // the arrow
  kind.lpszClassName = L"iso";
  RegisterClassW(&kind);
  RECT rect{0, 0, LONG(width), LONG(height)};
  AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
  return CreateWindowW(L"iso", L"iso", WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT,
                       rect.right - rect.left, rect.bottom - rect.top, nullptr, nullptr, kind.hInstance, nullptr);
}

bool isDown(int key) { return GetAsyncKeyState(key) < 0; }

void onMessage(void*, iso_log_level level, const char* text) {
  std::fprintf(level == ISO_LOG_ERROR ? stderr : stdout, "%s\n", text);
  std::fflush(stdout);
}

void savePicture(iso_engine* engine, const std::string& path) {
  std::vector<uint8_t> pixels(size_t(width) * height * 4);
  check(iso_read_pixels(engine, pixels.data(), pixels.size()));
  std::ofstream file(path, std::ios::binary);
  file << "P6 " << width << ' ' << height << " 255\n";
  for (size_t i = 0; i < pixels.size(); i += 4) file.write(reinterpret_cast<const char*>(&pixels[i]), 3);
}

void printStats(iso_engine* engine) {
  iso_stats stats = ISO_INIT(iso_stats);
  iso_engine_info info = ISO_INIT(iso_engine_info);
  check(iso_get_stats(engine, &stats));
  check(iso_engine_get_info(engine, &info));
  std::printf("%u plants, %u samples, %.2f ms graphics card, %.2f ms processor, cards %.0f MB, rays %.0f MB, all %.0f MB\n",
              stats.plants, stats.samples, stats.gpu_milliseconds, stats.cpu_milliseconds, double(stats.picture_bytes) / 1e6,
              double(stats.ray_bytes) / 1e6, double(info.memory_used) / 1e6);
  std::fflush(stdout);
}

double since(std::chrono::steady_clock::time_point start) {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

// Lays some of the game's tools in a ring on the ground, upright so that their shadows show.
void layThings(iso_engine* engine, const std::filesystem::path& path, const double (&middle)[3]) {
  const size_t bytes = std::filesystem::file_size(path);
  iso_model model = 0;
  check(iso_model_load(engine, File(path).take<char>(bytes), bytes, 0, &model));
  const char* names[] = {"axe", "knife", "log", "stick", "stone", "wood"};
  for (int i = 0; i < 6; i++) {
    const float turn = float(i) * 1.047f, s = std::sin(turn), c = std::cos(turn);
    const float matrix[16] = {c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, float(middle[0]) + s * 1.2f, float(middle[1]) + 0.6f, float(middle[2]) + c * 1.2f, 1};
    if (iso_props_place(engine, model, names[i], matrix, 1) != ISO_OK) std::printf("%s\n", iso_last_error());
  }
}

// Lets the camera follow someone who runs, and prints how long every step of a frame took on average.
void measureWalk(iso_engine* engine, game::Realm& world, iso_frame frame, double seconds) {
  for (int i = 0; i < 300; i++) check(iso_render(engine, &frame, nullptr));
  std::map<std::string, double> sums;
  const int frames = int(seconds * 60);
  const auto start = std::chrono::steady_clock::now();
  double most = 0;
  for (int i = 0; i < frames; i++) {
    frame.time = i / 60.0;
    frame.camera.target[0] += 3.6 / 60;
    frame.camera.target[2] += 1.2 / 60;
    const double before = since(start);
    world.follow(frame.camera.target[0], frame.camera.target[2]);
    check(iso_render(engine, &frame, nullptr));
    most = std::max(most, since(start) - before);
    iso_timing timings[64];
    uint32_t count = 0;
    check(iso_get_timings(engine, timings, 64, &count));
    for (uint32_t k = 0; k < count; k++) sums[timings[k].name] += timings[k].milliseconds, sums["all"] += timings[k].milliseconds;
  }
  std::printf("%d frames in %.2f s, the longest took %.1f ms\n", frames, since(start), most * 1000);
  for (const auto& [name, sum] : sums) std::printf("  %-20s %.3f ms\n", name.c_str(), sum / frames);
  printStats(engine);
}

void run(int count, char** words) {
  std::string place = count > 1 ? words[1] : "0,0", picture;
  iso_engine_desc desc = ISO_INIT(iso_engine_desc);
  iso_frame frame = ISO_INIT(iso_frame);
  frame.camera.heading = 1;
  frame.camera.view_height = 34;
  frame.sun_elevation = 0.75f;
  frame.sun_azimuth = 2.4f;
  const size_t comma = place.find(',');
  frame.camera.target[0] = std::stod(place.substr(0, comma));
  frame.camera.target[2] = std::stod(place.substr(comma + 1));
  int frames = 600;
  double walk = 0;
  std::string clip;
  float phase = 0, facing = 0;
  bool with_things = false;
  for (int i = 2; i < count; i++) {
    const std::string_view word = words[i];
    const auto number = [&] { return std::atof(words[++i]); };
    if (word == "--at") frame.camera.target[0] = number(), frame.camera.target[2] = number();
    else if (word == "--height") frame.camera.view_height = float(number());
    else if (word == "--heading") frame.camera.heading = int(number());
    else if (word == "--sun") frame.sun_elevation = float(number()), frame.sun_azimuth = float(number());
    else if (word == "--flags") desc.flags = uint32_t(number());
    else if (word == "--debug") frame.debug_view = uint32_t(number());
    else if (word == "--size") width = uint32_t(number()), height = uint32_t(number());
    else if (word == "--walk") walk = number();
    else if (word == "--things") with_things = true;
    else if (word == "--hero") clip = words[++i], phase = float(number()), facing = float(number());
    else if (word == "--picture") {
      picture = words[++i];
      if (i + 1 < count && words[i + 1][0] != '-') frames = int(number());
    }
  }
  const auto start = std::chrono::steady_clock::now();
  if (picture.empty() && !walk) desc.window = openWindow();
  desc.width = width;
  desc.height = height;
  desc.log = onMessage;
  iso_engine* engine = nullptr;
  check(iso_engine_create(&desc, &engine));
  const std::unique_ptr<iso_engine, decltype(&iso_engine_destroy)> owner(engine, iso_engine_destroy);
  const auto native = std::filesystem::path(__FILE__).parent_path().parent_path();
  game::Realm world(engine);
  std::printf("soils after %.2f s\n", since(start));
  for (double told = 0; !world.follow(frame.camera.target[0], frame.camera.target[2]);) {
    check(iso_render(engine, &frame, nullptr));
    if (world.progress() > told + 0.2) std::printf("%.0f%% after %.2f s\n", (told = world.progress()) * 100, since(start));
  }
  std::printf("land shown after %.2f s\n", since(start));
  float ground = 0, water = 0;
  check(iso_ground_at(engine, frame.camera.target[0], frame.camera.target[2], &ground, &water));
  frame.camera.target[1] = std::max(ground, water);
  std::optional<Hero> hero;
  if (!clip.empty()) {
    hero.emplace(engine, native.parent_path() / "game" / "assets" / "hero");
    hero->stand(frame.camera.target, facing, clip.c_str(), phase);
  }

  if (with_things) layThings(engine, native.parent_path() / "game" / "assets" / "props" / "woodland.glb", frame.camera.target);

  if (walk) {
    measureWalk(engine, world, frame, walk);
    return;
  }
  if (!picture.empty()) {
    for (int i = 0; i < frames; i++) {
      frame.time = i / 60.0;
      check(iso_render(engine, &frame, nullptr));
    }
    printStats(engine);
    savePicture(engine, picture);
    return;
  }

  double last = since(start), told = last;
  bool turned = false;
  while (is_open) {
    for (MSG message; PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE);) {
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }
    const double now = since(start), step = now - last;
    last = now;
    check(iso_engine_resize(engine, width, height));
    iso_camera& camera = frame.camera;
    if (GetForegroundWindow() == desc.window) {
      const double turn = camera.heading * 3.14159265358979 / 4, speed = camera.view_height * 0.5 * step;
      const double right = (isDown(VK_RIGHT) || isDown('D')) - (isDown(VK_LEFT) || isDown('A'));
      const double up = ((isDown(VK_UP) || isDown('W')) - (isDown(VK_DOWN) || isDown('S'))) * 1.7;
      camera.target[0] += (std::cos(turn) * right - std::sin(turn) * up) * speed;
      camera.target[2] += (-std::sin(turn) * right - std::cos(turn) * up) * speed;
      const int turns = isDown('E') - isDown('Q');
      if (turns && !turned) camera.heading = (camera.heading + turns + 8) % 8;
      turned = turns != 0;
      frame.sun_azimuth += float((isDown(VK_NEXT) - isDown(VK_PRIOR)) * step * 0.5);
      camera.view_height = float(std::clamp(camera.view_height * std::pow(0.9, wheel), 6.0, 90.0));
    }
    wheel = 0;
    if (iso_ground_at(engine, camera.target[0], camera.target[2], &ground, &water) == ISO_OK)
      camera.target[1] += (std::max(ground, water) - camera.target[1]) * std::min(1.0, step * 8);
    frame.time = now;
    world.follow(camera.target[0], camera.target[2]);
    check(iso_render(engine, &frame, nullptr));
    if (now - told > 2) printStats(engine), told = now;
  }
}

}  // namespace

int main(int count, char** words) {
  try {
    run(count, words);
  } catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
  }
  return 0;
}
