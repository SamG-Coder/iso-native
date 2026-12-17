// Writes the plants, grasses and soils of the game as a list that TreeGen's own comparison understands:
//
//   node native/tools/plants.mjs > native/cache/plants.json
//   node native/treegen/tools/golden.mjs list:native/cache/plants.json
import { GROUND } from '../../game/scene/ground.js'
import { SPECIES } from '../../game/scene/species.js'
import { TURF } from '../../game/scene/turf.js'

console.log(
  JSON.stringify([
    ...Object.entries(SPECIES).map(([name, { recipe }]) => [name, 'plant', recipe]),
    ...Object.entries(TURF).map(([name, { recipe }]) => ['turf-' + name, 'turf', recipe]),
    ...Object.entries(GROUND).map(([name, recipe]) => ['soil-' + name, 'soil', recipe]),
  ]),
)
