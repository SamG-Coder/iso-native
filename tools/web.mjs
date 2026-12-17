// Where the web version of the game is, https://github.com/SamG-Coder/iso-rpg-engine: next to this folder, or in the
// folder that ISO_WEB names. Returns one of its modules.
import { resolve } from 'node:path'
import { fileURLToPath, pathToFileURL } from 'node:url'

const FOLDER = process.env.ISO_WEB ?? fileURLToPath(new URL('../../iso-rpg-engine', import.meta.url))

export const web = (module) => import(pathToFileURL(resolve(FOLDER, module)).href)
