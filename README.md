# iso, native

A native engine for realistic isometric worlds, path traced in real time: C++ 23 on raw Vulkan 1.4, behind one plain C
header. On top of it runs the native version of the game in
[iso-rpg-engine](https://github.com/SamG-Coder/iso-rpg-engine), which is where the engine comes from and which plays
[in the browser](https://samg-coder.github.io/iso-rpg-engine/).

![The garden at the start of the game, by a lake with reeds and irises](docs/garden.jpg)

Nothing in this picture was made by hand. Every plant, rock and soil is grown from a recipe by
[treegen-native](https://github.com/SamG-Coder/treegen-native), and where each of them stands follows from formulas.

## Build it

It needs Windows, CMake, a C++ 23 compiler such as Visual Studio 2026, and the [Vulkan SDK](https://vulkan.lunarg.com)
with its headers and `slangc`.

```
git clone --recurse-submodules https://github.com/SamG-Coder/iso-native.git
cd iso-native
cmake -S . -B build
cmake --build build --config Release
build/bin/Release/explorer 0,0
```

The explorer opens a window on the world of the game. The arrow keys or WASD move, Q and E turn, the wheel zooms, page up
and down move the sun. The two numbers are metres from the middle of the map, which is four kilometres wide. Try
`-560,135`, the garden above.

If `vendor/treegen` is empty, get it with `git submodule update --init`.

## Use the library

[`iso.h`](include/iso/iso.h) is the whole interface. A program creates an engine and a world, adds species as triangles
with pictures, shows chunks of land with plants on them, and asks for one frame after the other.
[`meadow.c`](samples/meadow.c) does all of that on one page: a hill, a pond and grass, written to a picture.

```c
iso_engine* engine;
iso_engine_create(&desc, &engine);   // a window, or none
iso_world_create(engine, &world);    // soils and water
iso_species_add(engine, &oak, &number);
iso_window_show(engine, i, j, chunks, count);
iso_render(engine, &frame, NULL);    // camera, time, sun
```

## How fast it is

On a GeForce RTX 5080 at 1920 x 1080, while the camera moves through fields and trees:

| | Web version | This one |
| --- | --- | --- |
| A whole frame | 5 ms | 1.2 ms |
| From the start until the land is there | 7 s for the garden, the rest a few seconds later | 6 s for all of it |

The difference comes from ray tracing hardware. Rays meet the real triangles of every plant, and leaves are cut out by
opacity micromaps. On graphics cards without such hardware they walk through voxels, as in the web version, and then both
draw the same picture.

![Poplars and hawthorns between fields](docs/fields.jpg)

## State

The engine is complete. Of the game there are the land, everything that grows on it, and the world that loads around the
player. Walking, actions and screens come next. [PLAN.md](PLAN.md) says what is done, what is missing and where things are.

MIT licence.
