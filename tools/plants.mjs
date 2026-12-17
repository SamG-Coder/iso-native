// Writes the plants, grasses and soils of the game as a list that TreeGen's own comparison understands:
//
//   node tools/plants.mjs > cache/plants.json
//   node vendor/treegen/tools/golden.mjs list:cache/plants.json
//
// Where the web version is says web.mjs.
import { web } from './web.mjs'

const { GROUND } = await web('game/scene/ground.js')
const { SPECIES } = await web('game/scene/species.js')
const { TURF } = await web('game/scene/turf.js')

console.log(
  JSON.stringify([
    ...Object.entries(SPECIES).map(([name, { recipe }]) => [name, 'plant', recipe]),
    ...Object.entries(TURF).map(([name, { recipe }]) => ['turf-' + name, 'turf', recipe]),
    ...Object.entries(GROUND).map(([name, recipe]) => ['soil-' + name, 'soil', recipe]),
  ]),
)
