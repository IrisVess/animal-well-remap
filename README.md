# AW-Remap — key remapping, waypoints & map teleport for ANIMAL WELL

[中文说明](README.zh-CN.md)

A drop-in mod for **ANIMAL WELL** (Steam, Windows): one `xinput9_1_0.dll` plus one text config file.
No injector, no background program, no changes to the game's own files.

ANIMAL WELL has no key rebinding. This mod adds it — keyboard and mouse, including side buttons —
plus some quality-of-life teleporting so you can stop backtracking.

## Features

- **Key remapping** — bind each action (`jump`, `interact`, `item`, `inventory`, `map`, …) to any
  keyboard key or mouse button, several keys per action. The game's undocumented spare keys are
  handled too, so one key never triggers two actions.
- **On-screen prompts follow your keys** — in-game button prompts show your bindings
  (controller prompts are untouched; controllers keep working normally).
- **Waypoints** — `Shift+F1…F4` saves where you stand, `F1…F4` takes you back. Saved per save slot,
  and marked on your map with a diamond stamp.
- **Map teleport (`F5`)** — on the map, point at a stamp (or anywhere) and press `F5`; close the map
  and you're there. With the map closed, `F5` goes to the stamp you placed last.
  Only places you have already explored; you land on the nearest spot you can stand on.
- **Collectible markers (`F6`, optional — ⚠️ spoilers)** — shows what you haven't found yet on the map.
  Off by pressing `F6`. Reads the save you are playing, so it works with any save slot.

All keys are configurable in `keymap.ini`.

## Download & install

1. Download **[xinput9_1_0.dll](https://github.com/IrisVess/animal-well-remap/raw/main/dist/xinput9_1_0.dll)**
   and a config file: **[keymap.en.ini](https://github.com/IrisVess/animal-well-remap/raw/main/dist/keymap.en.ini)** (English)
   or [keymap.ini](https://github.com/IrisVess/animal-well-remap/raw/main/dist/keymap.ini) (Chinese).
2. In Steam: right-click ANIMAL WELL → *Manage* → *Browse local files*.
3. Put both files next to `Animal Well.exe`. If you took the English config, **rename it to `keymap.ini`**.
4. Edit `keymap.ini` in Notepad, save, start the game.

To uninstall, delete `xinput9_1_0.dll`.

After the first run, `awremap.log` next to the game lists what was enabled (in Chinese for now;
each feature prints one "已启用 / enabled" line).

### Example config

```ini
jump      = SPACE
interact  = MOUSE2
item      = MOUSE1
inventory = I, C
map       = TAB
prev      = MOUSE4
next      = MOUSE5
```

### Collectible marker icons

| Icon | Meaning |
|---|---|
| gold chest | eggs |
| orange diamond | equipment / items |
| pink heart | bunnies |
| green skull | animal heads |
| brown spiral | squirrels |
| cyan flame | candles |
| grey grid | hidden passages |

## Is the DLL safe?

DLL mods like this one are sometimes flagged by antivirus software because they load into the game
process. The full source is in [`src/remap.c`](src/remap.c), and the build is reproducible:
building it yourself gives a byte-identical file.

```
SHA-256 of dist/xinput9_1_0.dll:
c363e0d688b27d3ad5ce9fb6cb7f93969d7355515e5b69e2dddba313cd2e086e
```

## Build

No Windows SDK and no C runtime needed — just LLVM:

```sh
./build.sh        # needs clang, lld-link, llvm-dlltool; output: out/xinput9_1_0.dll
```

## How it works

- The game reads the keyboard once per frame with `GetKeyboardState`. The mod replaces that import
  and rewrites the key table before the game sees it.
- XInput calls (controllers) are forwarded unchanged to the system `xinput9_1_0.dll`.
- Prompts, map drawing and the warp check are located in memory by byte signatures and hooked.
  If a signature isn't found (e.g. after a game update), only that feature is disabled and the log says so.
- Teleports go through the game's own warp path: a small stub at the game's warp check writes the
  target and lets the original code do the rest.

Tested on the current Steam version (Windows). Single-player only; please don't use it for
speedrun submissions or leaderboards.

## Credits

- Game data structures, several signatures and the collectible tables are based on
  [Dregu/MAXWELL](https://github.com/Dregu/maxwell) (MIT, see `THIRD_PARTY_MAXWELL_LICENSE.txt`).
- Save format reference: [apocalyptech/animalwellsave](https://github.com/apocalyptech/animalwellsave).
- ANIMAL WELL is by Billy Basso / Shared Memory, published by Bigmode. This is an unofficial fan mod.

## License

[MIT](LICENSE)
