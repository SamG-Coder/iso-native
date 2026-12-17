# iso native: state and plan

The engine of this repository as a native library: C++ 23, raw Vulkan 1.4, one plain C header, so that
any language can use it. The game then runs on top of that header and nothing else.

## Rules

- `include/iso/iso.h` is the whole interface. Nothing from inside the library leaks out of it.
- Same picture first, then faster. Every ported part is compared with the JavaScript version.
- Maths instead of lower quality. What was baked or approximated for the web may become exact here.
- Shaders are written once, in Slang. They compile to SPIR-V now and to DXIL for DirectX 12 later.
- Sizes and structures that shaders share with C++ live in `shaders/shared.slang`, which both read.

## Layout

| Folder          | What lies there                                                                |
| --------------- | ------------------------------------------------------------------------------ |
| `include/iso`   | The C interface                                                                |
| `src/base`      | Errors, maths, threads, JSON                                                   |
| `src/vulkan`    | Device, memory, shaders, commands. Knows nothing of worlds                     |
| `src/world`     | Meshes, voxel bricks, packing of chunks. Knows nothing of the graphics card    |
| `src/render`    | Camera, sky, land, background baker, water, the frame                          |
| `src/actors`    | Models, skeletons, cloth, wading, live impostors                               |
| `shaders`       | Slang. A line `// entry: name stage` makes a function part of the library      |
| `samples`       | `meadow.c`, the smallest program there is, and `explorer.cpp`, a window        |
| `tools`         | `export.mjs` writes what the JavaScript version makes into `cache/`            |

## Build

Needs Visual Studio 2026 or any C++ 23 compiler, CMake, and the Vulkan SDK (headers and `slangc`).

```powershell
cmake -S native -B native/build -G "Visual Studio 18 2026"
cmake --build native/build --config Release
node native/tools/export.mjs 0 0
native/build/bin/Release/explorer.exe 0,0
```

## Done

- [x] C interface, engine, window output, reading pictures back
- [x] All shaders of `engine/shaders`
- [x] `engine/`: camera, sky, chunk, voxelize, bricks, mips, cardframe, culling (now on the graphics
      card), impostor (now `render/baker`), world (now `render/land`), waves, wake, drops, wading, cloth,
      model, actors, renderer, engine
- [x] Same picture as the web version around 0, 0: mean difference 0.6 of 255 in blocks of 8 x 8 pixels

## Next

- [ ] Characters on screen, compared with the web version
- [ ] `engine/rigid.js` and `engine/picking.js`: rigid meshes in the world
- [ ] Rays by hardware: triangles of every species, opacity micromaps, one structure per window
- [ ] Native limits: early depth for cards, baking speed, frames without waiting
- [ ] `game/scene`: noise, map, land, planting, as part of the game
- [ ] TreeGen as its own library in `treegen/`
- [ ] Characters, gameplay, screens
- [ ] Bindings for Python and C#
- [ ] DirectX 12
