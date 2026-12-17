# State and plan

The engine of [iso-rpg-engine](https://github.com/SamG-Coder/iso-rpg-engine) as a native library: C++ 23, raw Vulkan
1.4, one plain C header, so that any language can use it. The game then runs on top of that header and nothing else.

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
| `vendor/treegen` | [treegen-native](https://github.com/SamG-Coder/treegen-native), a repository of its own: grows trees, flowers and rocks from recipes |
| `game`          | The game on top of both: `land` decides what grows where, `realm` keeps it loaded |
| `samples`       | `meadow.c`, the smallest program there is, and `explorer.cpp`, a window        |
| `tools`         | `export.mjs` writes land that the JavaScript version planted, for `tests` to compare with |

## Done

- [x] C interface, engine, window output, reading pictures back
- [x] All of `engine/` with its shaders: light, land, water, impostors, characters, rigid meshes
- [x] Rays by hardware: triangles of every species, leaves cut by opacity micromaps. Voxels remain for cards without
- [x] TreeGen: all 1,536 species, the same plant as in JavaScript down to every corner and texel
- [x] `game/scene`: map, land, planting, and the streaming world of `realm.js` and `flora.js`
- [x] Same picture as the web version: mean difference 0.6 of 255 in blocks of 8 x 8 pixels, with voxel rays

Measured on a GeForce RTX 5080 at 1920 x 1080: 1.2 ms a frame while walking, where the web version takes 5. A place
stands 6 seconds after the start, with every plant grown from its recipe.

## Next

- [ ] The web version has moved on since the port began: the Roman city of Goldacre, and lighter work for phones
- [ ] Walking: obstacles, slopes and ways around them (`land.js`, `walker.js`)
- [ ] Harvest, fallen trees, firepits, daylight
- [ ] Characters: clothes, hands, work, fighting, swimming, others than the player
- [ ] Input and screens. The library has no way to draw text and flat pictures yet
- [ ] Native limits: early depth for cards, baking speed, frames without waiting
- [ ] Bindings for Python and C#
- [ ] DirectX 12
