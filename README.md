# HF Blade

<p align="center">
  <img src="https://raw.githubusercontent.com/wiki/Tunakal/hf-blade/images/hf-blade-1-sam-badlands.jpg" width="100%"
       alt="Raiden and Jetstream Sam at sunset, a frame frozen and framed with HF Blade's photo mode">
</p>

An open-source enhancement mod for *METAL GEAR RISING: REVENGEANCE* (PC, Steam). The goal is a
remaster-like experience:
- any frame rate from 30 to 360 fps with real-time gameplay, QTE, Blade Mode, camera and menu timing;
- 16:10, wide and ultrawide with an aspect-correct FOV, and optional supersampling;
- persistent cut debris and enemy bodies, and blood stains that stay on the ground (next version);
- switches for film grain, the Ripper Mode and Blade Mode glow and screen shake;
- a photo mode: freeze, free camera with mouse look, frame step and slow motion, an on-screen menu;
- an experimental quick boss-weapon switch on the D-pad (off by default; the game stands still for a moment while the weapon loads);
- native DualSense support: adaptive triggers, haptics (USB) and PlayStation button icons;
- optional cheats (infinite health, fuel cells and repair items), switchable while you play;
- a settings launcher in 11 languages, with a Raiden (blue) or Jetstream Sam (red) theme.

**[Download](https://github.com/Tunakal/hf-blade/releases/latest)** ·
**[Wiki](https://github.com/Tunakal/hf-blade/wiki)**: installation, photo mode, every setting, troubleshooting.

"Next version" marks what is already in the code here but not in the download yet.

> Status: **work in progress.** HF Blade is still in development and isn't finished yet, so current versions may have critical bugs. I really love this
> project, and I won't leave it until it's complete.
>
> Confirmed in game: 30, 120, 240 and 360 fps, the unlocked menus, 16:10,
> supersampling, the Sundowner, Monsoon, Sam and Armstrong fights at high fps, persistent bodies and debris (including objective
> progress and zandatsu), the photo mode and its menu, the boss-weapon switch and the cheats. Ultrawide was tried at
> 2560x1080 on a 16:10 screen, not on a real ultrawide monitor. Keep a backup of your save.

## Screenshots

Taken in the game with the photo mode at 1920x1200 (16:10), with the menu hidden.

<p align="center">
  <img src="https://raw.githubusercontent.com/wiki/Tunakal/hf-blade/images/hf-blade-2-sundowner-rain.jpg" width="49%" alt="Raiden against Sundowner's shields in the rain">
  <img src="https://raw.githubusercontent.com/wiki/Tunakal/hf-blade/images/hf-blade-3-mistral-rooftop.jpg" width="49%" alt="Mistral and Dwarf GEKKOs surround Raiden on the rooftop">
  <img src="https://raw.githubusercontent.com/wiki/Tunakal/hf-blade/images/hf-blade-4-armstrong-fire.jpg" width="49%" alt="Raiden's charged slash sends Armstrong flying through the fire">
  <img src="https://raw.githubusercontent.com/wiki/Tunakal/hf-blade/images/hf-blade-5-sam-blades.jpg" width="49%" alt="Raiden and Jetstream Sam lock blades at dusk">
</p>

The settings launcher, in its Raiden and Jetstream Sam themes:

<p align="center">
  <img src="docs/img/launcher-raiden.jpg" width="49%" alt="The settings launcher in the Raiden (blue) theme">
  <img src="docs/img/launcher-sam.jpg" width="49%" alt="The settings launcher in the Jetstream Sam (red) theme">
</p>

## Install

1. Download `HF-Blade-<version>.zip` from the [Releases](https://github.com/Tunakal/hf-blade/releases/latest)
   page.
2. In Steam, right-click the game > Manage > Browse local files. Unzip `dinput8.dll`, `hfblade.ini`,
   `hfblade-launcher.exe` and `hfblade-banner.jpg` into that folder, next to `METAL GEAR RISING REVENGEANCE.exe`.
3. Run `hfblade-launcher.exe`, pick your settings, then **Save & Play**. Starting the game from Steam
   also works.
4. In the game's graphics settings pick **1920x1080** and fullscreen. The mod renders it at your
   screen's resolution, so 16:10 and ultrawide screens get a full picture with no black bars.

To uninstall, delete those four files. Updating, requirements and other mods:
[Installation](https://github.com/Tunakal/hf-blade/wiki/Installation).

**Steam Deck / Linux (Proton):** also set the game's launch options in Steam to
`WINEDLLOVERRIDES="dinput8=n,b" %command%`, so Proton loads the mod's `dinput8.dll`. Not tested by the author yet.

## Using it

- **Launcher:** `hfblade-launcher.exe` edits `hfblade.ini`. Every setting has a description under it.
  Its Play page also shows what the mod reported the last time the game started (active, or which
  check failed). The full list, with defaults: [Settings](https://github.com/Tunakal/hf-blade/wiki/Settings).
- **In game:** **F8** cycles the FPS presets, **F9** switches to the original 60/30 fps and back,
  **F10** opens the photo mode.
- **Photo mode:** the world freezes and the camera comes loose. A menu holds the camera, time and view
  settings; **Tab** (controller: **Back**) hides it before you take the picture. Controls and tips:
  [Photo Mode](https://github.com/Tunakal/hf-blade/wiki/Photo-Mode).
- **Cheats** are off by default and switch on or off in the running game from the launcher. The mod
  never writes to your save.

## Why the game breaks above 60 fps

The engine scales its simulation by a per-frame multiplier measured in 60 fps units, clamped to
1.0–2.0. This lets the game slow down gracefully to 30 fps, but above 60 fps the multiplier stays at
1.0, so everything runs too fast. The frame limiter is also hard-coded to 30 or 60 fps.

## What it does

The mod is a `dinput8.dll` proxy and loads alongside dgVoodoo and ReShade.

1. **Frame rate.** The multiplier's minimum is lowered to match the chosen frame rate, and the game's 30/60 limiter
   is replaced with a precise one. Fullscreen uses the screen's own refresh rate.
   The automatic brightness no longer makes the game wait for the graphics card (a large gain with dgVoodoo).
   The start-up logos can be skipped, and in the next version also Raiden's eye on the title screen and the credits.
2. **Timing fixes.** Systems that count frames are brought back to real time: QTEs, Blade Mode,
   slow-downs and hit-stop, jumps, parry windows, the camera, stick moves such as forward, forward + attack,
   about 2,500 timers, eases and attack decisions of enemies and the player, how far they move and how fast
   they turn, the HUD and the menus.
3. **Wide screens.** The "1920x1080" option is rendered at your screen's size with an aspect-correct
   FOV. The HUD keeps its 16:9 proportions.
4. **Effects.** Debris and bodies of your last cuts and kills stay on the ground (GEKKOs still explode), and so does
   blood in the next version. Film grain and the Ripper Mode and Blade Mode glow can be switched off, and camera
   shake can be reduced.
5. **Photo mode (F10)**, **PlayStation button icons**, the **quick weapon switch** and **cheats**.

The mod checks the exe's timestamp and the bytes at each patch site first. If a check fails it leaves
that feature off and writes the reason to `hfblade.log`. Patches live only in memory; game files are
never modified. Addresses and evidence: [docs/RESEARCH.md](docs/RESEARCH.md).

Making a moveset mod? [docs/MODDING.md](docs/MODDING.md) has notes on time above 60 fps, gravity, input, actions and the
`_seq.bxm` files.

## Known issues

- Some antivirus products flag the `dinput8.dll` proxy as a false positive. Add an exclusion for the
  game folder, or build it yourself.
- The DualSense features need Steam Input off for the game and no other controller in use. Over Bluetooth there is plain rumble
  instead of haptics. A DualShock 4 works only through Steam Input or DS4Windows.

More, with fixes: [Troubleshooting](https://github.com/Tunakal/hf-blade/wiki/Troubleshooting).

## Problems and feedback

Open an [issue](https://github.com/Tunakal/hf-blade/issues/new/choose) and attach `hfblade.log` from
the game folder, with your graphics card, screen resolution and what happened. Press **F9** in game
first: if the problem goes away at 60 fps, say so. Ideas are welcome too (choose "Feature request").

## Build

You need Visual Studio 2022 with the C++ x86 tools. Run `build.bat`; the outputs are
`build\dinput8.dll` (the mod) and `build\hfblade-launcher.exe` (the launcher). Then
`py -3 tools/make_release.py` builds the zip.

On Linux, `./build.sh` builds `build/dinput8.dll` (not the launcher) with clang-cl, lld-link and Wine's
headers and import libraries.

## Legal

This project contains no code or assets from the game. Addresses and behavioural descriptions are the
result of independent analysis for interoperability. You need your own legal copy of the game.
METAL GEAR RISING: REVENGEANCE is a trademark of Konami Digital Entertainment. This project is not
affiliated with or endorsed by Konami or PlatinumGames.

## Credits

[guidocella](https://github.com/guidocella): fullscreen above 60 fps, keyboard menu repeat and the Linux build.

The photo-mode menu uses [Dear ImGui](https://github.com/ocornut/imgui) by Omar Cornut and contributors
(MIT, `third_party/imgui/`, version 1.93.1). Its text uses the Bahnschrift font that ships with
Windows; the mod does not include a font.

The launcher icon (`src/launcher/launcher.ico`) and banner are Raiden drawings by Tunahan, released with
this project under the same license.

## License

MIT. See [LICENSE](LICENSE). The launcher's cut sounds are not covered by it: "Steel Blade Slice" 1 and 2 by
[floraphonic](https://pixabay.com/users/floraphonic-38928062/), used under the [Pixabay Content License](https://pixabay.com/service/license-summary/).
They are in the released launcher but not in this repository; builds without them play synthesized sounds.
