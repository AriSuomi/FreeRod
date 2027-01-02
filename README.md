# FreeRod

An open-source native C11 + SDL3 reimplementation of the DOS and Amiga versions of *Street Rod*.

FreeRod is an independent open-source reimplementation. It is not affiliated with, endorsed by, or connected to California Dreams, Logicware, or the current rights holders of *Street Rod*. A legal copy of the original game data for the version you want to play is required to play.

## Status

FreeRod is a work in progress. Currently implemented:

- Opening screens, copy-protection question, and new game setup
- Newspaper, classified ads, and buying/selling cars and spare parts
- Garage, under-the-hood engine work, tires, transmission, paint/bodywork, and gas station
- Street (Bob's Drive-In), opponent challenges, race outcomes, save/load, and Hall of Fame
- Driving and 3D road rendering (keyboard, mouse, joystick/gamepad, and touch input)
- PC-speaker sound and music output (music tracks, sound effects, and driving/tuning sounds, calibrated against DOSBox)
- Amiga graphics, music, sampled sound effects, driving, races, and saved games
- Mixed mode: Amiga graphics and sound with the DOS version's rules, driving, and saved games
- Built-in resource viewer (`--viewer`) and optional hi-res PNG art replacement (`--mod`)

Still in progress:

- Driving verification against the original DOS version
- Future cleanup for modding and Street Rod SE data support

## Requirements

- Original *Street Rod* files for either DOS or Amiga (see [Running](#running))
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

The executable is written to `build/<gcc|clang>/<Debug|Release>/freerod`.

#### Building SDL3 from source

Some distributions, such as Linux Mint 22.3, have no SDL3 packages. On Debian,
Ubuntu, and Mint, first install the build tools and the headers SDL needs for
window and sound support:

```sh
sudo apt install build-essential cmake git ninja-build pkg-config \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev \
  libxfixes-dev libxss-dev libxtst-dev libxkbcommon-dev \
  libwayland-dev wayland-protocols libdecor-0-dev \
  libegl-dev libgl-dev libgles-dev libdrm-dev libgbm-dev \
  libasound2-dev libpulse-dev libpipewire-0.3-dev \
  libudev-dev libdbus-1-dev libpng-dev
```

Then, in a directory outside FreeRod, build SDL3 and SDL3_image and install
them into `~/.local`:

```sh
git clone --depth 1 -b release-3.4.22 https://github.com/libsdl-org/SDL.git
cmake -S SDL -B build-sdl -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build-sdl
cmake --install build-sdl

git clone --depth 1 -b release-3.4.10 https://github.com/libsdl-org/SDL_image.git
cmake -S SDL_image -B build-sdl-image -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$HOME/.local" -DCMAKE_PREFIX_PATH="$HOME/.local" \
  -DSDLIMAGE_VENDORED=OFF -DSDLIMAGE_AVIF=OFF -DSDLIMAGE_JXL=OFF \
  -DSDLIMAGE_TIF=OFF -DSDLIMAGE_WEBP=OFF
cmake --build build-sdl-image
cmake --install build-sdl-image
```

Finally, tell CMake where to find them when configuring FreeRod:

```sh
cmake --preset gcc -DCMAKE_PREFIX_PATH="$HOME/.local"
cmake --build --preset gcc-debug
```

### Android

The Android app is in `android/`. Open that folder in Android Studio, or build it with the Android SDK (platform 36, CMake 3.22.1 and NDK 28.2.13676358) and JDK 17 or later:

```sh
cd android
./gradlew assembleDebug
```

The build downloads the official SDL3 and SDL3_image packages. The app is written to `android/app/build/outputs/apk/debug/app-debug.apk` and needs Android 5.0 or later.

On the first start, choose the folder or ZIP file with your *Street Rod* files, or the files themselves; the app copies them. With the files of both versions, it also offers mixed mode. Tap to click. While driving, buttons for steering, gas, brake and gears appear at the sides. The on-screen keyboard opens where the game asks for a name or a number, and Back is `Esc`.

### iPhone and iPad

The app is in `ios/` and needs iOS 15 or later. Build it on a Mac with Xcode and CMake 3.28 or later:

```sh
cmake --preset ios
open build/ios/FreeRod.xcodeproj
```

In Xcode, choose the `freerod` scheme and your iPhone, choose your team under *Signing & Capabilities* of the `freerod` target, and run it. A free Apple ID is enough, but the app then has to be installed again every 7 days; its files and saves stay. If Apple does not accept the identifier `io.github.arisuomi.freerod`, configure with your own: `cmake --preset ios -DFREEROD_BUNDLE_ID=com.example.freerod`. `-DFREEROD_TEAM=...` keeps your team when the project is configured again.

The *iOS app* workflow on GitHub also builds the app, without a signature, as `FreeRod-unsigned.ipa`. A tool that signs apps with your own Apple ID, such as Sideloadly or AltStore, can install it.

The app works like the Android one: import your *Street Rod* files on the first start, and tap to click. There is no Back button, so an `ESC` button is shown while driving in the DOS version and mixed mode, where it ends a cruise, and, with `OK`, beside a text field. There it first puts away the keyboard, which can cover buttons of the game such as *Old Game*; tap the field to get it back.

## Running

The same executable runs both versions, and a mix of the two. Paths are relative to the working directory.
Use `--data DIR` to override the data directory for the selected version.

### DOS (default)

Put `Sr.exe`, `Lib1`, `Lib2`, and `Hot_data` in `original/`. Existing
`Hall_dat` and `HOTROD*.SAV` files are optional.

```sh
freerod
```

### Amiga

Extract the files from both Amiga disks into `original/Amiga/`. You can put
them all in that directory or keep the two disk folders shown below.

| Folder | Files |
| --- | --- |
| `SR1AMIGA_DISK1/` | `Street_Rod`, `libstart.p`, `srl0.wave`, `srl1.wave`, `srl.ins`, `srl.env`, `msr.note` |
| `SR1AMIGA_DISK2/` | `lib.p`, `SR_data` |

```sh
freerod --amiga
```

For a custom location, point `--data` at the directory containing the files
or both disk folders. For example, to play with PAL timing (50 Hz) instead
of the default NTSC timing (60 Hz), run:

```sh
freerod --amiga --data games/Amiga --pal
```

Press a key or click on the last opening screen to reach the manual question.
Use `--skip-opening` to start there directly. Hover over a color to see its
name, then click it or press `1`–`9`, `0`, `F1`, or `F2`.

- **Audio** — Use `--no-music` to keep sound effects without music or `--tune N` to select a tune (1–4).
- **Viewer** — Run `freerod --amiga --viewer`. Press `0`–`6` to override the palette or `A` to restore automatic selection.
- **Captures** — In Amiga mode, `--shot-at` counts vertical blanks.

### Mixed mode

Mixed mode has the graphics, music, and sound effects of the Amiga version and
the rules, driving, and race pace of the DOS version. It needs the files of
both versions, in the folders described above.

```sh
freerod --amiga-looks
```

- `--data DIR` is the folder with the DOS files and `--amiga-data DIR` the one with the Amiga files.
- Games are saved in the DOS format in the `mixed` subfolder of the saves directory. You can copy DOS saves (`HOTROD*.SAV`, `Hall_dat`) into it. Do not copy mixed mode saves back to the DOS version: mixed mode has more car colors.

### Common options

- `--data DIR` — game files (default `original/` for DOS or `original/Amiga/` for Amiga)
- `--amiga-data DIR` — Amiga files for mixed mode (default: `original/Amiga/`)
- `--saves DIR` — directory for saved games and `Hall_dat` (default: `saves`); the Amiga mode uses its `amiga` subfolder and mixed mode its `mixed` subfolder
- `--mod DIR` — directory with hi-res replacement PNGs (e.g. `lib1/000.png` or `lib2/000.png` for DOS and `amiga/lib/000.png` for Amiga and mixed mode)
- `--scale N` — initial window scale multiplier (default: `3`)
- `--render-scale N` — internal scene resolution multiplier (default: `4`)
- `--viewer` — launch the built-in resource viewer (`Left`/`Right` to browse, `Home` for title, `Esc` to quit)
- `--show N` — starting resource index in the viewer
- `--version` — print the version and exit (also shown in the window title)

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

FreeRod is released into the public domain under [The Unlicense](LICENSE).
