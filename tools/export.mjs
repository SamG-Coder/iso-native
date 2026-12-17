// Writes a piece of the game's world into files, as the JavaScript version makes it: plants from TreeGen,
// soils, and the chunks around a place. Until everything is ported, the native engine shows these. After
// that they are what the ported code is compared with.
//
//   node native/tools/export.mjs <x> <z> [folder]
//
// All numbers are little-endian 32-bit words unless the text says otherwise.
import { existsSync, mkdirSync, openSync, writeSync, closeSync, renameSync } from 'node:fs'
import { Worker, isMainThread, parentPort, workerData } from 'node:worker_threads'
import { createGrassTile, createTree, generateGroundMaps, groundSettings } from 'threejs-tree-gen'
import { CHUNK, WINDOW_CHUNKS } from '../../engine/chunk.js'
import { GROUND } from '../../game/scene/ground.js'
import { Planter } from '../../game/scene/planter.js'
import { SPECIES } from '../../game/scene/species.js'
import { TURF } from '../../game/scene/turf.js'

const THREADS = 6
const CLOSE_DENSITY = 340
const FOLLOWS_GROUND = 1
const LIGHT = 2
const RECIPES = {
  tree: { detail: 'closeup', curveRes: 2, ringRes: 2, resolution: 2048, barkResolution: 2048 },
  plant: { detail: 'closeup', resolution: 1024 },
  grass: { quality: 'high', size: 3 },
}

class File {
  constructor(path) {
    this.path = path
    this.handle = openSync(path + '.part', 'w')
  }
  bytes(data) {
    writeSync(this.handle, new Uint8Array(data.buffer, data.byteOffset, data.byteLength))
  }
  words(...values) {
    this.bytes(Uint32Array.from(values))
  }
  // A length, then the letters, filled up to whole words.
  text(value) {
    const letters = Buffer.from(value)
    this.words(letters.length)
    this.bytes(Buffer.concat([letters, Buffer.alloc((4 - (letters.length % 4)) % 4)]))
  }
  close() {
    closeSync(this.handle)
    renameSync(this.path + '.part', this.path)
  }
}

// --- Species --------------------------------------------------------------

// Width, height, the number of levels that TreeGen ships, and their texels.
function writeImage(file, texture) {
  if (!texture) return file.words(0, 0, 0)
  const { data, width, height } = texture.image
  const levels = [data, ...texture.mipmaps.slice(1).map((mip) => mip.data)]
  file.words(width, height, levels.length)
  for (const level of levels) file.bytes(level)
}

// Thins the blades toward the rim, so overlapping tiles show no square edges.
function roundTile(positions, uvs, index, radius) {
  const kept = new Uint8Array(positions.length / 3)
  let keep = false
  let blade = 0
  for (let i = 0; i < kept.length; i++) {
    if (uvs[i * 2 + 1] === 0 && (i === 0 || uvs[i * 2 - 1] > 0)) {
      const distance = Math.hypot(positions[i * 3], positions[i * 3 + 2]) / radius
      keep = distance < 0.55 + 0.45 * ((++blade * 0.6180339887) % 1)
    }
    kept[i] = keep ? 1 : 0
  }
  return index.filter((_, i) => kept[index[i - (i % 3)]])
}

function writeSpecies(path, { kind, recipe }) {
  const whole = { ...RECIPES[kind], ...recipe }
  const isGrass = kind === 'grass'
  const model = isGrass ? createGrassTile(whole, 64) : createTree(whole)
  const isScenery = model.parameters?.asset === 'nature'
  const meshes = model.children.filter((mesh) => (isGrass ? mesh.name === 'Grass' : mesh.geometry.index.count))
  const file = new File(path)
  file.words(meshes.length)
  for (const { name, geometry } of meshes) {
    const { position, normal, uv, color } = geometry.attributes
    let index = Uint32Array.from(geometry.index.array)
    if (isGrass) index = roundTile(position.array, uv.array, index, whole.size / 2)
    file.words(isGrass || (name === 'leaf' && !isScenery) ? 1 : 0, position.count, index.length)
    for (const { array } of [position, normal, uv, color]) file.bytes(Float32Array.from(array))
    file.bytes(index)
    const maps = isGrass ? {} : (model.maps[name] ?? {})
    for (const map of ['albedo', 'normal', 'orm']) writeImage(file, maps[map])
  }
  file.close()
}

function writeSoil(path, recipe) {
  const size = 1024
  const maps = generateGroundMaps(groundSettings(recipe), size)
  const [albedo, normal, orm] = [maps.albedo, maps.normal, maps.orm].map((map) => map.image.data)
  for (let i = 3; i < albedo.length; i += 4) albedo[i] = orm[i] // relief sharpens the blend between soils
  const file = new File(path)
  file.words(size)
  file.bytes(albedo)
  file.bytes(normal)
  file.close()
}

// --- The land -------------------------------------------------------------

const planter = new Planter()

function writeLand(path, [x, z]) {
  const [i0, j0] = [x, z].map((metres) => Math.round(metres / CHUNK) - WINDOW_CHUNKS / 2)
  const names = []
  const numbers = new Map()
  const listOf = (plants) =>
    plants.map(({ species, ...plant }) => {
      if (!numbers.has(species)) numbers.set(species, names.push(species))
      return { ...plant, species: numbers.get(species) }
    })
  const chunks = []
  for (let j = j0 - 1; j <= j0 + WINDOW_CHUNKS; j++)
    for (let i = i0 - 1; i <= i0 + WINDOW_CHUNKS; i++) chunks.push({ i, j, plants: listOf(planter.plants(i, j)) })
  const file = new File(path)
  file.words(names.length)
  for (const name of names) {
    const { kind, light } = SPECIES[name] ?? TURF[name]
    file.text(name)
    const isGrass = kind === 'grass'
    file.words((isGrass ? FOLLOWS_GROUND : 0) | (light || isGrass ? LIGHT : 0), CLOSE_DENSITY)
  }
  file.bytes(Int32Array.of(i0, j0, chunks.length))
  for (const { i, j, plants } of chunks) {
    file.bytes(Int32Array.of(i, j, plants.length))
    const data = new Float32Array(plants.length * 7)
    const words = new Uint32Array(data.buffer)
    plants.forEach(({ x, y, z, scale, species, heading, tint }, k) => {
      data.set([x, y, z, scale, 0, 0, tint], k * 7)
      words.set([species, heading], k * 7 + 4)
    })
    file.bytes(data)
    const { heights, soil } = planter.patch(i, j).texels()
    file.bytes(heights)
    file.bytes(soil)
  }
  file.close()
  return names
}

// --- Work -----------------------------------------------------------------

if (isMainThread) {
  const [x = 0, z = 0, folder = 'native/cache'] = process.argv.slice(2)
  for (const part of ['species', 'soils', 'land']) mkdirSync(`${folder}/${part}`, { recursive: true })
  const started = performance.now()
  const names = writeLand(`${folder}/land/${x},${z}.bin`, [+x, +z])
  const jobs = [
    ...Object.entries(GROUND).map(([name], i) => ({ kind: 'soil', name, path: `${folder}/soils/${i}.bin` })),
    ...names.map((name) => ({ kind: 'species', name, path: `${folder}/species/${name}.bin` })),
  ].filter(({ path }) => !existsSync(path))
  console.log(`${names.length} species grow around ${x}, ${z}. ${jobs.length} files are missing`)
  const isTree = ({ name }) => SPECIES[name]?.kind === 'tree'
  jobs.sort((a, b) => isTree(a) - isTree(b))
  for (let i = 0; i < Math.min(THREADS, jobs.length); i++) {
    const worker = new Worker(new URL(import.meta.url), { workerData: true, resourceLimits: { maxOldGenerationSizeMb: 8192 } })
    const next = () => {
      const job = jobs.pop()
      if (job) worker.postMessage(job)
      else worker.terminate()
    }
    worker.on('message', (text) => (console.log(`${text}, ${((performance.now() - started) / 1000).toFixed(1)} s`), next()))
    worker.on('error', (error) => console.error(error))
    next()
  }
} else if (workerData) {
  parentPort.on('message', ({ kind, name, path }) => {
    if (kind === 'soil') writeSoil(path, GROUND[name])
    else writeSpecies(path, SPECIES[name] ?? TURF[name])
    parentPort.postMessage(name)
  })
}
