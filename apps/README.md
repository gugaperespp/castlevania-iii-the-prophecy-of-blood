# Mac, Windows and Linux apps

Source of the apps that ask for the player's ROM, apply the patch and run the game. Licensed under the GNU GPL version 2 ([LICENSE](LICENSE)). The game artwork, logo and patch are not covered by that license.

- `mac/`: Swift. Build with `zsh mac/build_app.sh` (macOS Command Line Tools).
- `windows/`: C++17, SDL3, Dear ImGui. Cross-compiled on a Mac with mingw-w64 by `zsh windows/build_win.sh`.
- `linux/` (beta): the same C++ source as `windows/`, packaged as an x86-64 AppImage. Built inside a [Lima](https://lima-vm.io) virtual machine with Podman by `zsh linux/build_linux.sh`.

## Files you must provide

They are not in this repository. Paths are relative to this folder:

| File | What it is |
|---|---|
| `roms/cv3.nes` | your original ROM, with header |
| `CV3_CV1_todas_as_fases.nes` | the patched ROM |
| `mac/vendor/nestopia_libretro.dylib` | Nestopia core for macOS (universal) |
| `windows/vendor/nestopia_libretro.dll` | Nestopia core for Windows x86-64 |
| `windows/vendor/sdl3/` | SDL3 3.4.22 development package for mingw |
| `linux/vendor/nestopia_libretro.so` | Nestopia core for Linux x86-64 |
| `linux/vendor/SDL3-3.4.22.tar.gz` | SDL3 source release |
| `linux/vendor/appimage-runtime-x86_64` | [AppImage type 2 runtime](https://github.com/AppImage/type2-runtime/releases) |

The scripts were written for the author's machine, so SDK paths may need adjusting.

## Third-party software

- **Nestopia** (GPL-2.0), run as a libretro core: source at [libretro/nestopia, commit d071ee07c39b](https://github.com/libretro/nestopia/tree/d071ee07c39b5501bb7de5122beae05e11649fc6)
- **Dear ImGui** (MIT), **miniz** (MIT), **stb_image** (MIT / public domain): in `windows/vendor/`
- **SDL3** (zlib): [libsdl.org](https://www.libsdl.org)
- **DejaVu Sans** (Linux package only): [dejavu-fonts.github.io](https://dejavu-fonts.github.io)
- **Playfair Display SC** (OFL): license in `windows/res/OFL-playfair.txt`
