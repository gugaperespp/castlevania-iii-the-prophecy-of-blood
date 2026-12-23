<p align="center"><img src="images/logo.png" alt="Castlevania III - The Prophecy of Blood"></p>

<p align="center"><a href="README.pt-BR.md">Leia em português</a> · <a href="https://prophecyofblood.pages.dev/en/">Website</a> · <a href="../../releases/latest">Download</a></p>

**Castlevania III - The Prophecy of Blood** is a complete hack of *Castlevania III: Dracula's Curse* (NES) that tells a new story and brings elements of the first two NES games into the third.

In 1476, Trevor Belmont sets out to face Dracula while carrying memories of a battle he has not yet fought. Awake, he crosses Transylvania through the stages of Castlevania III. Asleep, he explores a castle built from the stages of the first Castlevania.

| | | |
|---|---|---|
| ![Forest](images/1-forest.png) | ![Caverns](images/2-caverns.png) | ![Statues](images/3-statues.png) |
| ![Sunken city](images/5-sunken-city.png) | ![Swamp](images/6-swamp.png) | ![Death in the graveyard](images/7-graveyard.png) |
| ![Save slots](images/4-slots.png) | ![Map](images/8-map.png) | ![Chapel](images/9-chapel.png) |

## What is new

The original gameplay is preserved: movement, jumps, weapons, stages and branching paths work as they always did. Around them:

- Stages based on the first Castlevania, placed between those of Castlevania III
- Sypha, Grant and Alucard can all travel with Trevor; switch heroes with SELECT
- Characters to talk to and scenery inspired by Castlevania II
- New rooms and painted screens that use the MMC5's extended attributes
- 5 relics, 20 books and 30 artifacts to find
- Three save slots with automatic saving, and a map for returning to cleared stages
- English and Portuguese, selected at startup

## Download

Everything is on the [Releases page](../../releases/latest). **No ROM is included.** You need your own `Castlevania III - Dracula's Curse (USA).nes` (CRC32 `ED2465BE` without header, `7CC9C669` with header).

| File | For |
|---|---|
| `...-Mac.zip` | macOS 13 or later, Apple Silicon and Intel |
| `...-Windows.zip` | Windows, 64-bit |
| `...-Linux.zip` | **Beta.** Linux, 64-bit (x86_64), from 2022 or later |
| `...-Patch-IPS-BPS.zip` | Emulators and flash carts |

The apps ask for your ROM once, check it, apply the patch and start the game. They support keyboard and USB controllers, video filters and full screen.

**Linux (beta):** extract the ZIP and open the `.AppImage`. If it does not start, allow it to run as a program in the file properties. It has only been tested in a virtual machine, not yet on a real PC or a Steam Deck, so [reports](../../issues) are very welcome.

**Using the patch:** apply the `.bps` with [Rom Patcher JS](https://www.marcrobledo.com/RomPatcher.js/) or Floating IPS. The game uses mapper 5 (MMC5) with 1 MB PRG + 1 MB CHR, so it needs an emulator with good MMC5 support, such as Mesen or Nestopia. On a real console, use an EverDrive N8 Pro; the original EverDrive N8 does not support a game this large.

## About the Japanese soundtrack

*Akumajou Densetsu* uses Konami's VRC6 chip for its extra sound channels, while this hack is built on the MMC5, the chip of the US version, which the new painted screens depend on. A cartridge can use one or the other, never both, so the Japanese music can't be added. The original US soundtrack is kept.

## Reporting a bug

Open an [issue](../../issues) with the stage shown in the HUD (for example, `BLK 3-0A`), what happened, how you are playing, and a screenshot. A save state from your emulator helps a lot. Please do not attach ROMs.

## Source code

[`apps/`](apps) has the source of the Mac, Windows and Linux apps. The source of the hack itself is not published because it contains material from the original games.

## Credits

Concept, story, direction and playtesting: **GUGASP** (Brazil). Made with AI assistance for code and painted screens, and played for about 90 hours before release. Found a bug? Please [report it](../../issues).

Emulation in the apps: [Nestopia](https://github.com/libretro/nestopia) (GPL-2.0).

This is a fan project, not affiliated with or endorsed by Konami. Castlevania is a trademark of Konami.
