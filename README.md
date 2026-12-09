# HF Blade

An open-source enhancement mod for *METAL GEAR RISING: REVENGEANCE* (PC, Steam). The goal is a
remaster-like experience:
- high frame rate (60–360 fps) with real-time gameplay, QTE, Blade Mode, camera and menu timing;
- 16:10, wide and ultrawide with an aspect-correct FOV, and optional supersampling;
- persistent cut debris and enemy bodies;
- a photo mode (freeze, free camera, hidden HUD);
- an experimental quick boss-weapon switch on the D-pad (off by default);
- optional PlayStation button icons for DualSense and DualShock players;
- optional cheats (infinite health, fuel cells and repair items), switchable while you play;
- a settings launcher.

> Status: **work in progress.** Confirmed in game: 120 and 360 fps, the unlocked menus, 16:10,
> supersampling, the Sundowner shield QTE, persistent bodies and debris (including objective progress
> and zandatsu), the photo mode (freeze, free camera, hidden HUD, paused audio), the boss-weapon
> switch and the cheats. Ultrawide is untested. Keep a backup of your save.

## Why the game breaks above 60 fps

The engine scales its simulation by a per-frame multiplier measured in 60 fps units. The multiplier is
clamped to the range 1.0–2.0. This lets the game slow down gracefully to 30 fps, but above 60 fps it
stays at 1.0, so the game runs too fast. The frame limiter is also hard-coded to 30 or 60 fps.

See [docs/RESEARCH.md](docs/RESEARCH.md) for addresses and evidence.

## What it does

The mod is a `dinput8.dll` proxy. It loads alongside dgVoodoo and ReShade without conflicts.

1. **Frame-multiplier clamp.** The minimum is lowered from `1.0` to `60 / TargetFPS`, which is 0.5 at
   120 fps.
2. **Frame limiter.** The game's Sleep-based 30/60 limiter is replaced with a QPC deadline limiter that
   spins for the last ~1.5 ms. Scenes the game runs at 30 fps stay at 30 fps.
   In fullscreen the game asks for a 60 Hz mode with vsync, which held it at 60 fps whatever
   `TargetFPS` was; the mod requests the screen's own refresh rate instead and, by default, turns vsync
   off so the limiter paces the game as in windowed mode (`[Display] FullscreenVSync=1` keeps vsync at
   the screen's refresh rate).

3. **16:10, wide and ultrawide (`[Display] Width`/`Height`).** The in-game "1920x1080" option is
   rendered at your screen's resolution by default, or at a size you choose, with no black bars. Examples: 1920×1200, 2560×1080, 3440×1440,
   5120×1440. The camera aspect follows the chosen size. With `VertPlusFov`, screens taller than
   16:9 get more view above and below (Vert+), wider screens keep the game's Hor+, and the 3D HUD
   layer is sized for the real height. Use fullscreen.
   - The HUD and the menus keep their 16:9 proportions in the centre of the screen (`HudAspect`), instead of
     being stretched. Markers stay on their targets, and full-screen effects still fill the screen.
   - The camera shake from hits and explosions can be reduced or turned off (`ScreenShake`).
   - Ultrawide was tested at 2560×1080 on a 16:10 screen, not on a real ultrawide monitor.
4. **Persistent debris and bodies.** The pieces of your last cuts and the bodies of the last killed
   enemies stay on the ground instead of exploding and vanishing. GEKKOs still explode as in the
   original game, because their many large pieces cost frame rate and block the way (`KeepGekko`).
5. **Photo mode (F10).** Freezes the game, hides the HUD and gives you a free camera. See
   [Photo mode](#photo-mode) below.
6. **Quick weapon switch (D-pad down, experimental, off by default).** Switches the unique (heavy
   attack) weapon to the next one you own, without opening the weapon menu (`[WeaponSwitch]`; the
   button and an optional keyboard key are configurable). It can crash the game, see Known issues.
7. **PlayStation button icons (off by default).** The game only has Xbox button icons on PC. With
   `[Display] ButtonIcons=1` (launcher page "Controller") the prompts and menus show PlayStation
   buttons instead: cross, circle, square, triangle, L1/R1/L2/R2, L3/R3, OPTIONS and CREATE. The icons
   are drawn by this project (`tools/make_button_icons.py`, preview in
   [docs/button-icons.png](docs/button-icons.png)) and written over the Xbox ones when the game loads
   its button texture; the game's files are not changed. The game reads controllers only through
   XInput, so a DualSense or DualShock still needs Steam Input (on by default for PlayStation pads in
   Steam) or DS4Windows.
8. **Cheats (off by default).** Infinite health, infinite fuel cells, and Repair Units and Electrolyte
   packs that are not used up (`[Cheats]`, launcher page "Cheats"). Saving in the launcher switches
   them on or off in the running game within about a second. See [Cheats](#cheats) below.
9. **Timing fixes above 60 fps.** Systems that count frames are brought back to real time:
   - the right-stick camera turns at the same speed at any frame rate (`CameraTurnFix`);
   - button-mash QTEs (including Sundowner's shield), Blade Mode slow motion and the Blade Mode energy
     drain (`[Fixes]`); `QteEase` (default 60%) also makes mash gauges drain slower;
   - optional, off by default: particle effects update at 60 Hz with the right time step, so blood on
     the floor lasts as long as in the original game (`EffectTimingFix=1`). The cost is that every
     effect, including sword trails and attack telegraphs, then moves at 60 Hz and trails behind the
     action; without it, some short particles such as blood fade sooner above 60 fps;
   - menu auto-repeat runs at the original rate, so one press moves one step;
   - timed slow-downs and hit-stop last as long as at 60 fps, for example the moment to enter Blade
     Mode when Armstrong throws debris (`SlowMoFix`);
   - jumps reach the same height and distance as at 60 fps (`JumpFix`);
   - frame time is measured with a double-precision timer, so long sessions do not jitter
     (`PreciseFrameTime`).

The mod checks the exe's PE timestamp and the bytes at each patch site before changing anything. If
any check fails it applies no patches and writes the reason to `hfblade.log`. Patches live only in
memory. Game files are never modified.

## Build

You need Visual Studio 2022 with the C++ x86 tools. Run `build.bat`. The outputs are
`build\dinput8.dll` (the mod) and `build\hfblade-launcher.exe` (an optional settings launcher).

On Linux, `./build.sh` builds `build/dinput8.dll` (not the launcher) with clang-cl, lld-link and Wine's
headers and import libraries.

## Install / uninstall

1. Download `HF-Blade-<version>.zip` from the [Releases](https://github.com/Tunakal/hf-blade/releases)
   page.
2. In Steam, right-click the game > Manage > Browse local files. Unzip `dinput8.dll`, `hfblade.ini`,
   `hfblade-launcher.exe` and `hfblade-banner.jpg` into that folder, next to `METAL GEAR RISING REVENGEANCE.exe`.
3. Run `hfblade-launcher.exe` to change settings, then **Save & Play**. Starting the game from Steam
   also works.
4. In the game's graphics settings pick **1920x1080** and fullscreen. The mod renders it at your
   screen's resolution (`[Display] Height=-1`, the default), so 16:10 and ultrawide screens get a full
   picture with no black bars. On a 1920x1080 screen nothing changes.

To uninstall, delete those four files (and `hfblade.log` if it is there).

To build it yourself, run `build.bat` (Visual Studio 2022 C++ tools), then `py -3 tools/make_release.py`
for the zip.

### Other mods

HF Blade checks the game's code before each patch. If something there is different (another mod, another
game version), it leaves that one feature off and writes it to `hfblade.log` instead of breaking the game.

- **[File Limit Disabler](https://www.nexusmods.com/metalgearrisingrevengeance/mods/444) (v1.2):**
  compatible. Its exe changes only a few memory-limit values and the large-address flag, none of them
  near HF Blade's patches; every HF Blade check passes on it (tested statically, 2026-12-03). The
  launcher's **Save & Play** starts the game through Steam, so with this mod save your settings in the
  launcher, then start the game with the File Limit Disabler exe as that mod describes.
- **[PC Fix by Steam006](https://community.pcgamingwiki.com/files/file/3197-metal-gear-rising-revengeance-pc-fix-by-steam006):**
  not tested. Its files don't overlap with HF Blade's, but both change the frame rate and the resolution.
  If you use both, turn off PC Fix's FPS and resolution options. PC Fix also raises the file limits, so
  you may not need File Limit Disabler with it.

## Settings

Settings live in `hfblade.ini`. An older `mgr-hfr.ini` from before the rename is copied over
automatically on first start.

- **Launcher art.** The Play page shows a banner: a Raiden drawing by the project author, under the
  project's MIT license, in `hfblade-banner.jpg` next to the launcher (without it the page shows a
  dark gradient). To use your own picture instead, put an image named
  `hfblade-launcher-art.jpg` or `.png` next to the launcher. No game art ships with this project.
- **Launcher sounds.** The opening cuts play three sword sounds that the launcher synthesizes in code,
  at a random pitch, volume and stereo position. To use your own, put `.mp3` or `.wav` files in a
  `hfblade-sounds` folder next to the launcher. The speaker button in the top bar mutes them
  (`[Launcher] Sound`). No game sounds ship with this project.
- **Launcher.** `hfblade-launcher.exe` edits `hfblade.ini`. A sidebar switches between these pages:
  - **Play:** a summary and Save & Play;
  - **Gameplay:** FPS preset (60 to 360), menu FPS, VSync, the fixes, QTE ease, debris and bodies;
  - **Display:** render size, FOV and supersampling. Supersampling (on/off, factor 1.78x or 2.25x)
    renders the game larger than the render size and shrinks it to the screen, for a cleaner image.
    NVIDIA DLDSR or AMD VSR is no longer needed for it. It can lower fps a lot (in one test, 2.25x
    on a laptop RTX 5070 Ti went from about 200 to 110 fps).
  - **Controller:** PlayStation button icons and the quick weapon switch;
  - **Photo Mode:** the controls;
  - **Cheats:** infinite health, fuel cells and repair items;
  - **Launcher:** theme, opening animation and sound;
  - **Log:** the last lines of `hfblade.log`.

  Every setting has a short description under it. The theme is Raiden's electric blue or Jetstream
  Sam's red; the cuts of the opening animation take the same colour. The first start asks which one
  you want (the Launcher page changes it later). The opening animation can be a
  flurry of cuts, a single cut or off, and has a preview button. **Save & Play** starts the game through Steam. Starting the
  game from the Steam library also works, because the mod always reads the ini.
- **In game:**
  - **F8** switches to the next FPS preset and saves it to the ini;
  - **F9** toggles between the mod and the original 60/30 fps.
- **Debris** (`[Debris] KeepLastCuts`, default 2, up to 16): the pieces of your last N cuts stay on the ground
  instead of exploding and vanishing, also when the camera looks away. Older cuts are cleaned up normally.
- **Bodies** (`[Debris] KeepCorpses`, default 3): the bodies of the last N killed enemies stay on the
  ground. So far this covers the common cyborg soldiers and one other enemy type.
  "Kill all enemies" objectives complete as soon as the last enemy is dead, even if bodies or pieces
  are still lying around. The target of a zandatsu (spine grab) still disappears as in the original
  game.
- **Photo mode** (`[PhotoMode]`): see [Photo mode](#photo-mode).
- Any other `TargetFPS` from 60 to 360 can be set in the ini. The launcher shows it as "Custom".
- Above 165 fps you need a fast CPU: the limiter mostly spins at 240–360 fps.

To see 120 fps you need a 120 Hz+ display. The frame rate can only go above your screen's refresh rate with V-Sync
off, which is the default (`FullscreenVSync=0`); check that dgVoodoo or the graphics driver does not force it on.
With `LogStats=1`, `hfblade.log` reports fps and the multiplier every 600 frames. At 120 fps the
multiplier should be about 0.5.

## Photo mode

Press **F10** during gameplay. The game freezes where it is (enemies, effects and flying pieces
included), game sounds and music pause, and the camera comes loose. Take the picture with **F12**
(Steam) or **PrtSc** (ReShade, if installed), then press **F10** again to continue exactly where
you stopped.

A menu on the left holds every setting. **Tab** (controller: **Back**) hides it, so hide it before
you take the picture: the menu, its hint bar and the grid would otherwise be in the screenshot.
With the menu open, the mouse moves a pointer; hold the right mouse button to look around.
Arrow keys or the D-pad pick a setting and change it, LB / RB (or `[` / `]`) switch pages.

- **Camera**: field of view, roll, move speed, mouse speed, invert Y, orbit, portrait (roll 90°),
  reset, and three camera slots to save and load an angle.
  - **Orbit** turns the camera around the point the game camera was aiming at when photo mode began
    (usually Raiden): W / S change the distance, A / D circle around.
- **Time**: the world stays frozen, and **Step one frame** moves it forward by 1/60 s to catch the
  moment of a cut or a spark. **Slow motion** lets it run at 5, 10, 25 or 50% instead. While it runs,
  enemies keep acting and you cannot move Raiden.
- **View**: game HUD, composition grid (thirds, golden ratio, centre) and letterbox bars
  (2.39:1, 1.85:1, 4:5, 1:1). The bars stay in the picture; the grid hides with the menu.

| Action | Controller | Keyboard + mouse |
| --- | --- | --- |
| Move | Left stick | W A S D |
| Up / down | RT / LT | Space / Ctrl |
| Look | Right stick | Mouse (menu open: hold right button) or arrow keys |
| Roll | LB / RB | Q / E |
| Zoom (FOV) | D-pad up / down | Mouse wheel, Z / X or Page Up / Page Down |
| Step one frame / slow motion | D-pad right / left | F / G |
| Faster / slower | L3 (faster) | Shift (faster) / Alt (slower) |
| Load camera slot 1 to 3 | (menu) | 1 / 2 / 3 |
| Orbit / portrait | (menu) | O / P |
| Reset roll and FOV | Y | R |
| Show / hide HUD | X | H |
| Show / hide the menu | Back | Tab |
| Exit | F10 | F10 |

With the menu open the D-pad and LB / RB work the menu instead.

Settings in `hfblade.ini` under `[PhotoMode]`:
- `Enabled`;
- `Key` (virtual-key code, default 121 = F10);
- `Menu` (show the menu when photo mode starts, default 1);
- `SpeedCmPerSec` (camera speed, default 400);
- `PauseAudio` (default 1);
- `MouseSensitivity` (percent, 10 to 400, default 100; looking slows down as you zoom in);
- `MouseInvertY` (default 0);
- `SlowMotionPercent` (5, 10, 25 or 50, default 25);
- `Grid`, `Letterbox`, `HintBar`.

The menu writes its settings back to `hfblade.ini` when you leave photo mode. The launcher's Photo Mode
page lists the main controls.

## Cheats

All cheats are off by default. Turn them on in the launcher's **Cheats** page and press **Save**.
The mod checks `hfblade.ini` about once a second, so a change applies to the running game without a
restart. Turned off, a cheat stops at once: nothing is topped up any more and items are used up again.
The mod never writes to your save; the game only saves what Raiden actually holds.

| Cheat | What it does | `[Cheats]` key |
| --- | --- | --- |
| Infinite health | Health is kept full. Hits that kill outright (falling off the map, scripted deaths) still kill. | `InfiniteHealth` |
| Infinite fuel cells | The fuel cells (Blade Mode and Ripper Mode energy) are kept full. | `InfiniteFuelCells` |
| Infinite repair items | Repair Units (health) and Electrolyte packs (fuel cells) are not used up. You need at least one to use it. | `InfiniteRepairItems` |

The Play page summary shows **Cheats: On** in yellow while any cheat is on. Each change is logged in
`hfblade.log` (for example `Cheats: health on, fuel cells off, repair items off.`).
Only tested with Raiden in the main story; the DLC characters are untested.

## Known issues / open questions

- **Antivirus:** some antivirus products quarantine the `dinput8.dll` proxy as a heuristic false
  positive, because it loads into the game and patches its memory. Kaspersky has been seen doing this.
  Build it from source if you prefer, and add an exclusion for the game folder.
- If a QTE still fails at a high frame rate, press **F9** to switch to the original 60 fps, then press
  F9 again to switch back.
- Quick weapon switch (off by default): switching shortly after a boss-weapon attack, for example
  with L'Étranger (polearm), can crash the game. Switch while idle, or use the weapon menu.
- Controller rumble is shorter, because its timer counts frames.
- Other game systems that ignore the frame multiplier may also run at the wrong speed. See the
  checklist in [docs/RESEARCH.md](docs/RESEARCH.md).
- Photo mode: mouse look does not work yet; use the arrow keys or the right stick.
- PlayStation button icons: the controls screen still shows the Xbox controller drawing.
- DualSense / DualShock: the game reads controllers only through XInput, so a PlayStation controller
  works only through Steam Input. If the game does not react to it, enable Steam Input for this game in
  Steam (right-click the game > Properties > Controller > "Enable Steam Input"). `hfblade.log` shows
  `Controllers: XInput slots 0 connected.` when the controller reaches the game.

## Problems and feedback

Open an [issue](https://github.com/Tunakal/hf-blade/issues/new/choose) and attach `hfblade.log` from
the game folder, with your graphics card, screen resolution and what happened. Two quick checks help:

- Press **F9** in game to switch to the original 60 fps. If the problem goes away, it is a frame-rate
  issue; say so in the report.
- If the game crashes, a dump in `%LOCALAPPDATA%\CrashDumps` (`METAL GEAR RISING REVENGEANCE.exe.*.dmp`)
  shows where.

Check [Known issues](#known-issues--open-questions) first. Ideas are welcome too (choose "Feature
request").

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

The launcher icon (`src/launcher/launcher.ico`) is a Raiden drawing by Tunahan, released with this
project under the same license.

## License

MIT. See [LICENSE](LICENSE).
