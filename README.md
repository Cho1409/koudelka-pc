Koudelka PC
===========

### Koudelka, Sacnoth's 1999 gothic horror RPG for the PlayStation, running natively on Windows as a static recompilation, built on your PC from your own discs.

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

![Koudelka PC launcher](docs/images/launcher_home.jpg)

**No game data is included.** The launcher takes your own copy of Koudelka (US version, 4 discs), translates the game's code to C and compiles it on your computer. Nothing is downloaded during installation.

## Features

- **Native PC build.** The PlayStation executable and its overlays are recompiled ahead of time into a Windows program: 99.99% of the game runs as native code, with no emulated CPU.
- **All four discs.** Start from any disc and swap discs when the story asks, without closing the game (F10 or Ctrl+L opens the in-game menu).
- **Higher internal resolution** for the 3D models, up to 8x, with geometry correction (PGXP) and perspective-correct textures.
- **Image options:** texture and FMV filters, dithering control, CRT filter and scanlines. The pre-rendered backgrounds stay in their original 4:3.
- **Enhanced audio:** high-quality SPU interpolation and a master volume.
- **Memory cards** in the standard 128 KB format, with automatic backups every time you press Play and one-click restore.
- **Save states and rewind:** F5 saves the exact moment anywhere, Shift+F5 loads it, F7 opens the slots, and F8 rewinds (turn Rewind on in Saves).
- **Fast forward:** hold Tab, or press F9 to turn it on and off (speed setting 2x to 5x; the real gain depends on the PC).
- **Keyboard and controller remapping**, with analog dead zone, plus rebindable game hotkeys.
- **Problem reports:** each session writes `KoudelkaPC_log.txt`, and About > Create report packs the log and diagnostics into a .zip.
- **Recomp Achievements:** started from [RecompLauncher](https://recomplauncher.com), the game reports achievements (story progress, the first battle, levels, battles won). Cheats, save states and rewind make the session Casual.
- **RetroAchievements (casual):** sign in on the launcher's Saves page and the USA release earns the [Koudelka set](https://retroachievements.org/game/11369) on your RetroAchievements profile, with a notice in the game for each unlock. RetroAchievements allows recomps in casual mode only. Your password is never stored, only a sign-in token in the game folder. RetroAchievements support powered by RetroAchievements (retroachievements.org).
- **Mods:** psxrecomp mod packages can be turned on and off from the launcher.
- **Launcher in five languages:** English, Brazilian Portuguese, Japanese, Russian and Simplified Chinese.

## What you need

- Windows 10 or 11, 64-bit.
- Your own copy of **Koudelka**, as disc images: `.cue`/`.bin` or `.chd`. Every release works; all four discs must be of the same one.

| Release | Disc 1 (required) | Disc 2 | Disc 3 | Disc 4 |
|---|---|---|---|---|
| USA | SLUS-01051 | SLUS-01100 | SLUS-01101 | SLUS-01102 |
| Europe (English) | SLES-02897 | SLES-12897 | SLES-22897 | SLES-32897 |
| France | SLES-02898 | SLES-12898 | SLES-22898 | SLES-32898 |
| Germany | SLES-02899 | SLES-12899 | SLES-22899 | SLES-32899 |
| Italy | SLES-02900 | SLES-12900 | SLES-22900 | SLES-32900 |
| Spain | SLES-02901 | SLES-12901 | SLES-22901 | SLES-32901 |
| Japan | SLPS-02460 | SLPS-02461 | SLPS-02462 | SLPS-02463 |

Discs 2 to 4 are only needed to play past the previous disc. The European releases run at 50 Hz, as on a PAL console. The built-in cheats are for the USA release; on the others only infinite items and the stopped timer work.

- About 4 GB of free disk space during installation.

## Installing

1. Download the [latest release](https://github.com/Cho1409/koudelka-pc/releases/latest) and extract it to a folder you can write to (not `Program Files`).
2. Run `Koudelka Launcher.exe`. On the first run it opens the **Install** page.
3. Choose your disc 1 image, or press **Find the discs in a folder...** to pick the folder that holds your images: the launcher finds the four discs by their serial, whatever the file names. Later, the **Discs** page can point the game to another folder the same way, with no copying.
4. Press **Install**. The launcher copies the discs, recompiles the game with the bundled compiler and assembles the game folder. This takes 5 to 15 minutes.
5. When it finishes, press **Play**.

### With RecompLauncher

Koudelka PC ships a `recomplauncher.json`, so [RecompLauncher](https://recomplauncher.com) can install it in one click: pick your disc images on its setup screen, it checks the serials and runs the same recompilation (`Koudelka Launcher.exe --prepare`), then **Play** starts the game directly (`--play`). Graphics and sound options show on the game's page there, and your memory cards are backed up after every session. RecompLauncher installs every new release for you; the launcher has no updater of its own.

Without a window:

```
"Koudelka Launcher.exe" --install "D:\Games\Koudelka (USA) (Disc 1).cue"
```

The install log is written to `setup\install.log`.

### Saves and settings

Everything stays in the game folder.

| File | What |
|---|---|
| `saves\card1.mcd`, `card2.mcd` | Memory cards (the game saves only in rooms marked **[S]**) |
| `saves\backups\` | Automatic card backups (the 20 most recent per card) |
| `saves\<bios>\state_*.pst` | Save states (tied to the build: keep your real progress on the memory card) |
| `settings.toml` | Graphics, sound, rewind and fast-forward speed |
| `config.ini` | Game hotkeys (`[KeyMap]`) |
| `KoudelkaPC_log.txt` | Log of the last session (`.prev.txt` is the one before) |
| `keybinds.ini`, `input.ini` | Keyboard and controller |
| `launcher.ini` | Boot disc, language and launcher options |
| `mods\` | Mod packages and their state |

## The launcher

| Page | What it does |
|---|---|
| Home | Play, with a summary of the boot disc, memory cards and resolution |
| Discs | Boot disc and disc status |
| Saves | Memory card contents, backups, restore and import; save states and rewind |
| Graphics | Renderer, window, internal resolution, filters, presets and HD pack switches |
| Sound | Volume and enhanced audio |
| Controls | Keyboard and controller remapping, game hotkeys, fast forward |
| Cheats | GameShark / Action Replay codes for the US version, applied in game |
| Mods | Mod packages |
| HD Packs | Build 2x or 4x backgrounds and 15, 30 or 60 fps movies from your own discs |
| About | The project, versions, folders, problem report and credits |

The language selector is at the bottom of the sidebar.

On **HD Packs**, choose **Simple (no AI)** to build backgrounds offline. AI upscaling needs Real-ESRGAN and 30/60 fps movies also need RIFE. These optional Vulkan tools are separate from the game. The launcher downloads them from their GitHub releases only when you click **Download**, and checks the SHA-256 before installing. No game images or movies are included or downloaded.

Use **Graphics** to switch packs on or off. Both use OpenGL. You can cancel a build and run it again with the same options to reuse finished work. After loading a save state, the HD background appears at the next camera change.

![Graphics page](docs/images/launcher_graphics.jpg)

## Known issues

- Cheats apply from the next game start. Codes that rewrite game code only work when the build has an equivalent for them (Infinite Items & Ammo and Stop Game Timer do); the rest are skipped.
- Swapping discs before the game has started (BIOS screen) restarts the game with the chosen disc instead of opening the lid, because the console BIOS stops on a lid opening while it reads the disc.
- Windows SmartScreen may warn about the unsigned launcher. Choose "More info" and "Run anyway".

## Reporting problems

Open an [issue](https://github.com/Cho1409/koudelka-pc/issues) with what happened and the disc you were on. In the launcher, **About > Create report** makes a .zip in `reports\` with the game log, settings, memory cards and the last diagnostics session (never the disc or BIOS); attach it. For installation problems, attach `setup\install.log`. Please do not attach game files, disc images or memory cards with copyrighted content.

## Building it yourself

Requirements: Git, Python 3.12 or newer, and the psxrecomp clang toolchain (CMake, Ninja, clang).

```
git clone --recursive https://github.com/Cho1409/koudelka-pc.git
cd koudelka-pc
python psxrecomp/tools/title.py build --project-root . --mode release --disc "Disc/Koudelka (USA) (Disc 1).cue" "--cmake-arg=-DPSXRECOMP_BIOS_STEMS=OpenBIOS"
```

For another release, stage its config first with `python tools/region.py europe` (or `france`, `germany`, `italy`, `spain`, `japan`; `usa` restores the committed files) and pass that release's disc 1.

Run the tests with `powershell -ExecutionPolicy Bypass -File tools\test.ps1` (add `-Game` for a smoke test with your own disc). CI runs the same checks without any game data.

The launcher lives in `tools/launcher` and the player package is made by `tools/launcher/package.py`. Developer notes (in Portuguese) are in [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md), [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) and [docs/RE_NOTES.md](docs/RE_NOTES.md).

## Credits

- [psxrecomp](https://github.com/RetroPortingToolKit/psxrecomp) and recomp-ui by RetroPortingToolKit: the recompiler and runtime.
- [SDL3](https://github.com/libsdl-org/SDL), [Dear ImGui](https://github.com/ocornut/imgui), [libchdr](https://github.com/rtissera/libchdr), OpenBIOS (from the PCSX-Redux project), [Recomp Achievements](https://github.com/elripalda/RecompAchievements) (with rcheevos and cJSON).
- Inspired by [Dino Crisis - Modern Edition](https://github.com/Rotmill/Dino-Crisis-Modern-Edition), [Parasite Eve PC](https://github.com/khasinski/parasite-eve-pc) and [Dragon's Crown Pro PC](https://github.com/saulob/dragons-crown-pro-pc).

Koudelka PC is a free, open-source project made for the community and developed in my free time.

## AI disclosure

Much of this project's code, tooling and documentation was written with the help of AI coding assistants (Claude Code). The launcher backgrounds were generated with AI for this project.

## License

The project's own files are under the [MIT License](LICENSE). The psxrecomp framework is under the PolyForm Noncommercial License 1.0.0, and other third-party parts keep their own licenses (see each submodule).

Koudelka is a trademark of its respective owners. This is a non-profit fan project, not affiliated with or endorsed by SNK, Sacnoth or Sony. The game you install contains code recompiled from your own discs: do not share or sell it.
