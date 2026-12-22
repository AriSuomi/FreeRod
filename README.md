# FreeRod

An open-source native C11 + SDL3 reimplementation of the 1989 DOS classic *Street Rod*.

FreeRod is an independent open-source reimplementation. It is not affiliated with, endorsed by, or connected to California Dreams, Logicware, or the current rights holders of *Street Rod*. A legal copy of the original DOS game data files is required to play.

## Status

FreeRod is a work in progress. Currently implemented:

- Opening screens, copy-protection question, and new game setup
- Newspaper, classified ads, and buying/selling cars and spare parts
- Garage, under-the-hood engine work, tires, transmission, paint/bodywork, and gas station
- Street (Bob's Drive-In), opponent challenges, race outcomes, save/load, and Hall of Fame
- Driving and 3D road rendering (keyboard, mouse, and joystick/gamepad input)
- PC-speaker sound and music output (music tracks, sound effects, and driving/tuning sounds, calibrated against DOSBox)
- Built-in resource viewer (`--viewer`) and optional hi-res PNG art replacement (`--mod`)

Still in progress:

- Driving verification against the original DOS version
- Future cleanup for modding, Street Rod SE data support, and optional Amiga mode

## Requirements

- Original DOS *Street Rod* data files (`Sr.exe`, `Lib1`, `Lib2`, `Hot_data`, and optionally `Hall_dat` / `HOTROD*.SAV`)
- C11 compiler
- CMake 3.21+
- `SDL3` and `SDL3_image` (with PNG support)

## Building

### Windows (MSVC, MinGW GCC, or MinGW Clang + Ninja + vcpkg)

Run from a Visual Studio x64 Native Tools Command Prompt or a shell with MinGW `gcc`/`clang` on `PATH` and `VCPKG_ROOT` set (or let `build.bat` locate Visual Studio 2022 and its bundled `vcpkg`):

```bat
build.bat
```

You can choose the compiler (`msvc`, `gcc`, `clang`) and configuration (`debug`, `release`):

```bat
build.bat release
build.bat gcc
build.bat clang release
```

For an offline build, first install the dependencies with a normal build
for that compiler. Set `FREEROD_OFFLINE=1` in the shell and run the same
commands. The build reuses the installed packages and writes to
`build/sandbox/<compiler>/`. MSVC offline builds need CMake 3.25+ for
embedded debug information. Clear the variable and rebuild normally after
changing the dependency manifest. The lint script follows the same setting.

Or invoke CMake directly using the included presets (`msvc`, `mingw-gcc`, `mingw-clang`):

```bat
cmake --preset msvc
cmake --build --preset msvc-debug
```

For MinGW GCC or Clang:

```bat
cmake --preset mingw-gcc
cmake --build --preset mingw-gcc-debug

cmake --preset mingw-clang
cmake --build --preset mingw-clang-debug
```

The executable is written to `build\<msvc|gcc|clang>\<Debug|Release>\freerod.exe` with the SDL3 DLLs copied alongside it.

### Linux / macOS (GCC or Clang + CMake)

With `SDL3` and `SDL3_image` development packages (SDL3_image built with PNG support) available to CMake, use the `gcc` or `clang` preset (or plain CMake):

```sh
cmake --preset gcc
cmake --build --preset gcc-debug
```

## Running

Place the original game files in an `original/` directory in your working directory (or pass `--data DIR`):

```sh
freerod --data original --saves saves
```

Common options:

- `--data DIR` — directory containing the original game files (default: `original`)
- `--saves DIR` — directory for saved games and `Hall_dat` (default: `saves`); the Amiga mode uses its `amiga` subfolder
- `--mod DIR` — directory with hi-res replacement PNGs (e.g. `lib1/000.png`, `lib2/...`)
- `--scale N` — initial window scale multiplier (default: `3`)
- `--render-scale N` — internal scene resolution multiplier (default: `4`)
- `--viewer` — launch the built-in resource viewer (`Left`/`Right` to browse, `Home` for title, `Esc` to quit)
- `--show N` — starting resource index in the viewer
- `--amiga` — experimental: use the Amiga version's files (`Street_Rod`, `libstart.p`, `lib.p`; default `--data` is `original/Amiga`, flat or in `SR1AMIGA_DISK1/` and `SR1AMIGA_DISK2/`). Press a key or click on the final still for the manual question, or start there with `--skip-opening`. Hover for color names. Click a color or use 1–9, 0, F1 or F2. Either answer opens the name screen when the second disk's SR_data is present. Type up to 15 characters, use Backspace to edit, and press Return or click OK to initialize a new game. New games open the newspaper. Choose Used Cars (U) or Auto Parts (P), click the side strips to turn pages, and click an ad to buy or preview the item. Only cars have a preview. Press G to enter the garage. A purchased car appears under its name. Click the newspaper on the floor to shop again. Other garage actions and Old Game currently lead to the resource viewer. Use `--viewer` to go straight there. Amiga --shot-at counts vertical blanks. The viewer selects known palettes automatically. Keys 0 through 6 override the palette and A restores automatic selection. Replacement PNGs go in `DIR/amiga/lib/000.png` etc.

Original DOS command-line switches (`1`, `nomouse`, `demo`, `auto`, `nouemem`) are also accepted.

### Repeatable PC game tests

This example runs a scripted new game and captures the garage at tick 520.

```sh
freerod --fixed-clock --seed 12345 --skip-opening --click-at 100 114 127 --keys-at 260 "ari!~~g" --shot-at 520 --state-dump garage.txt --screenshot garage.bmp --sound-log speaker.tsv
```

- `--seed N` replaces the clock value used to seed the PC random generators (decimal 0..29999). It also works with real-time play.
- `--fixed-clock` advances one simulated millisecond per event poll, defaults to seed 0 and accepts scripted input only. Give it an exit point. It skips intermediate display updates and audio playback. Use `--sound-log` to compare speaker events. WAV capture requires real-time playback.
- `--state-dump FILE` requires `--shot-at TICKS` in the PC game. It writes a text snapshot of clocks, input, random generators, inventory, driving values and saved-game memory, then exits. The BMP and sound log are optional. Compare runs with identical game data, saves and scripted inputs.

## License

Licensed under the BSD Zero Clause License (0BSD). See [LICENSE](LICENSE).
