# Mac and Windows apps

Source of the two apps that ask for the player's ROM, apply the patch and run the game. Licensed under the GNU GPL version 2 ([LICENSE](LICENSE)). The game artwork, logo and patch are not covered by that license.

- `mac/`: Swift. Build with `zsh mac/build_app.sh` (macOS Command Line Tools).
- `windows/`: C++17, SDL3, Dear ImGui. Cross-compiled on a Mac with mingw-w64 by `zsh windows/build_win.sh`.

## Files you must provide

They are not in this repository. Paths are relative to this folder:

| File | What it is |
|---|---|
| `roms/cv3.nes` | your original ROM, with header |
| `CV3_CV1_todas_as_fases.nes` | the patched ROM |
| `mac/vendor/nestopia_libretro.dylib` | Nestopia core for macOS (universal) |
| `windows/vendor/nestopia_libretro.dll` | Nestopia core for Windows x86-64 |
| `windows/vendor/sdl3/` | SDL3 3.4.22 development package for mingw |

The scripts were written for the author's machine, so SDK paths may need adjusting.

## Third-party software

- **Nestopia** (GPL-2.0), run as a libretro core: source at [libretro/nestopia, commit d071ee07c39b](https://github.com/libretro/nestopia/tree/d071ee07c39b5501bb7de5122beae05e11649fc6)
- **Dear ImGui** (MIT), **miniz** (MIT), **stb_image** (MIT / public domain): in `windows/vendor/`
- **SDL3** (zlib): [libsdl.org](https://www.libsdl.org)
- **Playfair Display SC** (OFL): license in `windows/res/OFL-playfair.txt`
