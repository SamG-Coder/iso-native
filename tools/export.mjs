// Writes a piece of the game's land as the JavaScript version plants it, for tests/test_land.cpp to compare with.
//
//   node tools/export.mjs <x> <z>       land around a place, in metres from the middle of the map
//
// Where the web version is says web.mjs. The files land in cache/land. All numbers are little-endian 32-bit words, and a text is its length followed
// by its letters, filled up to whole words.
import { mkdirSync, writeFileSync } from 'node:fs'
import { fileURLToPath } from 'node:url'
import { web } from './web.mjs'

const { CHUNK, WINDOW_CHUNKS } = await web('engine/chunk.js')
const { Planter } = await web('game/scene/planter.js')
const OUT = fileURLToPath(new URL('../cache/land', import.meta.url))
const [x = 0, z = 0] = process.argv.slice(2).map(Number)
const planter = new Planter()
const pieces = []
const bytes = (data) => pieces.push(Buffer.from(data.buffer, data.byteOffset, data.byteLength))
const text = (value) => {
  const letters = Buffer.from(value)
  bytes(Uint32Array.of(letters.length))
  pieces.push(letters, Buffer.alloc((4 - (letters.length % 4)) % 4))
}

const [i0, j0] = [x, z].map((metres) => Math.round(metres / CHUNK) - WINDOW_CHUNKS / 2)
const chunks = []
for (let j = j0 - 1; j <= j0 + WINDOW_CHUNKS; j++)
  for (let i = i0 - 1; i <= i0 + WINDOW_CHUNKS; i++) chunks.push({ i, j, plants: planter.plants(i, j) })
const names = [...new Set(chunks.flatMap(({ plants }) => plants.map(({ species }) => species)))]
bytes(Uint32Array.of(names.length))
names.forEach(text)
bytes(Int32Array.of(chunks.length))
for (const { i, j, plants } of chunks) {
  bytes(Int32Array.of(i, j, plants.length))
  const data = new Float32Array(plants.length * 7)
  const words = new Uint32Array(data.buffer)
  plants.forEach(({ x, y, z, scale, species, heading, tint }, k) => {
    data.set([x, y, z, scale, 0, 0, tint], k * 7)
    words.set([names.indexOf(species), heading], k * 7 + 4)
  })
  bytes(data)
  const { heights, soil } = planter.patch(i, j).texels()
  bytes(heights)
  bytes(soil)
}
mkdirSync(OUT, { recursive: true })
writeFileSync(`${OUT}/${x},${z}.bin`, Buffer.concat(pieces))
console.log(`${chunks.length} chunks with ${names.length} species around ${x}, ${z}`)
