# MGR:R high-frame-rate research log

Target: *METAL GEAR RISING: REVENGEANCE* (Steam, PC), `METAL GEAR RISING REVENGEANCE.exe`

| Property | Value |
|---|---|
| SHA-256 | `7174741f46ab4c222304b0f1b9291a2281d53368016347e65d2ea404ff07ad34` |
| Format | PE32, x86, image base `0x400000` |
| Size | 26,347,008 bytes |
| PDB reference | `PRJ_020.pdb` (not shipped) |

All addresses below are virtual addresses for this exact build. Other builds will differ.
This document describes behaviour in our own words. It does not reproduce decompiled game code.

Tools: Ghidra 12.1.4 through REA (static analysis only). Nothing below has been confirmed at runtime yet.

Labels used in the tables:
- **Observed**: read directly from the binary.
- **Inferred**: a reasonable reading of what was observed, not yet tested at runtime.
- **Unknown**: still open.

---

## 1. Timer primitives (observed)

| Address | Role |
|---|---|
| `0x00df8110` | Timer init. Runs once. Calls `timeBeginPeriod(1)`, stores the QPF frequency and a start QPC, and precomputes a "ms per tick" float at `0x01dd4f14`. |
| `0x00df81d0` | Returns elapsed time since init as **float milliseconds**. |
| `0x00df8230` | Returns elapsed time since init as **int64 ticks**. |
| `0x00df8260` | Returns the "ms per tick" float (`0x01dd4f14`). |

Import addresses (IAT): `Sleep` `0x015fd1bc`, `QueryPerformanceCounter` `0x015fd1b0`,
`QueryPerformanceFrequency` `0x015fd1ac`, `timeGetTime` `0x015fd2ec`, `timeBeginPeriod` `0x015fd2f0`.

## 2. Frame limiter (observed)

| Address | Role |
|---|---|
| `0x00f97f90` | Present wrapper. Calls `IDirect3DDevice9::Present` (vtable +0x44). |
| `0x00f98000` | Current time in **thirds of a millisecond** (ticks × ms-per-tick × 3, rounded). |
| `0x00f98070` | **Limiter.** Calls Present, then waits until `now - last >= budget`. While waiting it calls `Sleep((budget - elapsed) / 3)`. Afterwards it stores `last = now`. |
| `0x01f206ec` | `budget` (uint32, unit: 1/3 ms). |
| `0x01f206f0` | `last` frame timestamp (same unit). |
| `0x00f98ad0` | **SetFrameRate(mode)**: if `mode == 1` the target is 1/30 s, otherwise 1/60 s. Sets `budget = round(t × 1000 × 3)`, which is **100** (30 fps) or **50** (60 fps). Also stores `mode` at `0x01f206d0`. |
| `0x00f9b2b0` | Renderer/device init. Sets the initial budget the same way. Also contains the resolution table and the 1280×720 UI scale. |

Callers of SetFrameRate: `0x00a52510` (main loop, called every frame), plus `0x00d4f6f0`, `0x00d502b0`,
`0x00d503e0`, `0x00d504f0` (**unknown**; probably cutscene/movie paths that switch to 30 fps).

For 120 fps the limiter budget must be **25** (8.33 ms). Note that the main loop calls SetFrameRate every
frame, so overwriting `0x01f206ec` once is not enough. Either SetFrameRate itself must be hooked or the
values it computes from must be changed.

The limiter's `Sleep` granularity is about 1 ms (`timeBeginPeriod(1)`). At 120 fps that leaves a
noticeable amount of jitter. A replacement limiter should spin-wait for the last ~1 ms.

## 3. Main loop (observed)

`0x00a52510` loops forever. One iteration does the following:

1. Calls `0x00e03970` on the object at `0x01be93b0` (see §4). The first argument is 1 when variable
   timing is allowed and 0 otherwise. Flags in `0x01bea060` / `0x01bea064` decide which. The second
   argument is `1.0f`.
2. Calls `SetFrameRate(mode)`. The mode comes from flags in `0x01bea060`, `0x01bea064` and `0x01bea084`.
3. Runs game update and render calls (not yet mapped).
4. Calls `0x00f9d650`, which is the limiter (`0x00f98070`) followed by the next stage.

The game simulation therefore advances **once per loop iteration**.

## 4. Frame multiplier: the key finding (observed + inferred)

The object at `0x01be93b0` has RTTI linking it to `cSlowRateUnit`. Its update function `0x00e03970`
computes a per-frame **multiplier** stored at `+0x7c`, which is absolute address **`0x01be942c`**:

- It measures the real frame time in ms, averaged over its update count (`+0x84` and `+0x90`).
- It sets `mult = measured_ms × scale`, where `scale` is the float at `+0x88` (`0x01be9438`). Scale is
  set at runtime. **Inferred:** it is ≈ 0.06, so that 16.67 ms gives 1.0.
- It clamps the result. If `mult < 1.0`, then `mult = 1.0`; the 1.0 comes from an inline `FLD1` at
  `0x00e03a07`. If `mult > 2.0`, then `mult = 2.0`; the 2.0 is read from the constant at `0x0163b740`
  (bytes `00 00 00 40`).
- When variable timing is disabled (argument 1 = 0), `mult` is set directly to argument 2, which is `1.0`.

About 185 code locations read `0x01be942c`. In the sample we looked at, the pattern is
`timer -= mult`, a frame-count timer measured in 60 fps units.

**Inferred consequence.** The engine already supports variable frame times between 30 and 60 fps
(multiplier 1.0–2.0). Above 60 fps the multiplier is held at 1.0, so the simulation advances one full
60 fps step per rendered frame. At 120 fps the game runs at **2× speed**.

**Candidate fix.** Lower the minimum clamp from 1.0 to about 0.5 (for 120 fps) and set the limiter
budget to 25.

**Unknown.**
- Do systems that do *not* read `mult` (fixed per-frame increments, animation frame stepping, physics
  substeps, input sampling, scripted timers) behave correctly at multiplier 0.5?
- Is `+0x88` constant, or does it change with the "slow rate" (Blade Mode / slow-motion)?
- Are there other places that assume `mult >= 1` (for example integer truncation of `mult`)?

## 5. Other strings (observed)

`DrawFrameRateType` (`0x016cf80c`), `MotionFrameRateType` (`0x016cf82c`) and `ProgressFrameRateType`
(`0x016cf840`) appear as event/parameter names. They are **not yet traced**, but they may control
per-scene draw and motion rates. `framerate_n` / `framerate_d` belong to the CRI movie header, which is
not relevant here.

## 6. Environment notes

The game loads `D3D9.dll` (dgVoodoo → D3D11) and `dxgi.dll` (ReShade) from its folder in the
author's setup. The mod therefore loads as a `dinput8.dll` proxy (the exe imports `DINPUT8.dll`).

## 7. PoC patches (implemented, `src/dllmain.cpp`)

| Site | Original bytes | Patch |
|---|---|---|
| `0x00e03a07` | `D9 E8 D8 56 7C` (`FLD1; FCOM [ESI+0x7C]`) | `JMP` to a stub that runs `FLD [minMult]; FCOM [ESI+0x7C]`, then returns to `0x00e03a0c`. The x87 stack depth and the flags are unchanged. |
| `0x00f98070` | `55 8B EC 83 E4 F8` (limiter prologue) | `JMP` to a replacement limiter. It calls the Present wrapper `0x00f97f90`, then waits for a QPC deadline at `TargetFPS`, or at 30 fps when mode `0x01f206d0 == 1`. |

SetFrameRate is left alone. Its budget variable is only read by the original limiter, which is now
bypassed.

Guards: the PE `TimeDateStamp` must be `0x52E76F3A` and the original bytes above must match.
`0x00f97f90` must also read `A1 <0x01F206D4 + delta>`. Otherwise no patches are applied.

**ASLR:** the exe has `DYNAMIC_BASE` set (DllCharacteristics `0x8140`) and loads at a random base,
for example `0x005F0000`. All addresses are rebased by `delta = base - 0x400000`, and signatures that
contain absolute operands are compared after relocation. The first in-game run failed precisely
because of this. `tests/check_signatures.py` starts the exe **suspended**, so no game code runs, then
checks the relocated signatures and terminates the process.

Verified offline: the DLL builds as x86 and exports `DirectInput8Create`. In a non-game process the
call is forwarded to the system DLL (`S_OK`) and the wrong exe is rejected. **Not yet run in-game.**

## 8. First in-game run (2026-11-05, Tunahan)

Observed in `mgr-hfr.log` (now `hfblade.log`):
- Gameplay runs at a steady `fps=120.0`.
- `mult` stays between 0.500 and 0.506.
- `scale` (`0x01be9438`) is exactly `0.06`, which confirms the inference in §4.
- The 30 fps mode (`mode=1`) appears with **both** multiplier paths: `mult=2.000` on the variable path
  and `mult=1.000` on the fixed path.

Player report:
- Gameplay feels much smoother.
- Menus stayed at 30 fps. This was expected, because the limiter honoured mode 1.
- **Button-mash QTEs cannot be completed.**
- **Quickly repeated presses of the same button are not recognised.**

Simple QTEs work.

## 9. Input path (observed)

| Address | Role |
|---|---|
| `0x00ddb430` | Per-frame input poll: XInput pads, then keyboard, then mouse. |
| `0x00ddb350` | Calls `XInputGetState` for 4 pads into `0x01dd05f0` (stride 0x38). A rumble timer at `+0x2c` counts down **one per frame**. |
| `0x00dda900` | Rumble output (`XInputSetState`). |
| `0x00dd9670` / `0x00dd9710` | DirectInput keyboard (256-byte state at `0x01dd06f8`) and mouse. |
| `0x00ddaac0` | Pad device update (vtable `0x00ddafe0`). Computes four masks: hold `[0]`, trigger `[1]` = rising edge, release `[2]`, and repeat `[3]`. The repeat counter `[0xb]` counts **frames** against a delay at `0x01dd05bc` and an interval at `0x01dd05b8`, both set at runtime. |

Edge detection is frame-rate independent, so the press-detection problem must sit in a higher layer.
**Hypothesis (unverified):** the game logic uses input windows or mash-gauge decay counted in frames
that ignore the multiplier, so they shrink to half their real-time length at 120 fps. Menu auto-repeat
also speeds up 2× (frame-counted repeat). The higher input layer is reached only through virtual calls
and has not been traced yet.

## 10. Patches added after the first run

| Site | Original bytes | Patch |
|---|---|---|
| `0x00e039a9` | `DD D8 DD D9 D9 44 24 10` (`FSTP ST0; FSTP ST1; FLD [ESP+0x10]`) | Same instructions plus `FMUL [fixedScale]`, then `JMP 0x00e039b1`. `fixedScale = 30 / MenuFPS`, so the fixed path keeps its per-second rate when the 30 fps mode is unlocked. Replaced by the real frame time: see 29. |

- The limiter now uses `MenuFPS` in mode 1.
- A hotkey (`ToggleKey`, default F9) switches between HFR and the original 60/30 fps behaviour at
  runtime. This is the stop-gap for QTEs.
- On every timing-state change the mod logs the flag words `0x01bea060`, `0x01bea064` and
  `0x01bea084`. The goal is to tell which state the menus, QTEs and cutscenes use.

Second run (`evidence/run2`):
- Menus show `mode=1`, `timing=variable` and `f084=02600140` (bit 0x200000 set), running at
  `fps=120.0` with `mult=0.500`, so the time step is correct.
- The F9 toggle works.

## 11. 16:10 display (static; offsets verified against the exe)

These findings come from a delegated static pass. I re-checked every patch-site byte against the file.

- Resolution index: field 0 of `Documents\MGR\SaveData\GraphicOption` (read by `0x009c7a20` into
  `0x01b6efb0`). Indices 0..5 map to 800x600, 1024x768, 1280x720, 1366x768, 1680x1050 and 1920x1080.
- In fullscreen the backbuffer already matches the desktop size (`GetSystemMetrics` →
  `0x018ce9ac/b0`). The black bars come from two places:
  - the internal render target uses the option's size (1920x1080);
  - the final blit `0x00a3a790` recomputes a 16:9 letterbox itself.
- The engine camera `0x00de5aa0` (and its constructor `0x00da8390`) loads a hard-coded 16:9 aspect
  from `0x016c3078`. UI cameras and 2D ortho already use the render width/height. The HUD scale floats
  `0x018da490/494` are written but never read.

| Site | Original | Patch |
|---|---|---|
| `0x016ebf1c` (.rdata) | `00 00 87 44` (1080.0, mode table entry 0 height) | `Height1920` as a float |
| `0x00a30eb9` | `B8 38 04 00 00` (index 5 height) | `B8 <Height1920>` |
| `0x016c3078` (.rdata) | `39 8E E3 3F` (16/9) | `1920 / Height1920` |
| `0x00a3a8ce`, `0x00a3a868` (blit) and `0x00f9b9fc`, `0x00f9b9a9`, `0x00f9d5c6`, `0x00f9d56f` (init/reset) | `2B C7` / `2B C6` (`SUB EAX,reg`, the bar size before `SHR 1`) | `31 C0` (`XOR EAX,EAX`), which gives offset 0 and full size |

Expected result: the vertical FOV stays fixed, so the image is undistorted but slightly narrower
horizontally than 16:9 (Hor−). Unknowns:
- FMV / pre-rendered movie aspect (it may stretch);
- the mouse Y mapping;
- post-FX tables built from the render size;
- other projection callers `0x00985e30`, `0x00d1e1e0`, `0x00f43bb0`;
- windowed mode, which keeps a 1280x720 window, so use fullscreen.

**Width / ultrawide (2026-11-07).**
- The "1920x1080" slot width comes from two places:
  - the mode-table float at `0x016ebf20` (1920.0); entries are (w, h, 0) triples built at `0x00f9b5c7`;
  - `MOV EAX,0x780` at `0x00a30eaa` (index 5).
- Both are now patched to `[Display] Width`.
- The UI resolution index `0x01b6efb0` is only rewritten for exact widths 800/1024/1280/1366/1680/1920
  (`0x009c5330`); other widths keep index 5, so the 3D UI eye distance still assumes H=1080.
- FOV rule per call site (the return address identifies it):
  - world cameras: `tan` × (16/9)/aspect only when aspect < 16/9; wider screens are already Hor+;
  - the two 3D UI calls (`0x00cacb8d`, `0x00cacc2d`): `tan` × H/1080. Since 0.1.4 also the two calls that
    rebuild the same camera (`0x00d1e43e`, `0x00d1e47c`); before, they got the world factor, which magnified
    the UI at heights other than 1080 and 1200 (seen at 2880x1800 on the title screen).
- Not done:
  - the 2D HUD is still mapped per axis (`x·W/1280`), so it stretches on ultrawide;
  - FMV aspect: see 26b.

**Vert+ FOV (added after the fourth run).** The perspective builder `0x00ddccc0` is cdecl
`(out, fov, aspect, near, far, 0, 0)`. It computes `cot(fov × 0.5)` (constant `0x01646bc0` = 0.5) as
the Y scale and divides by the aspect for X, so `fov` is the full **vertical** FOV in radians. With
aspect 1.6 the horizontal view shrinks (Hor−), which looks like a zoomed-in 16:9 image. The mod
redirects all 9 calls (`0x00985f6c`, `0x00a28128`, `0x00a460f6`, `0x00cacb8d`, `0x00cacc2d`,
`0x00d1e43e`, `0x00d1e47c`, `0x00de5b18`, `0x00f43cfb`) to a stub. When the aspect equals the patched
one, the stub replaces the FOV with `2·atan(tan(fov/2) · (16/9)/aspect)`, then tail-jumps to the
builder. Other aspects pass through unchanged.

**HUD at 16:10 (static, delegated; fuller notes in `evidence/hud_notes-2026-11-06.md`).**
Fourth run report: many HUD elements are shifted.
- UI code maps the virtual 1280x720 space to pixels one axis at a time (`x·W/1280`, `y·H/720`), so the
  2D layer is stretched 11% vertically at 1200 but stays anchored.
- The misplacement comes from the 3D UI camera. It is built by `0x00cacbf0` (perspective call
  `0x00cacc2d`, aspect = W/H). Its eye distance comes from a table at `0x00cad430`, indexed by
  **width only**. For 1920 the table holds −10.5 = `1080 · 0.005 / tan(fov/2)`, which assumes H=1080,
  so at H=1200 the layer is magnified 1.11× around the screen centre and edge elements drift outward.
- The Vert+ hook already covers this call. Widening `tan(fov/2)` by `(16/9)/1.6 = 1200/1080` gives the
  same visible height as moving the eye to −11.667, so no separate patch is needed (inferred; not yet
  tested in game).
- Still open:
  - elements sized uniformly from the height (`0x00cc42d0`, `0x00cc4300`, and `0x00efd280` when flag
    0x100000 is clear) are 11% too wide;
  - a true centred 16:9 HUD band would mean squeezing clip-space Y in the UI projections `0x00cacc90`,
    `0x00cacbd0` and `0x00cacc70`, plus remapping the scissor and hit tests.

Third run (2026-11-06, player report): 16:10 works. At 120 fps, mash QTEs need about 2× faster
mashing, but they work after pressing F9 to switch to 60 fps. Blade Mode slows time less at 120 fps.
The timing state does not change during QTEs or Blade Mode.

## 12. Button-mash QTEs (static, delegated; I verified the bytes)

There is no shared mash routine. Each enemy has its own state code, but they use the same idioms:
each press adds to a value, and every update removes a fixed amount from it, ignoring the
multiplier.

- **Speed struggles** (Em0600 / pc60 code, probably EXCELSUS and others):
  - each press: `[+0x920] += 0.15`, clamped to at most 2.0;
  - each update: `FSUB [0x0163CCE0]` (0.01), clamped to at least 0.5;
  - sites `0x005ac120`, `0x005ac5b3`, `0x005aeea5`, `0x00840ac9`, `0x008410fa`.
  - **Patch:** point the FSUB operand at a mod float `0.01 × mult`. The shared 0.01 constant itself is
    left unchanged.
- **Sundowner's shields, second cause (2026-12-20, GitHub issue 4: still hard at 240 fps):** his side of the QTE is `0x0058f4e0`. While the
  gauge `+0x920` is full it adds the step `+0x910` to `+0x928` (`0x0058f859`) and the QTE is won above 5.0. One press fills the gauge for
  one frame only, so it took 6 presses at 60 fps and 21 at 240. The time limit `+0x924` is real time and was right.
  - **Patch** (`QteFix`): that `FADD` adds `step / mult`, so each press counts the same at any rate. Confirmed in game by the player (2026-12-20).
- **EM0130/0131 finish QTE** (`EM013x_FINISHQTE_RENDA`):
  - the gauge decrements by one per frame at `0x006127b7` (`DEC [ESI+0x948]`);
  - a 300-frame timeout increments at `0x00612782` (`INC [ESI+0x94C]`);
  - a variant also increments at `0x00611ba4`.
  - **Patch:** `CALL` stubs that add or subtract whole 60 Hz ticks, accumulated from the multiplier
    (0 or 1 per frame at 120 fps).
- Grab-escape QTEs count presses and have no decay, so they are unaffected.
- **Ease (fourth run).** With the fix active the player still found mash QTEs harder at 120 fps.
  `[Fixes] QteEase` (percent, default 80) scales both decays (the float gauges and the `0x948`
  counter) while HFR is on. Timeouts stay in real time. One possible cause is that some presses are
  lost when a consumer runs only on 60 Hz ticks; this is unverified.
- Fifth run: still hard at 80%, and the player did not say which QTE. Observed for EM013x RENDA at
  `0x00612788`: the press test reads the global pad-0 trigger `0x01b7b914 & 0x40` directly, every
  update. A press adds `15 − int((g+15)·c)` and skips that frame's decrement. Presses are therefore
  not frame-gated in that QTE.
- The input path is polled every frame. Task `0x00a4d130` runs `0x00a1e8a0`, which updates the pads
  and copies them to `0x01b7b910 + n·0x30`.
- **Sundowner shield QTE (root cause found).** The player identified the QTE: Raiden jumps on
  Sundowner and mashes X to pry the shields apart. Em0310 (Sundowner; class found through RTTI, vtable
  `0x0167a1bc`) runs a tug-of-war at `0x00584c22`:
  `g = clamp01(g + (pressed ? dt·[esi+0x938] : −dt·[esi+0x93c]))`, where `dt = [esi+0x910]` is the
  per-frame time step. A press is a single-frame trigger, so at 120 fps each press adds half as much
  while the decay stays real-time. That is exactly the "mash 2× faster" symptom.
  - **Patch:** `0x00584c3d` `D8 8E 38 09 00 00` → `fmul [esi+0x938]; fdiv [mult]` (press adds the
    60 fps amount).
  - **Patch:** `0x00584c4b` `D8 8E 3C 09 00 00` → `fmul [esi+0x93c]; fmul [ease]`.
  - A scan for the same idiom (trigger test, then `fmul` by dt and `fadd`) across `.text` found no
    other gameplay site. The other hits are debug tweak code.
- The default ease is now 60%. A diagnostic, `LogInput=1`, logs the per-second game trigger count
  next to rising edges computed from the hold mask, to check whether presses are lost.
- **Not covered:** mash code that reads input through other paths (Sundowner and Armstrong are
  unconfirmed). There is also no root cause yet for "rapid repeated presses not recognised".

## 13. Blade Mode / slow motion (static, delegated; I verified the bytes)

- `0x01be93b0` is the slow-rate manager. Its per-frame cascade `0x00e087f0` computes group rates as
  `mult × slow × base`. The getter is `getRate` `0x00e049b0` (thiscall, no stack args, result in ST0).
  Blade Mode is driven from `0x00bc27a0` and started by `0x00b85350`, which sets the world target to
  0.01 or 0.025.
- **Cause 1** (observed code, inferred effect): 17 sites set an animation speed to `X / getRate()`.
  The intent is to cancel the world slow-down so a synced animation plays at full speed. Because the
  rate already contains `mult`, the division cancels the frame-rate scaling too, and these animations
  run 2× fast at 120 fps.
  - **Patch:** redirect each `CALL` to a stub that returns `getRate() / mult`. This is identical at
    60 fps.
  - Sites: `0x005cc9b8`, `0x005cd009`, …, `0x005cebfd` (15 sites), `0x008ce295` and `0x00ae44c7`.
- **Cause 2** (observed): the slow-mo ramp `inter += (target − inter) × k` runs once per frame, at
  `0x00bc285a` (world) and `0x00bc287c` (player).
  - **Patch:** `k × mult`, a first-order approximation of `1 − (1 − k)^mult`. At 120 fps the ramp is
    about 8% slower than exact.
- **Cause 3** (observed; reported in game on 2026-11-07 as "the energy bar empties too fast in Blade
  Mode"): the energy drain.
  - Every Blade Mode state calls `0x00bf24f0` once per frame. It checks the `GAME_` flags at
    `0x01bea090`:
    - bit `0x80000000` is the single-bar mode;
    - bit `0x2` is `GAME_MUGEN_ZANGEKI` (id 30, mask `0x80000000 >> id`; flag getter `0x00416d50`).
  - It then subtracts `vfunc[0x3B0]() × [player+0x338C]` from the fuel cells with
    `SubEnergy` `0x00bc3000`. The cells are 24-byte entries at `[player+0x3820]`: value `+4`, max
    `+0xC`.
  - There is no time step, so the bar drains twice as fast at 120 fps. By contrast, the Ripper Mode
    drain at `0x00c10513` already multiplies by the player's step `[+0x910]`.
  - The DLC characters use the same code at `0x00877147` and `0x008b8457`.
  - **Patch:** at all three sites, the `FMUL dword [ESI+0x338C]` (`D8 8E 8C 33 00 00`) becomes a
    `CALL` to a stub that also multiplies by `min(mult, 1)`.
- Also seen, not patched: the Blade Mode cut-angle smoothing `0x00be2b54`.
  - It eases the plane angle `[player+0x3F8]` toward the stick angle by k = (stick magnitude)² per
    frame (`0x00bb5fa0`).
  - At full tilt it snaps, so only partial tilts react faster at 120 fps.
- **Cause 4** (reported 2026-11-14: in the Armstrong fight the slow-down when he throws debris ended
  before Blade Mode could be entered): timed per-unit slows and hit-stop count whole frames, so they
  lasted half as long at 120 fps.
  - Slow-rate units, two copies of the same code (`0x00e0896c` in the cascade `0x00e087f0`, and
    `0x00e061b6`): a hold counter `+0x24` (rate forced to 1.0 while it runs) and a duration `+0x20`
    (rate `+0x14` until it reaches 0).
  - The world slow / hit-stop timer `0x00c238e0`: a delay `+0xA0`, then the world rates
    (`0x00e03a70`, groups 0..2) are set to `+0x98` for `+0x9C` frames.
  - **Patch** (`[Fixes] SlowMoFix`, default 1): the six `DEC`s subtract `g_ticksSlow`, the whole
    60 Hz ticks of this frame above 60 fps (0 or 1 at 120 fps), and 1 per frame otherwise, so the
    30 fps mode is unchanged.
- **Cause 5** (reported 2026-12-18: the final Armstrong QTE runs far too fast in Blade Mode; fixed, confirmed in game by the player):
  - Event `0x5e`: player actions `0x126` (`0x005b3df0`), `0x127` (`0x005ace80`) and `0x129` (`0x005b4790`, the last Blade Mode),
    with matching states on Armstrong's side.
  - 15 sites set an animation speed to `1.0 / [esi+0x910]`. That field is the stored `getRate()` (mult x slow), so this is cause 1
    again, on a copy: 2x at 120 fps, 6x at 360.
  - The slow-down before each cut is held while `[player+0x40a4]` is above 0, and the button is only taken in that window.
    It drops by 1.0 per frame at `0x005b403f`, `0x005b42c3` and `0x005b4a34`, so it ended early.
  - **Patch** (`BladeModeFix`): the 15 `FDIV`s become a `CALL` to a stub that multiplies by mult first; the three `FSUB`
    operands point at `g_camScale` (mult, or 1.0 with F9).
  - The same window counter is at 37 more sites (other enemies, bosses, DLC characters). Since 2026-12-20 all of them are in real
    time (`InstallBladeWindows`): 36 `FSUB [1.0]` operands, and `0x0050aa23`, which takes its 1.0 from ST1, through a `CALL`.
    `0x004d084c` already subtracts mult. Not yet tested in game.
- **Cause 6** (player's recording, 2026-12-18: Armstrong's attack with the lifted wreck hits before Blade Mode at about 240 fps,
  and works at 60; fixed, confirmed in game by the player): Em0700 actions `0x20015` (`0x005b1c30`) and `0x20016` (`0x005b21f0`).
  - `0x005b1fe8`: position += `[esi+0x1720..0x172c]` (0.5 units long) once per frame while the player is not in Blade Mode.
  - `0x005b2773`: position += that vector x 0.024 (`0x01643120`) once per frame while he is.
  - Neither reads the step, so he arrives fps/60 times too early.
  - **Patch** (`BladeModeFix`): the first block becomes a `JMP` to code that scales by `g_camScale`; the `FLD` of 0.024 points at
    `0.024 x g_camScale`.

- **Cause 7** (static, 2026-12-20; found while reading GitHub issue 4; confirmed in game by the player): the slow-down on entering Blade Mode.
  - `0x00be4e62` (Raiden), `0x0089b265` (Sam) and `0x008ccba9` (Wolf) set the world target to `getRate() * [player+0x4078]`.
    getRate includes mult, and the cascade `0x00e087f0` multiplies by mult again: the world ran at 1/2 of the intended speed at
    120 fps, 1/4 at 240, and 2x at 30.
  - **Patch** (`BladeModeFix`): the three `CALL`s go to the stub of cause 1 (`getRate() / mult`).
  - This makes the world too slow, not too fast, so it does not explain the fast camera in that report.

## 14. Persistent debris (static, partly delegated; hook bytes verified by me)

Goal: keep the pieces of the last N cuts instead of letting them explode and vanish.
Pieces disappear through three paths:

1. **Object debris lifetime.** `BehaviorDebrisBase` update `0x005dda00` (vtable `0x0164393c`, slot
   0x13). `BehaviorDebrisObject` `0x005dde10` calls it.
   - Age is a float at `+0x884`, in seconds.
   - Lifetime L: 3 s for enemy classes, 6 s, or 10/15/30 s depending on the graphics option.
   - The piece fades for 2 s before L and is deleted at L.
   - `+0x928 ≠ 0` skips the whole block.
2. **Enemy-part debris.** `BehaviorDebrisActor` `0x005de4e0`, `BehaviorDebrisEmActor` `0x005ddfb0`
   and `Em0010DebrisActor` `0x005e6620` have their own update. Age `+0x884` grows; the fade starts
   at `[+0x8f0]` and the piece is deleted a little later.
3. **Group explosion.** `DebrisExplodeManager` (`0x01b36a60`) has 12 slots of 0xB0 bytes.
   - The group id at slot `+0x14` is the piece's `+0x83c`; 0 means no group.
   - The countdown is checked in `0x00942d90`. When it ends, `0x0093eee0` runs the explosion and
     `0x0093e740` deletes every piece in the group.
   - Parameters come from `debrisExplodeParameter.bxm`.
4. **Reducer.** `DebrisManager` force-fades one piece (`0x005d9560`) when more than 90 exist. Pieces
   with priority `+0x524 < 0` are skipped.

**Patches** (`[Debris] KeepLastCuts`):
- A "cut event" is a run of new pieces (age < 0.05 s) that appear within 0.3 s of each other. The mod
  keeps a ring of the last N events (piece pointers and group ids). Pointers are compared but never
  dereferenced.

| Site | Original | Patch |
|---|---|---|
| `0x005dda84` | `39 9E 28 09 00 00 0F 85 72 03 00 00` | Protected → priority −1 and age `+0x884` := 0, then the original test and the full update. This covers the fade/delete and the explosive-piece timer (`age ≥ [+0x900]`). |
| `0x005ddfbe`, `0x005de4ee`, `0x005e662e` | `CALL 0x00a8b7f0` | Call it, then hold age `+0x884` at 0 for protected pieces. |
| `0x00942dca` | `8D 44 24 10 50` | Skip the slot while its group belongs to a protected event. Once the event is released, the group explodes on the next frame. |
| `0x005d9560` | `56 8B F1 83 BE 80 08 00 00 00` | Return immediately for protected pieces. |

**Not covered:**
- FastDie pieces (deleted on their first update);
- explosive pieces from the explosion table (`+0x890`);
- the chain explosion `0x0093f4e5`;
- other debris classes (Armor `0x005dab60`, Slider `0x005de340`, ZangekiBonus `0x005de1e0`).

**Pieces out of view (2026-12-07, static; not yet tested in game).** A player reported that pieces vanish as soon as
the camera looks away. A model's bytes `+0x470`, `+0x471` and bit 7 of `+0x472` say "not visible" per view.
- `0x009403a0` deletes every grouped piece with `+0x470` set. Raiden's Blade Mode code calls it (`0x00bf1ac0`), and so
  does that of the two DLC characters.
- The pieces' own updates delete them when no view shows them (`0x005ddd03` with flag `+0x894`, `0x005de026`,
  `0x005de6cc`, `0x005e680b`). The mod only held their age, so kept pieces were deleted too.
- `0x0093ed00` deletes a group with a cut-off enemy part after 60 frames, if `slot+0x0C` is 0.
- **Patch:** those six delete calls skip kept pieces. The call to `0x00940450` in the cyborgs' vanish (`0x00b3479f`)
  skips kept groups. Pieces of a zandatsu target or GEKKO are still deleted.

**Up to 16 cuts (2026-12-07; not yet tested in game).** A kept group holds its `DebrisExplodeManager` slot.
`0x00942e00` registers a new piece in its group's slot or in an empty one, and quietly does nothing when all 12 are
taken. Zandatsu looks groups up in the slots (`0x00611560`, `0x00941450`), so a full table could affect newly cut
enemies. With more than 8 in use, the mod empties the slot of the oldest kept group before the manager's update
(`0x00a54607`): list count `[+0x10]+8` = 0, then the game's own slot reset `0x00941d30`. Its pieces stay.

`LogDebris=1` logs events, group ids and releases.

Seventh run: enemies still exploded shortly after landing. The log showed skipped cut ids, releases
with "0 pieces" and lost log lines. The cause is that the debris updates run on several game worker
threads at the same time and raced on the unprotected ring.
- **Fix:** an SRW lock around all ring access, plus a lock in `Log()`.
- Group ids are now re-read on every frame, because a piece may join its group after its first
  update.
- `LogDebris` logs each new thread that updates debris.

Eighth run: bodies stay, but some pieces hung in the air. The first version jumped to the epilogue, which skipped the rest of the update, physics and transform included, so pieces froze where they spawned. Fix: hold the age at 0 and let the update run.

Performance note (sixth run, from the log): at `TargetFPS=165` the game held 105–161 fps, so 165 is
not stable natively on this machine. The multiplier tracked the real frame time correctly.

### 14b. Kept pieces asleep in the air (memory read + static, 2026-12-11)

Pieces cut in Blade Mode sometimes stayed in the air for good (with `KeepLastCuts`).
- **Observed** in the paused game (read-only `ReadProcessMemory`): the 17 rigid bodies of the hanging pieces are one *inactive*
  Havok island (world `[0x01885d20]`, inactive list `+0x34`), velocity 0, last stepped at 40.14 s of world time. The world was at 48.73 s.
- **Cause:** Havok counts sleep in steps, and the game does one step per frame, `0x00931170(rate)`, dt = rate / 60.
  - Body: counter byte at motion `+9`; every 4th step (and every 16th) it compares the position with a reference. A few checks below
    2 cm (8 cm) make the body inactive. Three copies: `0x011e8a1f`, `0x011e9389`, `0x011e99cd`.
  - World: counter `+0x32f` and the flags `+0x32d`, `+0x32e`. Two copies: `0x011b31ae`, `0x011be08c`.
  - Blade Mode runs the world at 0.01 or 0.025, so falling pieces do not move 2 cm in those steps. Higher frame rates shrink the step
    further. The original game has the same weakness, but deletes the pieces soon after.
- **Patch** (`physsleep.inl`): the counters advance only when 1/60 s of game time has passed since the last count. Unslowed at 60 fps
  this is the same as the original.

### 14c. Blue stripes on kept pieces and bodies (memory snapshots + model files, 2026-12-11)

- **Observed:** when a limb's armour breaks, the game hides the armour meshes and shows extra layers on top of the normal ones. On Em0170:
  `CG_Larm_EFD02_DEC`, `CG_hontai_EFD00_DEC` and so on, one after another while the player hit it, until the enemy was blue.
- **Observed** in all 281 `em*.dat` files: every model with the `cnm21_SbXXX` material has meshes named `..._EFD.._DEC`, and no model has such
  names without it. Other `_DEC` meshes are normal decals.
- Runtime mesh table: object `+0x320`, 0x70 bytes each, count `+0x324` (int16). `+0x38` bit 0 = shown, `[+0x60]+0x40` = name.
- Cut pieces (and the `BehaviorEmBody` models of dead enemies) inherit the shown layers. The original game deletes them soon after.
- **Patch** (`cutmarks.inl`): outside Blade Mode, the `_EFD` layers are hidden on kept pieces, and on body models whose debris group has only
  kept, dead enemies. Blade Mode = the physics rate (14b) is below half of the frame multiplier.

## 15. Persistent enemy bodies (static, delegated; call sites verified by me)

Fuller notes are in `evidence/corpse_notes-2026-11-06.md`.

- All Em*/Et* classes derive from `BehaviorEmBase` (vtable `0x0163fa54`).
- There is no shared corpse timer. Each type has death states and its own **vanish** function, which
  plays the explosion or vanish effect and sound, cleans up debris and hides the body. The object is
  deleted (`0x009fdde0`) 180 frames later.
- **Em0010** (cyborg soldier):
  - death states `0xb0000` (`0x00b3f320`), `0xb0001`, `0xb0002` (fallback, `0x00b3f940`) and
    `0xc0003` (`0x00b359e0`);
  - vanish `0x00b346d0` (thiscall(int), `RET 4`).
- **Em0030:** vanish `0x00b67710` (thiscall, `RET`), called when the death animation ends.
- `EmSet` (`0x01c78cb0`) does not count bodies with `+0x6BC ≠ 0`, so waves and enemy-count triggers
  keep working.
- `EnemyManager` caps live enemies at 128.

**Patch** (`[Debris] KeepCorpses`, default 3, up to 8):
- The 7 vanish call sites (`0x00b3f668`, `0x00b3f8c7`, `0x00b3f9b8`, `0x00b35aba`, `0x00b6d1ef`,
  `0x00b6d3ee`, `0x00b6dba6`) call stubs instead.
- For the last N bodies a stub:
  - skips vanish;
  - rewinds the death step `+0x61C` so the same code calls it again next frame (step := 2 or 0, or
    undo the following `INC` / `ADD EBX`);
  - sets `+0x6BC = 1`.
- When a body is pushed out of the ring, its next call goes through, so it explodes and is deleted
  as usual.
- Skipped bodies: special deaths (`Em0010 +0xDD4 & 0x100`) and instant vanishes (`Em0030 +0xA50 == 0`).
- The ring is locked, and pointers are only compared.

**Alerts and scripted waves (2026-11-14, playthrough).** With 8 kept bodies the rising platform
section never brought its enemies and the alert stayed at 99.99. Em0010's vanish `0x00b346d0` ends
with combat bookkeeping that the skipped call also skipped: `0x00c4d1a0` (ECX = `0x01beb908`, args
`[+0x4F0]` handle, 0) sets the enemy's entry `+0x34` to 0 in the combat manager's list, and `0x00b2e550`
(ECX = enemy) makes the player drop it as a target (`vfunc 0x25c(-1,0,0)`). CorpseKeep now does both
once when a body starts being kept. The flags vanish also sets (`+0x4E4`, `+0x168C`) are left alone,
because the death states may read them.

**Not covered yet:**
- other enemy types (Em0060/0070/0080/0100/0120/0190/0221, the DLC clones), which have their own
  vanish functions;
- kill-volume removal (`0x00b35560`).

### 15b. Kept bodies and pieces vs. objectives, and zandatsu

First photo-mode test (2026-11-07): some "kill all enemies" objectives never completed, and after a
zandatsu the grabbed enemy's pieces hung in the air.

**Objectives**
- Layout of the EmSet update `0x00ca7b20`:
  - set = `0x01c78cb0 + 0x20 + s·0x7170`;
  - group G = set `+ 0x40 + g·0x660`;
  - slot = G `+ 0x30 + k·0x40`.
- `slot+4` holds the enemy's debris group id. Every frame, each slot is checked with `0x0093db40`
  ("does a debris group with this id exist").
- G+0x654 ("finished, debris included") is set only when no slot still has a group and G+1 (all
  waves done) is set. The `cCondEnemy*FinishDebris*` conditions read G+0x654.
- Kept bodies (vanish skipped) and kept pieces never release their group, so these objectives were
  stuck.
- **Patch:** at `0x00ca7bfb` (`39 5C 24 14 75 0F`) the `JNE` is NOPed, so G+0x654 is set as soon as
  G+1 is.
  - It is applied only when KeepLastCuts or KeepCorpses is on.
  - Vanilla waits a few seconds for the pieces to explode first.

**Zandatsu**
- On entering a cut-and-grab state, the player calls `0x00941450` (DebrisExplodeManager, thiscall,
  `[esp+4]` = the target's group id).
- In vanilla, the pieces are deleted when the grab ends: the enemy's vanish calls `0x00940450`.
- **Patch:** an entry detour at `0x00941450` (`51 53 55 56 57 8D 69 50`) records those group ids.
  Pieces and bodies of a recorded group are no longer kept, so they vanish as in vanilla.

**EXCELSUS** (2026-11-14, player request)
- Em0600 is Metal Gear EXCELSUS (vtable `0x0167793c`, written only by its constructor at `0x00aac310`,
  `C7 06 <vtable>`). Its fight cuts very large pieces.
- **Patch:** that instruction goes through a stub that records the object. While the object still
  has the Em0600 vtable (guarded read; base destructors overwrite it), `DebrisOnPiece` does not take
  new pieces, so they explode and vanish as in vanilla. Bodies are unaffected.

**GEKKO** (2026-11-13, player request)
- Em0030 is the GEKKO (the exe has the string `em0030_gekko`). It is large: cut, it breaks into many
  pieces, which cost frame rate and block the way when kept.
- Its death handler `0x00b6cfb0` calls vanish `0x00b67710` when the death animation ends; vanish plays
  the explosion and deletes the enemy's debris groups through `0x00940450`.
- `[Debris] KeepGekko=0` (default): CorpseKeep lets Em0030 vanish, and an entry detour at `0x00b67710`
  (`D9 EE 56 83 EC 08`) records the GEKKO's group `[+0x83C]` like a zandatsu group first, so its kept
  pieces are released and explode with it.
- Not covered: the DLC/VR clones Em8030 and Emc030 have their own vanish functions.

## 16. Photo mode (static, delegated; hook bytes verified by me)

Fuller notes are in `evidence/photo_*.md`.

**Freeze**
- Bit 31 of `0x01bea070` is the game's own "stop world" flag. Script actions set it at `0x00c87c6a`
  and clear it at `0x00c87d0a`.
- The scene update `0x00a54490` tests it at `0x00a54574` and `0x00a5474c`. When set it skips AI and
  battle managers, the object phases, the slow-rate cascade and the Havok step. Rendering and the
  camera tick keep running.
- In the camera update, only the virtual state update is skipped (`0x00dd1c5e`). `0x00dd03e0` still
  runs and calls `0x00db8090`.
- The mod sets the bit on entry and re-asserts it every frame, because scene init rewrites the dword.
  On exit it restores the saved bit.
- Zeroing the multiplier alone would produce NaN (`mult / getRate()` sites), so it is not used.

**Input**
- The pad copy `0x00a1e8a0` calls a disabled hook, `0x00df7c00` (`xor eax,eax; ret`), at
  `0x00a1e8a7`. When that call returns non-zero, the game zeroes all pads.
- The call is redirected to a stub that returns 1 while photo mode is on. After exit the stub keeps
  returning 1 until the buttons are released.
- The mod reads the controller itself through `XINPUT1_3!XInputGetState`, and the keyboard through
  `GetAsyncKeyState`.

**Camera**
- `cCameraApp::UpdateMatrices` `0x00db8090` is the common path for gameplay, cutscene and Blade Mode
  cameras.
- At `0x00db8097` it calls the view builder `0x00db7e00`. The mod replaces that call with a stub that
  writes into the main camera `0x01bea1d0`:
  - eye `+0x1b0`, target `+0x1c0`, up `+0x1d0` (with our roll);
  - FOV `+0x94`;
  - game roll `+0x4f0` = 0.

  The stub then tail-jumps to the original, so view, projection, view-proj and the frustum all match.
- Conventions: Y-up, right-handed (D3DX LookAtRH / PerspectiveFovRH), metres. Forward =
  (−sin y·cos p, sin p, −cos y·cos p).
- The FOV is restored on the first frame after exit. The game rewrites eye, target and up from its
  own copies each frame.

**HUD**
- The render-queue executor `0x00f9ae10` runs on the render job. At `0x00f9ae76`
  (`8B 48 0C 8B 40 08`) a stub skips the phase-1 draw items of UI layers 0x3e, 0x60, 0x61, 0x66, 0x67
  and 0x69. Begin and end callbacks still run.
- Layer 0x66 holds the map/objective marker. It was found in game on 2026-11-13 with the layer hunt
  (M / N in photo mode), which hides one more layer that drew while the HUD was hidden and logs each step.
  `[PhotoMode] HideLayers` adds more layers without a rebuild.
- **Mouse look** (works, tested 2026-12-09). The game polls the mouse at `0x00dd9710`, inside the pad
  copy and before the photo-mode pad gate: `GetDeviceState(0x14, 0x01dd06d0)` fills a `DIMOUSESTATE`
  (c_dfDIMouse, non-exclusive and foreground, relative axes, so lX/lY/lZ are this poll's deltas). The poll
  ends at `0x00dd97e7` with `C7 05 <0x1dd07f8> 01 00 00 00 C3` (valid flag = 1, return). A stub there
  adds lX/lY/lZ to counters and zeroes the state for the game while photo mode is on; the photo tick
  drains the counters each frame. Look: 0.12° per count × `MouseSensitivity`% × (FOV / entry FOV), so it
  slows when zoomed in; the wheel changes the FOV by about 8% per notch; `MouseInvertY`.
  Two earlier methods failed. Cursor deltas re-centred every frame made the camera jump, because the game
  also moves and clips the cursor. Raw input on a message-only window received nothing (2026-11-13): a
  process has one raw-input target window per device type, and DirectInput 8 already holds the mouse.
  That thread was removed in 0.1.2. The layout (always-on look, wheel = FOV) follows common PC photo modes
  and free-camera tools such as Otis_Inf's.
- World layers, post effects and fades (0x65, 0x68) are untouched.

**On-screen menu** (added 2026-12-09, `src/photoui.cpp`)
- **Drawing.** Dear ImGui with its DX9 renderer draws into the back buffer right before the game's
  Present wrapper (`LimiterHook`, the thread that calls Present).
  - The device is `[0x01f206d4]`.
  - Around the draw we keep a `D3DSBT_ALL` state block and restore render target 0, the depth buffer
    and the viewport by hand.
  - We turn off `D3DRS_SRGBWRITEENABLE`, set `COLORWRITEENABLE` and wrap the draw in BeginScene/EndScene.
- **Reset.** The DX9 renderer keeps its buffers and font texture in the default pool. The game's only
  `IDirect3DDevice9::Reset` call is at `0x00f9d116` (`MOV EAX,[EDX+0x40]; CALL EAX`, device and
  parameters already pushed). It becomes `CALL pui::ResetHook`, which frees our resources first. If
  that site does not match, the menu stays off.
- **Input.** There is no Win32 platform backend.
  - The pointer is our own and moves by the DirectInput deltas, because the game moves and clips the
    Windows cursor. The left button comes from `rgbButtons` of the same poll.
  - Menu navigation uses edges from GetAsyncKeyState and XInput. It runs only while the menu is open;
    the D-pad and LB/RB go back to the camera when it is hidden.
- **Screenshots.** Anything drawn here is in Steam and ReShade screenshots (ReShade also processes it).
  The menu, its hint bar and the grid hide with Tab / Back. Letterbox bars stay, as part of the frame.
- **Frame step.** Bit 31 of `0x01bea070` is cleared until the frame multipliers of the updates it lets
  through add up to 1.0 (1/60 s of game time). At 240 fps that is 4 updates.
- **Slow motion.** The ms-to-multiplier scale `0x01be9438` and the clamp minimum `g_minMult` are both
  multiplied by the chosen factor (5 to 50%). Everything driven by the frame multiplier slows down evenly.
  The F8/F9 keys reset `g_minMult`, so it is reapplied every frame and restored on exit.
- **Orbit.** The centre is the game camera's target at entry (`+0x1c0`), usually Raiden.
- **Research and layout.** The researchers were Gemini (agy CLI) and Sonnet, on 2026-12-09.
  - Layout: a left panel and a bottom hint bar, with one key to hide them.
  - Features skipped: in-mod DoF, filters and hotsampling, which ReShade or dgVoodoo already cover.

**Audio** (added after the first photo-mode test)
- Sound is Wwise; FMV audio goes through CRI Mana and is separate.
- The pause menu posts the named events `core_se_sys_se_pause` / `_resume` through `0x00e5e050`
  (`(name, 0)`). These pause the SE, voice and ambience buses.
- The cutscene pause menu posts `bgm_Paused_Movie_Enter` / `_Exit` through `0x00e5e1b0` (`(name)`),
  which pauses the music.
- The mod posts the same pairs on photo-mode entry and exit (`[PhotoMode] PauseAudio`).
- Sounds that start during photo mode are still heard.

**Untested in game, with known risks**
- Particles, cloth or animation might keep moving.
- Fast camera moves may cause motion blur, because the previous view is not reset.
- Streaming and LOD follow the camera, so areas far from the player may be missing.
- The sound listener may move with the camera.

## 17. Effect timing above 60 fps (runtime with Frida, then static)

Reported in game on 2026-11-07: blood on the floor stayed 1-2 s at 120 fps and visibly longer at
60 fps (F9).

**Structure**
- `EspListThread` (vtable `0x016dfcc8`) is kicked once per frame. The kick is `0x00f43a20`.
- Worker jobs (`0x00f41310`, `0x00f41490`) call each live effect's `vfunc[2]` (update) once. The three
  dispatch sites are `MOV r,[vtable+8]; MOV ECX,ESI; CALL r` at `0x00f41412`, `0x00f41470` and
  `0x00f41513`.
- `0x00edfc20` fills each effect's update context:
  - `+0x1C` rate: `getRate` of the effect's slow unit, which includes the frame multiplier;
  - `+0x20` local speed;
  - `+0x24` frame multiplier: `[0x01be93b0+0x7C]`, or 1.0 for flag `0x10` effects.

**Measurements** (Frida)
- The context rate equals the frame multiplier for every effect seen, about 0.5 at 120 fps.
- Effect times such as `+0x118` advance correctly.
- Lifetime per effect type at 120 vs 60 fps: most types are equal. A few live 1.4-3x longer at
  60 fps. Their particles count update calls instead of using the context step.
- The effect data blocks carry no names, so the blood type could not be singled out.

**Fix (verified in game with a Frida prototype, then moved into the DLL)**
- Above 60 fps, effects update at most once per 60 Hz tick, with the time step of all frames since
  the last update.
- At the kick: `acc += mult`.
  - When `acc >= 1` (or `mult >= 0.95`), effects update with `factor = acc / mult`, and the context's
    `+0x1C` and `+0x24` are multiplied by `factor` (hook at `0x00edfca5`).
  - Otherwise the three dispatch sites call a `RET` stub instead of the update.
- At 60 fps and below it changes nothing. Effects then animate at 60 Hz while everything else runs at
  120 fps. This was not visible in the test.
- `[Fixes] EffectTimingFix`.

**Regression, now off by default (0.1.3, 2026-12-05)**
- A Nexus user reported broken attack telegraphs and effects. Tunahan saw Sundowner's sword trail and
  his yellow attack's effects arrive late at 120 fps with the fix on.
- 120 fps captures (NVIDIA App) confirmed it: with the fix on, the orange sword trail is identical in
  pairs of frames, and the frame-to-frame difference alternates high/low (12, 8, 13, 5, 12, 4 ...).
  With the fix off it is even (10, 10, 9, 9, 8 ...). Every non-timeline effect advances at 60 Hz
  while the characters move at 120 Hz, so trails and telegraphs lag behind the motion.
- The telegraph flashes themselves last as long as in the original (cyborgs about 0.15 s at 60 and
  120 fps; Sundowner about 0.3 s, compared with a vanilla YouTube capture).
- `EffectTimingFix` now defaults to 0. Without it, a few particle types that count update calls (blood
  on the floor) fade sooner above 60 fps.
- Next: decimate only those particle types and update everything else every frame. That needs the
  types identified first (effect data blocks carry no names).

## 18. Title screen eye glow (runtime A/B, then static)

Reported 2026-11-07: Raiden's eye glow on the title screen was missing.
- It is not an Esp effect: no effect goes through `0x00edfc20` on the title screen, and undoing the
  effect timing patch live changed nothing.
- It came back with F9 (original timing; the title runs in the game's 30 fps mode).

**Structure**
- The title screen is `cTitleStart` (vtable `0x01656c8c`). Its init `0x009b6670` plays the alpha movie
  `movie_ui/Title_Alpha.usm`.
- The update is slot 5 (`0x009a7220`). It switches on state `[+0x38]`:
  - 1-2: load and init;
  - 3: "press start";
  - 4: fade-out after start;
  - 5: main menu;
  - 6: fade back in.
- The fades step a constant per frame (`0x0163d8f8`).

**Fix**
- The vtable slot is redirected to a stub that marks the frame when the state is not 5.
- While a mark is recent, the limiter paces at `TitleFPS` (default 30), and the fixed-path scale is
  set to `30 / TitleFPS`.
- The main menu stays at MenuFPS.
- The exact reason the movie fails at high fps (CRI Mana timing) was not investigated.

**Correction (2026-11-12):** Tunahan pointed out that the published build ran the title screen at
165 fps with the eye glow intact, so the cause was the effect timing patch (§17), not the frame rate.
The A/B tests above were misleading:
- the glow is probably created once when the title opens, so undoing the patch live could not bring
  it back;
- F9 also changes the effect patch's behaviour.

The title runs in the game's 30 fps mode. Effect decimation is now skipped entirely in that mode, and
`TitleFPS` defaults to 0 (off). The 30 fps title cap stays available as an option.

**Open: blood that stays on the floor**
- The effect timing fix (§17) restores the original duration, but the request is for blood that never
  fades.
- The blood effect type has not been identified yet. A wall-clock capture failed because the game
  pauses when unfocused.
- Next: a game-time capture tied to cut events (debris actor creation `0x00a8b7f0`). Then the plan is
  to stop updating settled blood effects, keeping the last N; an effect that is not updated stays
  drawn as is, which the §17 test showed.

## 19. Quick boss-weapon switch (static + in-game slot watch)

The in-game weapon menu (`cWeaponSelectMenu`, vtable `0x01656654`) applies each slot in `0x00992ab0`.
Two slots were tried first and turned out wrong in game:
- `0x01be9fe8`: sub-weapons;
- `0x01be9ffc`: another customize slot.

A temporary log of every change in `0x01be9fb8..0x01bea060`, recorded while Tunahan changed the boss
weapon in the menu, identified the right slot.

**Boss weapon slot**
- `0x01be9fd4`: equipped kind;
- `0x01be9fd8`: requested (bit 31 in game states 8 and 9);
- `0x01be9fdc`: loading flag.

**Request** (menu `0x00992ca7`), when `kind != [fd4]`:
1. `player->0x00b7d0e0()`;
2. `[fd8] = kind`;
3. `player->0x00b7f5e0(kind)`;
4. `[0x01dc074c] = 1`.

**Finish** (menu `0x00992d6b`)
- When `[fdc] == 0 && player->0x00b7d0c0() == 0`, player vtable `+0x3D8` attaches the weapon.

**Ownership** (menu `0x009933df`)
- Table `0x016566a4`: 3 entries `{item, value}`, items `0x18`, `0x17` and `0x16`.
- Owned if `0x009c4900(item)` returns nonzero, which means the status byte
  `[0x01b73860 + item*32] == 3`.
- Value → kind: `0→2, 1→3, 2→4`.

**Crash mid-attack** (seen in game): swapping while a boss-weapon attack animation still uses the
weapon crashes the game. The menu never hits this because it pauses the game. The switch is now queued
until no attack button (pad X/Y/B, mouse buttons) has been held for `QuietMs` (default 1000 ms);
after 8 s without such a moment it is dropped. The input wait alone still crashed: Raiden keeps using the weapon after the button is released.
A Frida probe sampled the player at 30 Hz with the pad's Y button. `[player+0x11A4]` was 0 in every
idle sample and 1 in 99% of the samples within 1 s of Y, and attack code sets it (`0xb99xxx`). The
switch first waited for that flag to be clear for 15 frames, but it still crashed right after an
attack (idle swaps worked). The weapon stays out after the attack flag clears. The probe's second
field, `[player+0x2658]`, is 1 when idle and 0 from the attack until the weapon is put away. The
switch now waits until `0x11A4 == 0` and `0x2658 != 0` have both held for `SettleMs`.
- That still crashed. Windows' crash record gives the same address every time: `0x00e23924`,
  in `0x00e23900`, which searches a motion's 12-byte frame/event table (terminator `0x7fff`, 17
  callers in the motion system).
- Inferred: each boss weapon loads its own set of Raiden's motions. Shortly after an attack Raiden is
  still in one of them, so unloading the old weapon leaves the current motion pointing at freed data.
  Idle swaps after 5-10 s work.
- **Root cause, found with a Frida exception handler:**
  - The crash's call chain goes through the player update (`0x00b94804`) into the motion code.
  - The log showed the first switch succeed (2 → 4). Then the slot was back at 2 and was re-requested.
  - The game refills the boss slot from the persistent record `[0x01b7588c]` (`0x009bbed3`), and the
    menu's commit writes that record (`0x009b31a1`: `MOV [0x1B7588C],2/3/4`). The switch did not write
    it, so the game still treated the old weapon as equipped and drove its motions with the new
    weapon's data.
- **Fix:** write `[0x01b7588c] = kind` with the request. `SettleMs` is back to 750.
- **Still crashes (2026-11-13, in game):** with L'Étranger, a switch requested right after a Y attack
  (2 → 4) crashed about 1 s later at the same `0x00e23924` (call chain through `0x00e22e61`,
  `0x00e3e683`, `0x00e3d10d`). The persistent-record fix did not cover this case. For the first release
  the switch is off by default (`Enabled=0`) and marked experimental in the launcher.
- The real fix is to check that the player's current motion is not from the weapon's set. That needs
  the crash's call stack (Frida exception handler). `QuietMs` default lowered
to 300.

**Solved (2026-12-15, log + crash probe + in game):**
- `0x00b7d0c0` is not a busy check: it returns the boss weapon object `[player+0xff8]`, so after `0x00b7d0e0` it is 0 at once.
- A vectored exception handler at `0x00e23924` caught the crash 3 frames after a request 2 → 4 made right after a L'Étranger attack, while
  the new weapon was still loading. The table pointer was committed read-write memory, but the scan had gone 77838 entries without its
  `0x7fff` end: the old weapon's motion data had been freed and reused, and Raiden's current motion still pointed into it.
- **Fix 1 (`Freeze`):** like the game's menu, which runs while the game is paused, the world stands still (`0x01bea070` bit 31) from the
  request to the attach. The load goes on meanwhile, usually 7-8 frames. 14 swaps after boss-weapon attacks: no crash.
- **Fix 2 (`IdleReset`):** after that, a swap while L'Étranger was still in hand left Raiden sunk into the floor until he moved: his idle
  was still the old weapon's motion. `0x00a8caf0` is SetAction(action, step, a, b) for any object (3934 callers; keeps the previous action at
  `+0x628`); after the attach, with Raiden in action 0, `SetAction(0, 0, 0, 0)` starts the idle again. 14 swaps: no sinking, no crash.
- The 0.3.3 diagnostics: `Debug=1` logs every step ("ws ...") and installs the crash probe.

**A load that takes too long (crash of 2026-12-28, dump and log)**
- The switch 0 -> 4 at 12:39:47 was still loading after 23 s and was dropped. At the crash, two minutes later, the slot was complete (equipped = requested = 4, not loading), but Raiden had no weapon
  object: a heavy attack (`0x00ba201f`) took the motion table of object 0 (`0 + 0x494`, read at `0x00de4143`). The crash of 2026-12-16 was the same fault at `0x00b871bf`.
- `0x00b7f5e0(kind)` loads nothing. It sets PlayerManager `+0xE4`, the kind the attacks go by (63 places ask for it). The switch set it with the request, before there was a weapon.
- **Fix:** when the load outlasts the 3 s stop, the kind is set to 0 (heavy attacks with the sword) and the idle is started again. The switch is never dropped: when the load ends and no attack is
  running, the kind is set and the weapon attached. If the game has attached it itself in a new scene, only the kind is set. `tests/test_weaponswitch.cpp` replays it: the old code fails, the new one passes.
  Played on 2026-12-28 in R-07: 10 switches, none of them slow, no crash. The slow case is only covered by the test. Why a load takes that long is not known.

**Settings:** `[WeaponSwitch]` `Enabled`, `PadButton` (XInput mask, default 2 = D-pad down), `Key`, `QuietMs`, `SettleMs`, `Freeze` (1),
`IdleReset` (1), `Debug` (0).

## 19b. Menu auto-repeat (static, 2026-11-13)

Player report: at 360 fps one tap in the chapter menu moved 2-3 steps; at 120 fps it was fine.
- The pad device update `0x00ddaac0` and a second device (`0x00dda1xx`, repeat block at `0x00dda23f`)
  count frames in `+0x2C` while the held mask is unchanged. The repeat bit fires when the count equals
  the delay `[0x01dd05bc]`, then every interval `[0x01dd05b8]` (set by `0x00dd9a70`).
- Counted in frames, the delay shrinks with the frame rate, so a tap outlasts it at 360 fps.
- **Patch:** `0x00ddae35` (`FF 41 2C 8B 41 2C`) and `0x00dda23f` (`FF 40 2C 8B 48 2C`). The counter
  advances only on an original-rate tick (30 Hz in the 30 fps menu mode, else 60 Hz, computed once per
  frame after Present). Without a tick the repeat test is skipped, so the repeat mask stays equal to the
  trigger mask.
- **Menus with their own repeat (2026-12-07).** One D-pad press still moved two steps at 120 fps in the menu
  around `0x009bd8c1`. A Frida trace showed one trigger per press, held for 90 to 148 ms. That menu calls
  `0x00994910`, which counts held frames with `0x00ca8620(count, limit)` against 10: 333 ms at 30 fps, 83 ms at
  120. `0x009bcab2` does the same with 20. Both calls now count only on the original-rate tick. The other 51
  callers of `0x00ca8620` are unchanged.

- **Keyboard (2026-12-08).** Holding a key still scrolled the title menu far too fast at 120 fps. The
  DirectInput keyboard is read at `0x00dd96b3` into `0x01dd06f8` (256 bytes); `0x00dda710` maps keys to a
  bitmask and `0x00dda500` builds its trigger, release and repeat masks, with its own frame counter
  `+0x78` against a delay `[0x018cd830]` = 10 and an interval `[0x018cd834]` = 3. **Patch:** `0x00dda5fb`
  (`FF 40 78 8B 48 78`) counts only on the original-rate tick like the others; without a tick it jumps to
  the epilogue `0x00dda63f`, where the repeat masks already equal the trigger masks. (`0x00dd9940` is an
  unreferenced copy of `0x00dda210`.)

## 20. 240–360 fps

- **Range and presets.** `kMaxFps` is now 360. The presets are 60, 90, 120, 144, 165, 240 and 360.
  The minimum multiplier clamp becomes `60 / 360 = 0.167`.
- **Frame-time precision (observed).** The multiplier update `0x00e03970` computes
  `now - last` with `FLD ST0; FSUB [ESI+0x80]` at `0x00e03999`. Both values are float
  milliseconds since startup (`0x00df8c10` → `0x00df81d0`). A float's resolution is 0.25 ms after
  1 h and 1 ms after 4 h of play, so at 2.8 ms frames the multiplier would jitter by tens of percent.
  - **Patch** (`PreciseFrameTime`, default on): those 8 bytes jump to a stub that returns a
    double-precision QPC delta.
  - The stub falls back to the game's own delta on the first call and for values ≤ 0 or > 1 s.
  - It preserves flags and registers, because the `JNE` at `0x00e039a7` tests flags set before the
    patch.
- **Limiter.** It sleeps only while more than 2 ms remain, then spins. `Sleep(1)` overshoots by up
  to about 1 ms, which is a third of a 360 fps frame.
- **Effects.** The effect step factor cap was raised from 4 to 8: at 360 fps the effects update every
  6th frame.
- **Weapon switch.** The give-up timeout is now in time (5 s) instead of frames.
- **Untested:** 240 and 360 fps in game. The user's display is 165 Hz, so a test above that needs
  V-Sync off. Integer frame counters that §12 and §13 did not cover will be even further off at
  360 fps.

## 21. Camera turn speed (static)

Reported 2026-11-12: the right-stick camera turned faster the higher the frame rate.
- The camera integrates its angles every frame:
  `[+0x790] += [+0x780] + [+0x778] + [+0x788]` (yaw), and the same pattern for pitch (`+0x794`), at
  `0x00da248a` and `0x00daa35b`.
- The stick term `[+0x780]` / `[+0x784]` is set by `0x00db89b0` / `0x00db8a40` from
  `0x00db9880`, which 8 camera states call. That function turns the pad value (bytes / 255) into
  `x*|x|*K*arg` (K = 0.4). Only the clamp, `mult * 8 deg`, is scaled by the multiplier.
- **Patch** (`CameraTurnFix`): both `FMUL [ESP+0x4C]; FSTP [ESP]` sites (`0x00db99cb` pitch,
  `0x00db9a3d` yaw) also multiply by `min(mult, 1)`. 60 fps and below are unchanged.
- The follow/recentre terms `+0x788` / `+0x78C` are per-frame lerps (diff × 0.1) and were left alone here;
  section 33 fixes them.
- **Unverified:** whether mouse look also goes through the stick path. If it does not, mouse speed is
  unaffected.

## 22. Cheats (static, 2026-11-13)

- **Health.** The player's HP is the int `[pl+0x870]` (`pl = [0x01dc14c8]`). The Repair Unit heals
  through `0x00b94770` → `0x00b877b0`, which adds to `+0x870` and clamps to `0x00b7c980(0)` (thiscall with one unused int argument, `RET 4`; calling it without the argument corrupts the stack:
  `[pl+0x874]`, plus an upgrade term `vfunc[0x98]() × [pl+0x1e40]` outside the single-bar mode).
  `[pl+0x4E4]` is the dead flag.
- **Fuel cells.** `0x00be8310` → `0x00bda060` refills the cells: 24-byte entries at `[pl+0x3820]`, count
  `[pl+0x3828]`, value `+4`, max `+0xC`, `+0x14 != 0` = unusable. With bit 31 of `0x01bea090` (single-bar
  mode) it is one bar, `[pl+0x3830]` with max `[pl+0x3834]`.
- **Items.** `0x0094db50` / `0x0094dcb0` use an item from the item menu: id at `+0x10`
  (`0x23a6f56d` Repair Unit, `0x0d92bb0f` Electrolyte pack), count at `+0x54`; sounds
  `core_se_sys_item_repair` / `_electro_repair`. They then call `vfunc[0x24]` = `0x0094d8d0`
  (`DEC [ECX+0x54]`, and at 0 it marks the item empty).
- **Patch** (`src/cheats.inl`, `[Cheats]`):
  - `InfiniteHealth` / `InfiniteFuelCells`: once per frame on the main thread, HP and every usable
    cell are set to their maximum (not while `+0x4E4` is set).
  - One strong hit (since 2026-12-30, static): Raiden's hit code (`0x00c04430`, vtable `+0x3CC`) tests HP <= 0
    right after the hit (`0x00c04e2c`),
    before that refill, so a hit bigger than the whole health killed. `0x00b87840` is the only code that
    takes damage off the player's HP (one caller, `0x00b94640`). With `InfiniteHealth` on, an entry detour
    there (`83 B9 28 38 00 00 00`) lets a hit take at most HP - 1. Still deadly: hits with bit 4 at
    `+0x8C` (HP = -1 at `0x00c04e22`) and scripted kills (damage 30000, `0x00b7ce20` / `0x00b7ce60`).
    `tests/test_cheats.cpp` runs the hook on the game's own function.
  - `NoDamage` (2026-12-30, static): the hit code of the three playable characters (Raiden `0x00c04430`, Sam
    `0x00893bd0`, Blade Wolf `0x008c7e40`) tries the parry first, then calls `0x00a8ef10` (invincible while the
    float at `+0x8D8` is above 0) unless bit `0x20` of `0x01bea094` says the hit must land. The three calls
    (`0x00c044aa`, `0x00893c2a`, `0x008c7e95`) get "yes". The game's invincible path (`0x00bbdc50`) ignores the hit
    but still kills on bit 4 at `+0x8C`. Damage that comes another way is taken off as 0 in the `0x00b87840` detour.
  - `InfiniteRepairItems`: an entry detour at `0x0094d8d0` (`FF 49 54 8B 41 54`) returns without the
    `DEC` for those two item ids.
  - The flags are re-read when `hfblade.ini` changes (checked once a second), so the launcher can
    switch cheats on and off while the game runs; switched off, nothing is written any more.

## 23. Controller input and button icons (static + data, 2026-11-13)

- **Input** (since then: native DualSense, section 28). The game reads pads only through `XINPUT1_3!XInputGetState` (poll `0x00ddb430`), and the
  keyboard and mouse through DirectInput. There is no DirectInput joystick, HID or PlayStation path, so a
  DualSense works only through Steam Input or DS4Windows (as an Xbox pad).
- **Data.** The CPK archives in `GameData` (CRI `@UTF` tables, CRILAYLA-compressed files) hold `ui/`
  and `ui/360/` with the same file names (634 of 650). The exe only builds `ui\ui_%s.dtt`,
  `ui\dlc%d\ui_%s.dtt` (and `.dat`); no path contains `360`, so `ui/360/` is an unused Xbox 360
  leftover. Both folders hold Xbox icons: the PlayStation icons of the console build were not shipped
  on PC.
- **Button atlas.** `ui_core*.dtt` → `core.wtb`, texture 2: 512x512 DXT5, 66 icons in x < 282
  (LT/RT/LB/RB in four styles, A/B/X/Y in three, LS/RS, START, BACK, D-pad and arrows). The same
  texture is in all 35 `ui_core*.dtt` files except DLC 3's, which uses the Xbox 360 arrangement of the
  same 66 icons. FNV-1a of the first `0x40080` bytes of the DDS: `0x1f00d3e4` (PC), `0x1ef6d0b8`
  (DLC 3). Icons are white with alpha; letters are cut out (alpha 0). Texture 0 holds an Xbox
  controller drawing (the controls screen); it is not replaced yet.
- **Loader.** 2D textures go through `0x00f97120`, which calls `D3DXCreateTextureFromFileInMemoryEx`
  at `0x00f97182` (Format `D3DFMT_UNKNOWN`, Pool `MANAGED`, mips 1 or full chain) through the import
  thunk `0x01436f9e` (`FF 25 78 D3 5F 01`). The next thunk, `0x01436fa4` (`JMP [0x015fd3b4]`), is
  the cube-texture variant, called from `0x00f971f0`.
- **Patch** (`src/buttonicons.inl`, `[Display] ButtonIcons=1`): the thunk jumps to a hook. For the two
  atlas hashes it creates the texture as `A8R8G8B8`, writes HF Blade's icons (alpha masks in
  `src/buttonicons.h`, generated by `tools/make_button_icons.py`) over the 38 Xbox-specific
  rectangles, and rebuilds the mips if there are any. Mapping: A→cross, B→circle, X→square,
  Y→triangle, LB/RB/LT/RT→L1/R1/L2/R2, LS/RS→L/R (L3/R3 for the "press" variants), START→OPTIONS,
  BACK→CREATE (what Steam Input maps the DualSense buttons to). The D-pad and arrows stay.
- **Colour matters.** The QTE highlight tints the icon's colour channels, not only its alpha. The game's
  icons have black transparent pixels; writing white there made the highlighted button a solid yellow
  square. The hook writes grey = 255·sqrt(alpha) (in game: confirmed by Tunahan, 2026-11-13).
- **Controller check.** `TracePads` logs which XInput slots have a pad, at start and on change. With the
  DualSense alone and Steam Input not enabled for the game, no slot is connected and Steam's
  `config/virtualgamepadinfo.txt` stays empty.

## 24. Grab-escape (stick shake) QTEs (static + Frida, 2026-11-13)

Reported in the 120 fps playthrough: shaking the left stick to escape GEKKO's wire (and similar grabs)
felt harder than at 60 fps.
- **Code.** Every grab escape uses `0x00b7a7c0` (20 callers, e.g. GEKKO `0x00b6e640`, another enemy
  `0x0046ed30`). It returns, for this frame, `([pl+0xcfc] != 0) + ([pl+0x2600] != 0)`: `pl+0xcf8` is
  the player's pad copy (+0 hold, +4 trigger = rising edge), and `+0x2600` is set on the frame the left
  stick first goes past |stick|^2 > 640000 (`0x00b84e50`). The owner does `SUB [owner+0x940], EAX`
  and escapes when it is below 0 before the grab motion ends (GEKKO: motion end; `0x46ed30`: motion
  frame 35..45). The start value comes from the enemy's parameter table (`0x00ac8660(0, 0x1e)`).
- **QTE prompt API** (found on the way): `0x00cbc8f0(kind, 1)` shows the prompt (`[0x01dc1274]=1`,
  kind in `[0x01dc1280]`; `0x4000` = stick shake), `0x00cbc9c0` hides it, `[0x018b56b4]=1` = done.
  The manager update is `0x00d3e080`, called once from `0x0098774a`.
- **Measured with Frida** (probe on `0x00b7a7c0`, same enemy, 121 vs 61 fps): the window lasted the
  same real time (1158/1157 ms at 121 fps, 1150 ms at 61 fps; the other phase 1566 vs 1567 ms), and
  shakes counted at the same rate (about 15 per second, one stick edge plus one trigger bit per push).
  The required count doubled with each grab of the encounter (10, 20, 40) regardless of the frame
  rate, and the 61 fps attempt failed as well.
- **Conclusion:** no frame-rate dependence found in this QTE; no patch. A "QTEs at 60 fps" switch
  (drop to the original timing while a prompt is shown) was tried and rejected (crash during the test,
  which the dump put in XAudio2, and the player did not want fps drops). Kept in `git stash`.

## 25. Jump height (Frida + static, 2026-12-07)

Reported on Nexus: jumps are lower and shorter with the unlocked frame rate.

**Measured** (player `y` at `[pl+0x44]`, action `[pl+0x618]`: 4 = jump, 5 = ninja-run jump, 12-14 = landing)

| Jump start speed | Normal jump | Ninja-run jump |
|---|---|---|
| 60 fps, original (0.03) | 2.848 | 1.896 |
| 120 fps, original (0.015) | 2.622 | 1.680 |
| 120 fps, forced to 0.03 | 2.945 | 2.017 |

**Cause**
- Actions 4 and 5 run `0x00bbf670` (dispatch tables `0x00c054d4` and `0x00c11574`). Velocity is
  `[pl+0x890..0x898]`, the step `[pl+0x910]`.
- Phase 2 sets `vy = 0.03 * step`. The thrust (`vy += 0.03 * step` for 7 ticks while the button is held)
  and the gravity step `0x00b7ade0` (`vy -= 0.01 * step`, moves by `v * step`) scale correctly. So only
  the start speed depends on the frame rate: it is halved at 120 fps.
- The same start code is at `0x0086a5b8`, `0x0086acc5` and `0x008ac812` (DLC characters).
- Air steering `0x00bbfd11` blends the horizontal speed toward the stick by 0.9 or 0.93 per frame.

**Fix** (`[Fixes] JumpFix`, default 1)
- Using 0.03 at every frame rate overshoots by 3-6%, because the game integrates with the end-of-frame
  speed and loses less height with short steps. Solving that sum for the 60 fps height gives a start
  speed of about 0.0196 + 0.0104 * mult. The patch uses `0.03 * (2 + mult) / 3` (0.025 at 120 fps).
  Measured with the patch (2026-12-07): 2.836 and 1.903 at 120 fps, 2.848 and 1.896 at 60 fps, so within
  0.5%. Ninja-run jump distance: 8.14-8.26 at 120 fps, 7.58-8.49 at 60 fps. The DLC characters and other
  frame rates are not measured.
- Air steering uses `k^mult`.
- The freerun state `JumpStatePl0010` (`0x00bdee30`) is a different, parkour jump. Its air drift
  decays by 0.8 per frame when the stick is released. Not patched.

## 26. HUD aspect and unlisted resolutions (Frida + static, 2026-12-07)

**HUD aspect** (`src/hudaspect.inl`, `[Display] HudAspect`, default 1)
- Tested by rendering at 2560x1080 on a 1920x1200 screen and unstretching the screenshots.
- Every UI element is drawn by one of two renderers, quads `0x00ccba80` and text `0x00ccccd0`. Each picks a
  matrix: 3D UI `0x01dc2b80` (mode 1), flagged `0x01dc2c40`, pixel space `0x01dc2c80` (mode 0). They are
  built at the start of each UI layer by `0x00cacbd0`, `0x00cacc70` and `0x00cacc90`. Modes 2 and 3 (game
  camera) were never seen.
- The patch makes copies with clip-space X (wide screens) or Y (tall) scaled to the 16:9 area, and the
  renderers push those.
- **Markers** (lock-on, Blade Mode boxes, enemy tags) get their pixel position from the game camera,
  `Camera::WorldToScreen` `0x00d9fa80` on `0x01bea1d0`. The 60 calls from UI code (`0x00cb0000` to
  `0x00d45000`) go through a wrapper that moves the result outwards by the same factor, so it lands on the
  target. Five more calls belong to the radar (section 53). The other callers are gameplay code and are untouched. A target outside the 16:9 area counts as
  off-screen for the UI.
- **Full-screen quads** keep the game's matrix:
  - shader kinds 1, 3 and 4 (quad `+0x0C`), which copy the screen (`0x00eb9070`) and draw it blurred or
    distorted, for example the zandatsu radial blur;
  - pixel-space quads whose origin is the top-left corner: the dimming behind menus. The test allows 3 pixels,
    because on the save slot screen the origin is at y = -1 or 1.5.
- Scissor rectangles (`0x00f98bf0`, x y w h) are remapped: the radar at (1004, 54, 180, 180) and clipped UI.
- On 16:10 (2880x1800) the HUD now measures like the original 16:9 game: 120 px from the name to the item
  icon, against 122 px in a vanilla capture and 133 px before. The radar is square.
- Not covered: mouse hit tests in menus, and the post-effect quads that build their own ortho matrix.

**Unlisted resolutions**
- At startup `0x00f9b5c7` fills a table of six sizes, marks those the screen lists as a mode (`0x01f20668`),
  and takes the first one that is marked and not wider than the desktop. A `Width`x`Height` the screen does
  not list (2560x1080 on this laptop) falls through to 1366x768 without any message. The log
  shows that 2880x1800 supersampling is not listed there either, so it took the same path.
- The patch at `0x00f9b776` always takes entry 0, our size. The back buffer stays at desktop size.

### 26b. Pre-rendered movies (Frida + static, 2026-12-11)

Reported on Nexus at 21:9: cutscenes and intro logos are stretched.
- Movies never reach the UI quad renderer `0x00ccba80`, so HudAspect does not touch them. The logos do: see 26c.
- During a movie the frame has four draws (D3D9 draw calls keyed by the game's callers):
  - `Hw::cPrimFTyuv` (vtable `0x0165f194`, draw = slot 1 `0x00fa5180`): Y, U and V plane textures (`+0xa0`, `+0xbc`, `+0xd8`)
    and one full-screen strip. This is the movie.
  - the final copy `0x00a3ab10` -> `0x00a20b10` of a render target the size of the screen;
  - the blit `0x00a3a931`;
  - text (the subtitles).
- **Patch** (`movieaspect.inl`): the vtable slot points to a wrapper that narrows the viewport to the centred 16:9 box for that draw and
  restores it. When the movie is opaque (`+0x100 & 0x40` clear; the title screen's alpha movie has it set), the two bars are cleared to
  black first. Tested at 1920x1200: drawn at 1920x1080, y = 60.

### 26c. Start-up logos (Frida + static, 2026-12-12)

- The boot code `0x00a52d80` runs the logo loop `0x00a52c30`. The logo object sits at `0x01be920c` (boot object `0x01be9180` + `0x8c`):
  set at `0x00a52c5e`, cleared at `0x00a52d57` when the logos end. Its update is `0x00a49b60`.
- The logos are 2D quads (class vtable `0x01661d9c`, made by `0x00a4eb30`) and go through the UI quad renderer.
- There are six logo sets (name table `0x018a0980`), picked by the render width: 800, 1024, 1280, 1366, 1680, 1920. Other widths
  use the 1280 set.
- In the sets for 1366 and up, the first three logos are one centred quad. All other logos are two quads on a 1280x720 layout: 1024 wide
  at x = 0 and 256 wide at x = 1024.
- Cause of the stretching: HudAspect leaves 2D quads that start in the top-left corner alone, because the dimming behind menus
  does. The left part of a logo matched that test and stayed stretched, while the right part was scaled.
- **Patch** (`InstallLogoAspect` in `hudaspect.inl`): the corner test is skipped while the logo object exists. Tested in game at
  1920x1200; not tested on an ultrawide screen.

### 26d. Wide screens: culling, radial blur, UI filters (Frida + static, 2026-12-12)

**Objects at the sides vanished** (reported on Nexus at 21:9)
- Every game camera has a culling frustum at `+0x2d0`, built by `0x00de5560(fov, near, far, 16, 9)`; its aspect is at frustum `+0x60`.
  Each frame `0x00de59f0(fov)` (calls at `0x00db8113` and `0x00da8529`) and `0x00de6460(eye, target, up)` rebuild it.
- The model visibility test `0x00a134e0` -> `0x00a10a00` hides what is outside it. With a wider projection, objects vanished while on
  screen. On 16:10 the Vert+ FOV was missing from it too.
- **Patch** (`viewfrustum.inl`): the two FOV calls also set the patched aspect and the Vert+ factor.

**Radial blur stopped at 16:9** (Blade Mode start, spine crush)
- Effect class `esp09` with `EspShaderScreenBlur`. The mesh is built in `0x00f2f790`: 12.8 x 7.2 units, x from -6.9 to 5.9, scaled by
  1.1 * height / 720. Measured at 2560x1080: x = -0.825 to 0.825 of the screen.
- **Patch** (`widelayers.inl`): the instructions at `0x00f2f86c` and `0x00f2f8ad` read wider constants of ours.

**Grid on the chapter select screen**
- Two UI quads with many tiles each, drawn by `0x00ccba80` in pixel space: horizontal lines with the origin in the top-left corner, and the
  same pattern turned by 90 degrees (m00 = m11 = 0) with the origin in the top-right corner.
- HudAspect keeps quads that start in the top-left corner at full width, so it only narrowed the turned half: x = 320 to 2240 of 2560.
- **Patch** (`UiQuadMatrix` in `hudaspect.inl`): a quad turned by 90 degrees with its origin in the top-right corner is full-screen too.

Found by reading the render target back after every draw of one frame and comparing both sides of the 16:9 border.

All three tested in game at 2560x1080 on a 1920x1200 screen, not yet on a real ultrawide screen.

### 26e. The red low-health layer (static, 2026-12-18; confirmed in game by the player)

With HudAspect on, the red edges shown at low health stopped at the 16:9 area (60 px short at the top and bottom of 1920x1200).
- Owner: `cDamageDispBase` (vtable `0x016b8e94`) and `cDamageDispPrologueBase` (`0x016b8ed8`), each with its own UI layout at `+0x40`.
  Their fourth method (`+0x0C`) is the shared layout draw `0x00cca890`.
- The layout draw `0x00cf6b20` does not render. It takes new quads from the frame pool (`0x00f9b1f0`) and queues them with
  `0x00a30800` (layer `0x67`); the renderer `0x00ccba80` runs later. A flag held during the draw method is gone by then.
- **Patch** (`hudaspect.inl`): both vtable slots point at a wrapper that sets a thread-local flag while the layout draws (worker threads
  draw several layouts at once). The queue function marks quads queued by a flagged thread: `+0x120`, the matrix mode loaded last, gets a value of ours. The constructor `0x00ccaa70` sets it to -1
  and the renderer overwrites it, so a mark cannot outlive its quad. `UiQuadMatrix` gives marked quads the game's own matrix, which
  stretches the layer over the screen as the game does. Only classes whose second method is `0x00ccba80` are marked.

## 27. Screen shake (static, 2026-12-07)

- The shake manager `0x01beb8e0` has 16 slots at `0x01dc5f60` (`cCameraShake` and subclasses, 0x44 bytes).
  `0x00db1e20` returns the strongest one as an eye offset and a rotation. Its two callers (`0x00db540b`, the
  gameplay camera through `0x00db53c0`, and `0x00db1fb0`) store them at `cam+0x510` and `cam+0x520`.
- **Patch** (`src/shake.inl`, `[Display] ScreenShake`, percent, default 100): both calls go through a wrapper
  that scales the two vectors. Read again when the ini changes.

## 28. Native DualSense, rumble (static + in-game log, 2026-12-12)

**Input.** The exe imports three functions from XINPUT1_3, by ordinal: import slots `0x015fd350` (GetCapabilities), `0x015fd354` (GetState),
`0x015fd358` (SetState). The mod points them at its own functions, which put the DualSense in slot 0 when no XInput controller is there. With
Steam Input on, the pad does not show up as a HID device inside the game, and slot 0 is Steam's, so nothing native happens.

**Rumble.**
- Requests: `0x00dda360(pad, heavy, light, ticks)` (161 direct calls) and `0x00dda3b0(pad, heavy[2], light[2], ticks)` with start and end values
  (6 calls). Both cdecl. They write the pad's entry at `0x01dd05f0` (stride 0x38): heavy `+0x14`/`+0x18`, light `+0x1c`/`+0x20`, time left
  `+0x2c`, total `+0x30`. `0x00dda900` sends the blend to the pad.
- The poll `0x00ddb350` takes 1 off the time left every frame, so rumble got shorter above 60 fps (15 ticks: 250 ms at 60 fps, 63 ms at 240).
  **Patch** (`[Fixes] RumbleFix`): the call at `0x00ddb430` goes through a wrapper that takes off whole 60 Hz ticks. Any controller.
- Some callers, by return address: `0x00b7d4cb` a bullet deflected while running (heavy motor only, 3 ticks); `0x00b84aaa` and `0x00b84b1a` every
  object cut, and again about 140 ms after each swing; `0x00bf1619` Blade Mode starts; `0x0093160e` a shared wrapper for hits (strengths up to 3.0).

**DualSense** (`src/dualsense.cpp`, `src/padinput.inl`, `[Controller]`)
- Reports: USB input 0x01 and output 0x02, Bluetooth 0x31 both ways with a CRC32 (layouts from Linux `hid-playstation.c`). Trigger effects are 11
  bytes each, at offset 10 (R2) and 21 (L2) of the common part.
- Haptics: over USB the pad is also a four-channel audio device, and channels 3 and 4 drive the actuators. The waves are computed, there are no
  sound files. The report's rumble bits (0x01, 0x02) must stay off meanwhile. Bluetooth gets plain rumble.
- L2 is a wall that gives way; the press counts from 90 of 255. In Blade Mode it is light, kicks back once per cut and pulses when fuel is low. R2 is a light
  resistance with a gallop while running.
- All requests of one frame become one effect. Cuts, deflected bullets and the start of Blade Mode have their own.
- Tested in game over USB at 240 fps. Not tested: Bluetooth, the DualSense Edge, the Linux build.

## 29. Frame rates below 60 (static + in-game log, 2026-12-12/13)

Asked on Nexus: at 30 fps through the SteamOS limit the game ran at half speed.
- **Variable path.** `0x00e03970` allows a multiplier up to 2.0 (`0x0163b740`), so code that reads it keeps its speed down to
  30 fps. Below 30 the game slows down.
- **Fixed path** (movies). The multiplier was the constant `30 / MenuFPS`. With a limit outside the mod the frames take longer than
  that, so these scenes ran slower: half speed at MenuFPS 60 and 30 real fps. Found in code, not measured before the change.
- **Patch.**
  - `TargetFPS` accepts 30 to 360. The launcher lists 30; PresetKey still cycles 60 and up.
  - The fixed path uses the real frame time `[0x01be93b0+0x8C]` × 0.03, between 30/360 and 1.0. This applies at every rate.
  - The per-frame fixes (camera turn, slow-motion and hit-stop counters, Blade Mode drain, jump start, air steering, rumble) scale by
    `min(mult, g_multCap)`. The cap is 1 as before, and 2.01 when the target is below 60 and the game is not in its 30 fps mode.
  - The lower clamp follows the faster of TargetFPS and MenuFPS. Before, a MenuFPS above TargetFPS made menus run too fast.
- **Log.** 30 fps: gameplay 29.9 fps with multiplier 2.000, movie 1.000. 240 fps: movie 240.0 fps with 0.125. The player found the
  speed normal at 30, and a movie's sound and subtitles in sync at 240.
- **Not tested:** 40 fps and other rates between 30 and 60, a limit set outside the mod, Steam Deck. QTEs, parry windows and jump
  height at 30 were not measured one by one.

## 30. Waiting on the main thread (sampling profiler, static, title-screen tests, 2026-12-14)

Reported on Nexus: the fps drops during QTEs. In Sundowner's opening mash QTE the author's log showed 162 fps against 212 just before.
- **Profiler** (outside the mod, not in the repo): samples the main thread's stack. At the title screen 58-67% of the main thread's samples were
  in one call from the main loop, `0x00eae710`.
- **What it is.** Eye adaptation. The render job `0x00a2f510` copies the average scene colour into a ring of four textures (`0x01be0718`,
  stride 0x4C, newest index `[0x01edab9c]`). `0x00eae710` locks the one before the newest, turns the pixel into a brightness and calls
  `0x00eace00`, which moves the exposure a fixed fraction towards it. One step per call, so the eye adapts faster the higher the fps.
- **The wait.** Through dgVoodoo the lock takes 2-3 ms when the card is busy. Locking the oldest texture, `D3DLOCK_DONOTWAIT` and an event
  query that had already finished made no difference. With the card idle (160 fps cap) the lock takes 0.1-0.2 ms.
- **Measured** at the title screen, 1920x1200, RTX 5070 Ti laptop, target 360, same 25 s of the loop:

| | fps | GPU load |
|---|---|---|
| dgVoodoo, as in the game | 200 | 72% |
| dgVoodoo, no readback at all | 289 | 99% |
| dgVoodoo, **EyeAdaptFix** (two runs) | 277, 265 | 97% |
| Windows' own D3D9, as in the game | 245 | 92% |
| Windows' own D3D9, no readback | 246 | 92% |

  So the wait is a dgVoodoo matter. ReShade's dll made no difference (199 without it; no effects were on).
- **Patch** (`eyeadapt.inl`, `[General] EyeAdaptFix`): one step per 1/60 s from the last pixel known. The pixel is read again at every step, or
  10 times a second while a read costs more than 0.5 ms. Each slow read still makes one frame longer.
- **Empty controller slots** (`padinput.inl`): the game calls `XInputGetState` for four slots every frame (`0x00ddb350`), and an empty slot
  costs about 0.1 ms. The mod now asks an empty slot once a second (`[Controller] PollEmptySlots=1` = every frame). Only while
  `DualSense=1`, because the hook belongs to it. A controller plugged in during play is found within about a second.
- **In game** (Sundowner, target 240, dgVoodoo): the opening QTE runs at 228-236 fps instead of 161-163, the fight mostly at 210-240 instead of
  155-200. The slowest 1% of frames stays near 7 ms, because of the 10 slow reads a second.
- **Not known:** whether the Nexus reporter uses dgVoodoo.

## 31. Stick-gesture and attack input windows (static, 2026-12-15)

- **Cause:** Player stick-gesture recognition `0x00b84e50` (thiscall, `ECX` = player, plain `RET`) and
  the countdown block immediately after both of its callers decrement integer frame timers by 1 per
  rendered frame without reading the frame multiplier `0x01be942c` or `[player+0x910]`. Above 60 fps
  every window shrinks proportionally (halved at 120 fps, quartered at 240 fps).
- **Call sites** (the only two callers of `0x00b84e50` in the exe; both controller stick and keyboard
  WASD go through this path):
  - `0x00b93ad5` (`E8 76 13 FF FF`) in Raiden's `UpdateInput` (`0x00b93790`);
  - `0x00a9a7c0` (`E8 8B A6 0E 00`) in the base `UpdateInput` (`0x00a9a4c0`), used by Jetstream Sam
    and Blade Wolf.
- **Counters covered:**
  - Inside `0x00b84e50` (decremented while `> 0`): 8 spin octants `+0x25C8..+0x25E4` (set to 22),
    tap-1 to tap-2 interval `+0x25EC` (20, re-armed to 10), back-forward + attack `+0x25F4` (10),
    double-forward + attack `+0x25F8` (10), stick-flick hold `+0x2608` (5), and flick-from-neutral
    `+0x2610` (10).
  - Immediately after the call in both callers (decremented while `!= 0`): light/heavy attack buffers
    `+0x2568` / `+0x256C` (10, or 14 in action `0x4E`) and `+0x25B4`, `+0x25B8`, `+0x25BC`.
- **Patch** (`src/inputwindow.inl`, `[Fixes] InputWindowFix`, default 1): replaces both 5-byte `CALL`
  instructions with a naked wrapper that calls `InputWindowPre(pl)` (preserving all registers, flags
  and stack) and tail-jumps to `0x00b84e50`. For each active (`> 0`) counter, `InputWindowPre` adds 1
  when `g_ticksSlow == 0` (net 0 after the game's `DEC`), leaves it untouched when `g_ticksSlow == 1`
  (identical at 60 fps and with F9 off), and subtracts `g_ticksSlow - 1` clamped to at least 1 when
  `g_ticksSlow > 1` so the game's own active branch still decrements it to 0.
- **The rest of the block** (2026-12-20): action buffers `+0x2574`, `+0x2580..+0x2588`, `+0x2598`, `+0x25A4..+0x25B0` and the two-button
  chords `+0x2590`/`+0x2594`, `+0xE78`/`+0xE7C` (15 frames) and `+0xE70`/`+0xE74` (12) are now in the list. Every reader was
  checked: they only test for zero or above zero. Not yet tested in game.
- **Parry** (GitHub issue 4, 2026-12-19: parries much harder at 240 fps). Three more counters, same two functions:
  - `+0x257C` counts up while the stick is tilted (`0x00b93ddf`, `0x00a9aab4`); a parry needs 0 < x < 15. That is
    233 ms at 60 fps and 58 ms at 240.
  - `+0x2570` holds an accepted parry until it can start (set to 10, read at `0x00b8cdbc`).
  - `+0x2578` remembers an attack pressed before the stick (set to 8).
  - **Patch** (same wrapper and setting): the two countdowns join the list. `+0x257C` is pre-adjusted the other way, by
    `g_ticksSlow - 1` while it is above 0; the game's `INC` follows before the test, so it never reads 0 while tilted.
  - Checked with the signature test and a simulation of the counters from 30 to 360 fps; confirmed in game by the player (2026-12-20).

## 32. HUD and menu frame counter (static + in-game log, 2026-12-15)

Reported from a Steam Deck at 30 fps: combat results stay on screen twice as long and some HUD animations
run at the wrong speed.
- `0x00ca8620(int* count, int limit)` increments `*count` and returns 1 (resetting it) once it passes the limit.
  About 53 callers, all in HUD and menu code. It counts calls, so it runs at the frame rate.
- Combat results chain: `0xd38d02` (limit 9), `0xd38e9c` (60), `0xd38ed8` (30), `0xd38f98` (12), `0xd3900e` (180).
- Some callers test the count itself (`0xcef7dd` checks `== 0x23` and reads `[EDX]` after the call), so a step of 0 or 2
  would repeat or skip a value; `0xd24125` keeps ST0 live across the call.
- **Fix** (`src/framecounter.inl`, `[General] CounterFix=1`): the function is replaced by a thunk that keeps ECX/EDX and uses
  no floating point. Only call sites in an allow-list (27, each seen in game with `LogCounters=1` and testing only the return
  value) advance by the original ticks of the frame; all others count as in the game. `CounterSites=` adds sites for tests.
  `MenuHoldCount` (section 19b) no longer calls the original.
- The start-up logos do not use `0x00ca8620`: `0xa49a70` queues 6 logos (`konami`, `kojima_p`, `p_games`, `havok`, `cri`,
  `nvidia`), each with a 2.0 s hold (`0x163b740` at `0xa49b2b`). Their update `0xa49b60` adds/subtracts 1/60 s per frame
  (`0xa49bbe` fade-in 1 s, `0xa49bf3` hold 2 s, `0xa49c27` fade-out 1 s); `InstallLogoTiming` redirects those three operands
  to `g_logoStep` (real frame time).
- **Why 30 fps still took 24 s after `LogoTiming` (static + `hfblade.log`):** nothing else in the logo sequence is
  frame-counted. Six unskipped logos genuinely take 6 x 4.0 s = 24.0 s at 60 fps (before `LogoTiming`, 240 fps ran 4x fast at
  ~6.3 s). With `LogoTiming`, unskipped logos measured 4.17 s at 30 fps and 4.14 s at 240 fps (the extra ~0.14 s/logo at 30 fps
  is 2 frames for state 0/4 transitions plus ~3 frames because `0xe03a15` clamps the multiplier at 2.0). The 17 s 240 fps run
  skipped holds on 5 logos; the skip check at `0xa49c09` only reads pad-0 trigger `0x1b7b914` bits `0xF0 | 0x100` (face buttons
  + Start) in state 2 (hold), ignoring presses during the 1 s fade-in and 1 s fade-out. The loop `0xa52c30` has no per-iteration
  count: `edi` is a 3-state boot FSM (0: `0xa4a130` waits for the 6 boot files from `0xa4a000`; 1: waits for loader thread
  `0xa4a2e0` to set `[0x1be9180+0x94] == 2` and runs `0xa50eb0`; 2: ticks `0xa528a0` and exits once logo `+0x1a0` is non-zero).
- **Skip option** (`[General] SkipLogos=0`, `InstallLogoSkip` in `src/framecounter.inl`): when 1, patches `0x00a49a70` (single
  caller `0xa52c6e`) to set `[ecx+0x1a0] = 1` (`done`) and return 1 without queuing the 6 logo `.wtb` files. Ctor `0xa4cd30`
  leaves `index = -1`, `fade = 0` and all file handles 0, so `0xa49b60` (update), `0xa4ed40` (draw) and `0xa499a0` (release)
  are no-ops. `0xa52c30` still runs `0xa4a000` and waits through all boot states (`edi` 0 -> 1 -> 2, including loader thread
  `+0x94 == 2`, `0xa50eb0` init and one `0xa528a0` tick), then exits immediately and `0xa52d80` sets `[0x1be9180+0x90] = 1`.
- Not confirmed in game yet at 30 fps for the combat results and credits, or for `SkipLogos=1`.

## 33. Follow camera (static, 2026-12-20)

Reported in GitHub issue 4: at 240 fps the camera trails Raiden, recentres and moves in codec calls faster than at 60.
- The camera states between `0x00da2000` and `0x00dae700` ease toward a target by a fixed share per rendered frame,
  `x += (target - x) * k`, without reading the multiplier. At k = 0.1 the gap left after 0.25 s is 21% at 60 fps and 0.2% at 240.
- 33 sites, all `FMUL dword [k]`: yaw and pitch steps `+0x788` / `+0x78C`, yaw `+0x790`, side `+0x800`, distance `+0x7F4`,
  height `+0x4C4`; k = 0.1, 0.05, 0.06, 0.04, 0.01 or 0.14.
- **Patch** (`src/camfollow.inl`, `[Fixes] CameraFollowFix`, default 1): the operands point at `1 - (1 - k)^mult`, updated once
  per frame. This is k itself at 60 fps and with F9. All or nothing on the signatures.
- Left out: `0x00da22e7` (not an ease) and the 0.96 position terms beside the height ones (almost a snap at any rate).
- Confirmed in game by the player (2026-12-20). Whether codec calls use these states is not confirmed.

## 34. Frame-counted timers of enemies and player states (static, 2026-12-20)

A scan of the whole `.text` looked for `field += constant` and `field += (target - field) * k` without the multiplier.
- 212 enemy and player sites are patched (`src/timesteps.inl`, `[Fixes] EnemyTimingFix`, default 1): countdowns in frames (`-1`) or seconds (`-1/60`,
  `-1/30`), fades and gauges (0.003 to 0.2 per frame), and 54 eases with k = 0.1 (mostly enemy turn and aim, `+0x1660`, `+0x1590`).
  Each operand points at `c * mult`, or `1 - (1 - k)^mult` for eases. At 60 fps and with F9 this is the original constant.
- One example of each group (field and constant) was read; the others in a group are the same code for another enemy.
- **Left out on purpose:** whole-number countdowns in enemy code (many count shots or hits, not time), steps that run once per event,
  the fade of cut pieces (`0x005dad36`, `0x005ddd37`, `0x005de05a` and copies; patched later, see section 41), and `+0xCC` in Blade Mode.
- Zandatsu spine: `0x00ae41a3` and `0x00ae44d9` pass getRate() as an animation speed, which is scaled by mult again. They now use
  the stub of section 13, cause 1 (`BladeModeFix`).
- **Turning in Blade Mode** (issue 4: camera and Raiden turn too fast): `0x00bd5f40` (Raiden), `0x0088fce0` (Sam) and `0x008c2610` (Wolf) read the aim
  angles `+0x374` / `+0x378`, add `stick * sensitivity * 0.000024` and write them back, every frame. The `FMUL [0.000024]` at `0x00bd603d`,
  `0x0088fe3e` and `0x008c277a` now uses the constant times mult. `CameraTurnFix` never covered this path. Confirmed in game
  by the player (2026-12-20).
- **Walking in Blade Mode:** `0x00be4030` (Raiden) adds `axis * stick * 0.00006 * speed` to the position every frame, once for each axis. `FLD [0.00006]`
  at `0x00be421f` and `0x00be4295`, and in the DLC copy at `0x00898162` and `0x008981d8`, now loads it times mult. Confirmed in game
  by the player for Raiden (2026-12-20).
- **A second pair of angles** (`+0xF4` / `+0xF8`; G: the twist of the upper body): `0x00bd1e0d`, `0x00bcf4e4`, Sam `0x0088c920`, Wolf `0x008bf69f` use
  `FLD [0.00002]` in the same way. Scaling only these did not slow the Blade Mode turn (played 2026-12-20).
- **Aiming turns:** 62 `FMUL [0.00125]` sites (stick beyond the dead zone, added to a yaw or pitch). The uses that set a value are left alone.
- **Cut angle:** `0x00bb608d` (`BladeModeFix`) scales k of the plane ease at `0x00be2b54` and k * k of the smoothed stick length.
- **Camera states outside section 33:** blend counters `0x00dc4bf4` and `0x00dcfb3d` (behind Raiden in Blade Mode), recentre `0x00dc4ad9`, `0x00dc4af9`,
  `0x00dd082b`, `0x00dd084b`, ramps `0x00daabfc`, `0x00daac2c`, `0x00dd0652`, `0x00db9c2b`, and the stick step `0x00dd0cbd`.
- **Smoothed stick camera** `0x00dc73b0`: `v = 0.8 v + 0.2 target; angle += v` per frame. It now uses `0.8^mult` and `mult * (1 - 0.8^mult)`.
  It is not the camera of codec calls.
- **Codec calls** (Frida, 2026-12-20, `evidence/re/probes/codec_camera.js`, start of a chapter): camera state `0x016c3f9c`, update `0x00dd0bb0`, which calls
  `0x00dcfde0`. With the stick held the view turned about 92 deg/s at 60 fps and 88 to 93 deg/s in the fastest seconds at 204 to 224 fps, so the turn
  itself is right. The move from the play camera to the shoulder is a counter that grows by `0.85 * speed^2 + 0.15` per frame (`0x00dd01b1`, `0x00dd01b7`);
  both constants are now times mult. Confirmed in game by the player (2026-12-20).
- **Other camera transitions** with the same kind of counter (add per frame, then clamp to the length): `0x00dc23c6`, `0x00dc4439`, `0x00dc44ff`, `0x00dc4577`,
  `0x00dc46a9`, `0x00dc4fd8`, `0x00dc772f`, `0x00dc7817`, `0x00dcf7b9`, `0x00dd14ba` (+1) and `0x00dbdfaa`, `0x00dbdfb0` (0.85, 0.15). Not yet tested in game.
- **Menu text:** the scrambled letters settle by a frame counter (`+0xECC`, 3 frames per letter plus 12), advanced at `0x00cb195c`. It now counts the
  original UI frames (30 Hz in the game's 30 fps mode), under `CounterFix`. The shown letter is taken from the text itself at
  `(counter + position) mod length` (`0x00d1ea7c`), so no random numbers are involved.
  Multi-line texts are a second class ("type 3"; the main-menu items `TITEL_SEL_xx` set through `0x00cf9770`, which only accepts type 3) with one
  counter per line, stepped by `INC [EDI]` at `0x00ccd529` in `0x00ccd4b0`; their draw is `0x00d1e780` (the `0x00d1ea7c` above belongs to it). The
  `CMP / JL / INC` at `0x00ccd524` (7 bytes) now goes through `TextScrambleLinesHook`, which adds the same UI frames. Confirmed in game 2026-12-21:
  the main-menu items settle as at 30 fps. Found by three parallel read-only reviews (two reached `0x00ccd529` independently), checked against the listing.
- **Menu ramps:** 68 fades and slides by a small constant that are clamped right after (`CounterFix`), and 24 more call sites of the HUD frame
  counter (section 32). `0x00cef7ca` (exact test for 0x23) and `0x00d26729` stay as they are.
- A simulation of these rules from 30 to 360 fps gives the 60 fps result at each rate. Signature test passes. In game (player, 2026-12-20): the
  Sundowner QTE, the main menu, and turning and walking in Blade Mode, and codec calls are right; enemies, aiming and the other states were not reported one by one.

## 35. Remaining timers of characters and enemies (static, 2026-12-20)

An audit of 308 more groups of per-frame steps. Most are shots, hits, indexes or one-time additions. The real timers below are patched, under
`[Fixes] EnemyTimingFix`. What each one belongs to in the game is partly a guess; that they count frames is read from the code.
- **Steps and eases** (`src/timesteps.inl`): hold charge `0x00bddb92` (+1/60 up to 1.0); a 40-frame path or leap of enemies `0x00662cf6`, `0x00757c86`,
  `0x00b08f06` (+0.025); body turn toward a target `0x00b9d852`, `0x00b9e709` and DLC copies `0x00881524`, `0x0088272f`, `0x008ae3f5` (k 0.3); pull
  toward a target `0x00bc7ab4` (k 0.3).
- **Whole-number counters** (`src/intcounters.inl`, 32 sites). Each store or `INC` becomes a `CALL` that steps by `g_ticksSlow`, as in section 31:
  - `+0x94C`: wait before a move can start again (15 or 20 frames), Raiden and Sam;
  - `+0x730`, `+0x734`, `+0x73C`, `+0x748`: delay and length of a character's own slow-down (they call `0x00e04a00`);
  - `+0x5464`, `+0x5428`, `+0x5438`, `+0x543C`, `+0x55A4`, `+0x55A8`: input buffers of the DLC characters (10 frames);
  - `+0x940` at `0x00763f48`, `0x00b153d8`: 30-frame wait of an enemy before its next action;
  - `+0x166C` / `+0x1750` at `0x005b8254`, `0x00848f14`: a gauge, +1 or -3 per frame, 0 to 120, tested at 100.
- **Left as they are:** `0x0060f2b5` (a new random limit is drawn every frame, so scaling the counter alone would not restore its timing), `+0xB90`
  (`0x00bf2a7c`, purpose unknown), hit windows `0x00818299` and `0x00aeb959`, `-20` per frame at `0x00af9d61`, sensor polls and pose eases.
- Checked with the signature test and a simulation from 30 to 360 fps. Played 2026-12-20 (392 + 32 sites in the log): the player found nothing wrong
  in fights; the enemies were not checked one by one.

## 36. Remaining menu counters, and forced debris clears (static, 2026-12-20)

- The player took back "the main menu is right": at 360 fps some menu motion is still faster. The multiplier is not the cause: in menus mult x fps is
  about 60 with F9 off (2.0 at 30 fps) and 54 to 59 with it on. The rest are counters of single screens.
- **Patch** (`[General] CounterFix`): 19 whole-number counters (`src/uicounters.inl`: opening steps of 8 and 13 frames, waits of 4 to 60) and 17 decimal ones
  (`src/timesteps.inl`, UI steps). All count the original UI frames, 30 Hz in the 30 fps mode. Not yet tested in game.
- **Two of them were wrong and are out again (2026-12-22):** `0x009b854f` stores the selected row of the options menu (`[edi+0x548]`, one step per press of
  Down), and `0x009b8159` adds a one-time 6 px row gap when that list scrolls (50 instead of 44). With them the bar and the list moved while the real row
  stayed at 0, so Up did nothing. 18 whole-number and 16 decimal ones are left.
- Left alone: `0x00cf7ea8` and `0x00d384ce` (they count finished items), `0x00d3d34c` (a table index), `0x00984d3e`, `0x00cefa19` (3-byte `INC`).
- **Forced clear:** `0x00d8c1d0` watches four heaps of the cutting system (Havok `0x01b7c218`, cut data `0x01b7f860`, scene work `0x01b7bd48`, cut work
  `0x01b7c060`) and sets DebrisManager `+0x898` when one is nearly full. Object pieces then delete themselves at `0x005dda6e`, kept ones too, because that
  jump does not pass our hooks. The hooked delete calls now let pieces go as well while the flag is set.
- `LogDebris=1` also logs phase changes, forced clears and the free memory of these heaps.

## 37. The next area missing until a death (Neon research checked by me, 2026-12-21)

Reported by the player: in an early chapter the area after a fight was not there (no floor, smeared sky); Raiden fell to his death, and after the
restart it loaded. It happened on the first try every time. The mod's log showed kept pieces refused deletion until the death.
- **Mechanism (O, checked by me):** every object pins its model file: FileReadManager counts users at `[file+0x44]` and unloads a file only when that count
  and `[file+0x40]` are both 0 (`0x00e9e6d0`). Cut pieces take the model of their parent (`0x00a80f9d`). When an enemy or object group is unloaded,
  `0x00ca5a30` returns 1 while one of its files cannot go, and the room scheduler `0x00a4fb40` then returns at `0x00a4fcda` without starting any new room.
  Kept pieces and kept bodies are never deleted, so the wait could last until a death cleared the scene (`0x00a540f0`). The same check stops PhaseManager
  (`0x00d4dc05`) and new enemy loads (`0x00ca6861`). Which file pinned it in the player's case is not known yet.
- **Patch** (`KeepLastCuts` / `KeepCorpses`): the `CALL 0x00ca5a30` at `0x00a4fcda` goes through `RoomGateHook`. When it keeps returning 1 for half a second
  while anything is kept, all kept cuts and bodies are let go (they then disappear as in the original game) and the log says so. Confirmed in game 2026-12-21: the log said "released 16 kept cut(s) and 8 kept body(ies)" and the area loaded on the first try.
- Probe: `evidence/re/probes/room_probe.js` (Neon's, read-only, not run). Report `agy-review/issue-05-missing-area.neon.report.md`.

## 38. Other mods that hook the game's Present call (GitHub issue 5, 2026-12-21)

Reported by a player: with Ultimate ASI Loader and Frouk's Mod Loader (Nexus mod 650, v3.5), the game stops with a C runtime assert from
`MGRModLoader.asi`: `GImGui != 0 && "No current context..."` (Dear ImGui `GetIO()`).
- **Mechanism (O; Mod Loader's call stack captured with Frida):** the original limiter `0x00f98070` calls the Present wrapper with `CALL 0x00f97f90`
  at `0x00f9807a`. Mod Loader redirects that call to draw its menu and creates its ImGui context on the first call. Our limiter replacement jumped over
  the whole function and called `0x00f97f90` directly, so Mod Loader never drew, never made the context, and its per-tick input code (its hook at
  `0x00a526a2`) called `GetIO()` and asserted. Without HF Blade it starts normally.
- **Patch:** `LimiterHook` now calls the current target of the `CALL` at `0x00f9807a`, read every frame because `.asi` plugins load after our
  `DllMain`. If the byte there is not `E8` it calls `0x00f97f90` as before. When the target is another module, the log says once
  "Present: another mod (NAME) hooks the game's present call; calling through it."
- Confirmed in game 2026-12-21 with Ultimate ASI Loader 10.1.4 installed as `winmm.dll` and Mod Loader 3.5 (with no mods inside): no assert,
  the log line names `MGRModLoader.asi`, the frame limiter still works. Not tested: Mod Loader's Alt+F2 menu, which did not open in our test even
  without HF Blade.
- Install note: Ultimate ASI Loader must not be named `dinput8.dll` (that is HF Blade). The game imports `WINMM.dll` and `XINPUT1_3.dll`, so either name
  works. The Mod Loader zip ships its own `dinput8.dll` (Ultimate ASI Loader 9.7.2) and says to overwrite, which removes HF Blade.
- Probe: `evidence/re/probes/frida_msgbox_stack.js` (call stack of any message box).

## 39. Hit blood and sparks fading too fast (measured with Frida, then static, 2026-12-22)

Effects do not all count time the same way. The particle fade `0x00ef9d70` has two branches:

- the normal one uses the effect's time step (`+0x110`);
- one for flagged effects multiplies alpha (`+0x25C`) and colour (`+0x250..258`) by a constant once per **update**
  (`0x00efa037`, `0x00efa065`, `0x00efa077`, `0x00efa089`). An effect dies when its alpha is below 0.01 (`0x00efa0b2`).

`0x00ee2540` (`0x00ee27ae`, `0x00ee27d2`) and `0x009da500` (`0x009da625`) do the same. The branch runs when bit 0 of `+0x3F` or
`0x2000` of `+0x30` is set; `0x009cddb0` sets the second from a player state. Such effects ignore slow motion.

Measured on 1637 effect types, about 150 fps against F9, in 60 Hz frames: the blood spurt of a hit lived 11.7 instead of 23, its
clouds 21.8 instead of 35 and 10.8 instead of 16, its sparks 20 instead of 37. The number of updates was the same in both.

**Fix** (`effectfade.inl`): constant -> constant ^ frame multiplier, at the seven places above. The exponent is the frame multiplier and
not `+0x110`, so slow motion does not change. At 60 fps and with F9 the constant is used as it is. Not used with `EffectTimingFix=1`,
which updates effects at 60 Hz. `tests/test_effectfade.cpp` runs the hooks outside the game. In a recording of both modes (2026-12-22)
hit blood lasts about as long with the mod as with F9.

Not covered: blood lying on the floor (section 18, open).

## Goals (player list, 2026-11-12/13)

Done or mostly done: resolution and wide screen, quick boss-weapon switch, up to 360 Hz, photo mode.
Mouse look in photo mode was added on 2026-12-09.
Open: HUD minimization options, cutscene upscale, persistent blood,
L'Etranger switch crash, and (added 2026-11-13) **frame generation, DLSS and FSR**.

Notes on the upscalers and frame generation (research not started; to check before any work):
- The game renders with Direct3D 9. DLSS, FSR 2/3, XeSS and their frame generation need D3D11/12 or
  Vulkan, plus per-pixel motion vectors, depth and a jittered projection.
- A likely route is a translation layer (DXVK to Vulkan, or a D3D9-to-D3D12 wrapper) with an
  upscaler injector on top. The game's motion blur may already produce a velocity buffer; that is unverified.
- FSR 1 (spatial, no motion vectors) only needs a post-process pass and is the easiest first step.
- Driver-level frame generation (AMD AFMF, NVIDIA Smooth Motion) and Lossless Scaling work on any
  game, without the mod.

## Next steps

1. In-game test checklist. Every 600 frames, check `hfblade.log` for `mult≈0.5` at 120 fps.
   - [ ] Walking/running speed versus 60 fps (stopwatch over a fixed distance)
   - [ ] Combat timing, parry window, enemy attack speed
   - [ ] Blade Mode (slow-motion interaction with `cSlowRateUnit`)
   - [ ] QTEs, scripted timers, boss phases
   - [ ] Real-time and pre-rendered cutscenes (30 fps mode)
   - [ ] Physics debris, cloth, particles
   - [ ] UI/menu animations, audio/lip sync
2. If any of these are wrong, find code that steps per frame without reading `0x01be942c`.
3. Trace the consumers of the three `*FrameRateType` parameters.
4. Fix float time precision: rebase `0x00df81d0`, or hook `0x00e03970` and measure with a double QPC.

## Fullscreen refresh rate (2026-12-08)

The game keeps two `D3DPRESENT_PARAMETERS`; `0x00f982e0` returns the one in use (`0x018ce9bc` = 1 means
windowed). `0x00f98250` fills the fullscreen one at `0x01f205e8`. Both CreateDevice (`0x00f9ba66`) and Reset
(`0x00f9d119`) read them as they are.

| Field | Windowed `0x01f20620` | Fullscreen `0x01f205e8` |
|---|---|---|
| `FullScreen_RefreshRateInHz` (+0x30) | 0 | 60 (`0x00f982c8`), then the refresh rate of the mode-table entry (`0x00f9b7c5`, `0x00f9b876`) |
| `PresentationInterval` (+0x34) | `IMMEDIATE` (`0x00f98242`) | `ONE` (`0x00f982d2`) |

The mode enumeration `0x00f9b6a0` keeps the refresh rate of the last enumerated mode with the entry's size,
which was 60 on a 165 Hz screen. So fullscreen ran at a 60 Hz mode with vsync, capped at 60 fps (DXVK caps
presents to the requested refresh rate; Windows switches the screen to it). Windowed has no vsync, so the
limiter set the frame rate. The fix writes the desktop's refresh rate into the init at `0x00f982c8`, NOPs
the two mode-table writes, and sets the interval to `IMMEDIATE` (or keeps `ONE` with `FullscreenVSync=1`).
The fullscreen back buffer is the desktop size (section 11), so the desktop's refresh rate is a valid mode.
With display scaling the game can be told a smaller size; if the screen does not list that size at the desktop's
rate, the refresh rate stays as the game sets it and only the interval changes.

## 40. GEKKO's charge QTE (static, Gemini lane checked by me, 2026-12-22)

- When a GEKKO charges and Raiden holds it off ("RushBlock"), the gauge `[esi+0x940]` starts at 100. A press adds 30, above 400 wins, below 0 loses.
- Per rendered frame the game takes `[esi+0x944]` (starts at 2) off the gauge (`0x00b65143`) and counts `[esi+0x948]` down from 360 (`0x00b6516c`); when it
  runs out the loss grows by 1 and the count restarts at 90. Without a press the gauge lasts 0.8 s at 60 fps and 0.2 s at 240. The shown gauge follows with a factor
  of 1.3 x 0.1 per frame (`0x00b650d0`). A second copy of the code has the same three at `0x00742f13`, `0x00742f58` and `0x00742ea0`.
- **Patch** (`[Fixes] QteFix`, `src/rushblock.inl`): whole 60 Hz ticks for both counters, `1 - 0.87 ^ scale` for the shown gauge. The loss also follows `QteEase`,
  like the other mash gauges. `tests/test_rushblock.cpp` compares it with the game's own steps at five frame rates.
- GEKKO's wire (`0x00b6e640`) counts presses and has no loss: nothing to fix there. Played on 2026-12-22, works.

## 41. More frame-counted timers (static, Gemini lanes checked by me, 2026-12-22)

Each of these ran once per rendered frame. The code around every site was read. Played on 2026-12-22
without a fault, but not every item was looked at on its own.

| What | Sites | Per frame | Now |
|---|---|---|---|
| em0040, two waits of 30 frames | `0x0066eacf`, `0x0066ed46` | `ADD [ESI+0x940 / 0x944], EBX` (EBX = 1) | whole 60 Hz ticks |
| BP count on the HUD: wait, roll | `0x00cecbb2`; `0x00cecc18`, `0x00cecc75` | +1; 1, 11, 111 or 1111 by size | whole UI ticks |
| HUD bars: ease, smallest step, wait of the trailing part | `0x00ced02b`, `0x00ced5f5`; `0x00ced031`, `0x00ced5fb`; `0x00ced225`, `0x00ced9a4` | 0.1; 0.5; -1 | UI time |
| Text shown letter by letter (which screens: unknown) | `0x00ccefcf` | +1 | whole UI ticks |
| Blade Mode state of Raiden, Sam, Wolf: countdown from 10 at `+0x8C`, ease | `0x00be4f2c`, `0x0089b32f`, `0x008ccc73`; `0x00be4f5e`, `0x0089b361`, `0x008ccca5` | -1; 0.25 | real time |
| Player value `+0x3BAC` moving to its target | `0x00bf2880`, `0x00bf28b0`, `0x00aa2199`, `0x00aa21c9` | 0.05 | real time |
| Items: wait before the next bounce | `0x005ecf6c`, `0x005ed105`, `0x005ed2b6`, `0x005ed562`, `0x005ed955` | +1 | real time |
| Fade of the `_DEB` / `_DEB0` layers of cut pieces | `0x005dad3d`, `0x005ddd3d`, `0x005de060`, `0x005de70b`, `0x005e684a` | 1/90 | real time |

- The piece fade only changes the alpha of those layers, not the age `+0x884` that section 14 works with, so section 14 does not depend on it.
- **Left alone:** `+0x30` of the same Blade Mode state (`0x00be4d65` and copies). It is compared with 1.0 only to skip the first frame, it is not a time.
- **Own mistake fixed:** the menu model viewers used the bare multiplier, which is in 60 Hz units on the variable path of the 30 fps mode, so they would
  turn twice as fast there. They now follow `g_uiScale`.
- Tables: `src/timesteps.inl`, `src/intcounters.inl`, `src/uicounters.inl`; hooks: `src/moretimers.inl`. `EnemyTimingFix` and `CounterFix` switch them.
  `tests/test_moretimers.cpp` runs the hooks at five frame rates against the game's own steps.

## 42. The remaining candidates of the timer search (static, 2026-12-22)

The rest of the Gemini lanes' list, read one by one. All ran once per rendered frame. The hooks are tested outside the game
(`tests/test_moretimers.cpp`). Played on 2026-12-22 in one
chapter without a fault (all sites matched); not every item was looked at, and what most of the HUD parts look like on screen is unknown.

| What | Sites | Per frame | Now |
|---|---|---|---|
| Two bosses' attack timer (600), faster while a part is broken | `0x00af9d61`, `0x00afa0dd`, `0x00afa46d`, `0x00819111`, `0x008194c9`, `0x00819899` | -20 on top of the scaled step | real time |
| The same bosses: contact frames, 10 frames without contact | `0x00818287`, `0x00aeb947`; `0x008182a4`, `0x00aeb964` | +1; -1 | whole ticks |
| Raiden, DLC characters: short window `+0xB90` (5 or 90) | `0x00bf2a87`, `0x00aa23bf` | -1 | whole ticks |
| em0130's end: explosions and end of the phase (80) | `0x00613092` | -1 | whole ticks |
| em0010: pull to a point | `0x00b3d0ce` | 0.1 | real time |
| em0220's wall probe, a prop's 15-frame wait, an object's wait `+0x8D4` | `0x0055e785`, `0x0040aeb2`, `0x005ca371` | 2 degrees, +1, -1 | real time |
| Weapon fade-out (its fade-in was already done) | `0x00be94de` | 0.2 | real time |
| Camera | `0x00dbd614`, `0x00dd1fe4`, `0x00dabf2e`, `0x00dae20e`, `0x00dc19dd`, `0x00dd1fcc`, `0x00dd126e`, `0x00dd1d04`, `0x00dd1ef2` | 0.03, x0.98, -1, -1, 0.01, 0.1, 0.05, +1, -1 | real time |
| Cut pieces: group slots, group delete after 60, two waits per piece | `0x00941ff6`, `0x00942175`, `0x00943422`, `0x0093ede5`, `0x005dda23`, `0x005dda55` | 1 | real time |
| HUD waits and blinks: part `0x00d2ac60`, item notice (180), `0x00d439c3`, `0x00d26xxx`, icon `0x00cd16f0`, `0x00cb5390`, bar roll-up, 5-frame hide, distance marker, hidden prompts, element trail, `0x00d2b0e9` (240) | `src/uicounters.inl`, `HUD_WAITS` in `src/moretimers.inl` | 1 | UI ticks |
| HUD slides and fades: `0x00cb9c42`, `0x00cb9f42`, `0x00cba262`, `0x00cba588`, ten in `0x00cba780` and `0x00cbad20`, `0x00d26548`, customise menu `0x009c0284`, result panel `0x00d3941f` | `src/timesteps.inl`, `src/moretimers.inl` | 0.1, 0.0714, 1 | UI time |

**BP count (corrected 2026-12-30):** `0x00cecb20` also returns its step, and `0x00d13c8a` adds that to the total beside the "+". Only the "+" was slowed down, so at 240 fps the total ran about
4 times too far and jumped back at the end (seen in clips: +519 counted as 2008). The hook writes the step of this frame back now. `tests/test_moretimers.cpp` checks that both always add up.
Played at 360 fps: 60 points a second, and total and "+" always add up (965137 + 153, 965202 + 88, 965290).

**Taken out again (2026-12-30):** `0x00b3b07b` (em0010) was called a wait here. It counts the hits a soldier takes before he guards (section 63).

**Left alone, with the reason:**
- `0x00dd2160` (0.2, camera): a share of the camera's movement in this frame, not an ease. Scaling it would change the picture.
- `0x00e03b90`, `0x006c3cfb`, and the camera functions `0x00dc52a0` and `0x00dcdf40`: no call and no pointer to them was found. `0x00daae1d`: its function has no known caller.
- `0x00b178ed` (em0040, ray test every 10 frames): the values 1 and 0 start different steps, so a repeated value would repeat a step. Not visible.
- `0x0060f2b5`: in an event handler; whether it runs per frame is not shown.
- `0x009b854f`, `0x009b8159`: options menu, stepped per key press.

## 43. Findings of the audit of our own patches (static, 2026-12-22)

- **Stick direction after a camera turn.** When the camera turns by more than about 174 degrees at once, the game sets `[player+0x37E8]` and keeps the
  stick's direction while it is above 0. It lost 1 per rendered frame (`0x00b93acd`, copy `0x00a9a7b8`), so the hold was 4 times too short at 240 fps.
  Now whole 60 Hz ticks (`src/intcounters.inl`).
- **Slow-motion ramps of Blade Mode** (`0x00bc285a`, `0x00bc287c`, section 13): the patch used `k * mult`; the exact form is `1 - (1 - k) ^ mult`.
  The step was about 4% too small at 240 fps. Now exact (`src/slowramp.inl`).
- **F9 off** did not switch off everything: the hooks that read the multiplier themselves and the mash counters still used it, which showed when
  the frame rate fell below 60. With F9 off they now see 1.0 and step by 1 per frame like the game. This matters for comparisons only.
- Played on 2026-12-22 (one chapter, up to 360 fps, F9 off and on) without a fault; all sites matched.

## 44. A sweep of the whole game code for frame-counted time (static, 2026-12-22)

The earlier scans looked for fixed patterns (`field += constant`, one form of ease). This time a small symbolic executor followed every function of the
game code (`0x00401000` to `0x00dd4000`; the engine part up to `0x00f90000` was listed too) and reported every value that is computed from its own old value
without a time factor, whatever the instructions look like. Tools: `evidence/timing-audit/` (not in the repository).

**Numbers.** 38,700 self-updates, 4,000 of them already scaled by the game. After removing loops, state numbers, counters without a limit and copies of the
same code, 3,863 groups were classified by a first reviewer (Gemini Helium; a part again by Claude Sonnet, 84% the same answer). Everything called a timer
went to a second, sceptical review with the state labels of the function; it refuted about 280 updates and left 236 open. Only updates that passed both were taken, and
I read the list of these. The tool that picks the constant and the scaling was run on the 476 sites patched by hand before: same choice for 470, the
other 6 are known special cases.

**What was new:**
- **Damping, `v *= 0.97` per frame** (100 sites): never searched before. Among them the player's own velocity in several states (`0x00b997d3`, `0x00ba327c`,
  `0x00bc631f` and the DLC copies), enemies' speed, and recoil. At 240 fps they stopped about four times too soon.
- **Eases and fixed steps** of enemies, bosses, camera and HUD that the old patterns missed: 408 sites.
- **Whole-number waits** (150) with other instructions than before, blinking HUD parts, and the **hold time of a button** (15 frames, `0x00b7a4d2`,
  `0x00b7a542`, `0x00b7a5c6`, `0x00b7a656`), which was over after 0.06 s at 240 fps.
- **Dice rolls.** In many states an enemy rolls "attack now?" on every frame until it succeeds, for example 1% per frame at `0x004595f8`. At 240 fps it
  rolled four times as often per second. (Did not work before section 65.) 1,117 calls of the generators `0x00dde2d0` / `0x00dde300` that decide a branch in enemy and character code now repeat their result
  for the same place and object within one 60 Hz tick. Random directions, effects and sounds are not touched.

**Patch** (`src/timers2.inl`, generated; `src/moresteps.inl`):
- 508 operands point at a scaled constant (as in section 34);
- 210 places call a small stub. Kinds: count up or down by whole ticks; a store after DEC; "limit reached exactly" (`CMP; JNE`), where a frame without a tick goes on
  as if the limit is not reached, so an event cannot fire twice; and `new = old + (new - old) * scale` for steps whose size is a variable;
- the first step of a counter from 0 is taken at once, because code that tests for 0 (a sound, a set-up) must not run twice.
- `[Fixes] EnemyTimingFix` and `[General] CounterFix` switch them like the older ones; `MoreTimingFix=0` or `EnemyDecisionFix=0` switches only this section off.

**Checks.** `tests/test_moresteps.cpp` runs 206 stubs next to the game's own instructions on the same registers, memory and x87 stack: identical at 60 fps, and
the right duration at 240 fps for the 191 that can be timed alone; the others are checked for the place where they go on. The constants picked by the tool (all but about 40 chosen by hand) were simulated with the game's own
expression from 60 to 360 fps against the 60 fps result. The signature test compares all 1,835 sites with the exe.

**First play (2026-12-22, two chapters)** was good, but the log and a question about the slider's flight after Sundowner showed several mistakes, now corrected:
- three stubs at `0x005b1ff1` overwrote the patch of Armstrong's wreck attack (section 13), which then did not install. The signature test now compares all hooks;
- five constants were arguments of a turn or animation call, not steps (`0x004e0909`, `0x006dc1c9`, `0x007e2ce9`, `0x0042e283`, `0x0042e6db`);
- 14 updates had been dismissed as one-time because the state number is increased just before them, although the code falls through into the next state and stays
  there (`0x004e1a51`, `0x00bc65c8`, `0x00bc65f2`, `0x0066f83e` and others).
- **The slider ride after Sundowner was too slow** (the player compared it with a video of the original). The ride is `P470_QTE`, player state `0x00591550` (`RiseBuildPl`).
  Its steering eases with `1 - 0.92 ^ step`, computed at the start of the function through the power function `0x00fdc1f0`, which the sweep did not know as a source
  of time. Scaling it again (`0x0059192e` and two more) made the steering about four times too slow at 240 fps. Removed.
- Every patched step with an unknown factor was then read again. Also removed: `0x005984e3` and `0x0065d3fc` (the factor contains time), 17 variable steps whose source could not be
  seen, and five sites that are one step per **button press** (`+0xCFC` is "pressed", `0x00b7a7c0` counts presses): `0x00b85332`, `0x008c870d` (getting up by mashing was four times
  as hard), `0x00c09124`, `0x00c0915f`, `0x00c0cf95`.
- Two loaded constants had a second job: the 0.1 at `0x00592447` (slider height) and `0x008bf6ab` (aim) is an easing factor and also the dead zone of the stick, so the dead zone
  became about 0.026 at 240 fps. The constants are the game's again; the results are scaled where they are stored (`0x00592455`, `0x008bf6d9`, `0x008bf746`). All 257 patched loads were
  followed on the x87 stack for a second use.
- The same check on the older tables found the camera transitions of section 34 (`0x00dd01b1`, `0x00dbdfaa`): `0.85 * getRate()^2 + 0.15` per frame. getRate() contains the multiplier, so
  0.85 has to be divided by it, not multiplied. The move to the shoulder camera and to codec calls took about five times too long at 240 fps.

**Left alone, on purpose:** 236 updates whose caller or step size cannot be seen in the code (helpers that add an argument, positions moved by a vector from elsewhere);
counters of loading and of resource retries; input buffers that section 31 already covers; events that must happen on frame 1, 2, 5 of a sequence
(`0x0042915b`, `0x0053c58f`, `0x00547523`); a one-time push at `0x0086701f` and copies; ray-test intervals of em0040. Uses of 1/60 as a constant and tests of the
step against 1 were also listed: all are correct.

## 45. Leaving the ground on uneven terrain, and the jump onto a missile (static, 2026-12-23)

Reported in GitHub issue 4 for 0.4.0 at 240 fps: running over the uneven sand of R-01, Raiden floats, drops and lands about every 0.6 s; not in the ninja run.
The boss-weapon switch was off in that session and patches nothing when it is off, so it is not involved. None of the mod's patches touches this code.

**Cause: three things of the normal run (actions 0, 2, 3) count rendered frames.**
- **Counter.** The character proxy (`[pl+0x764]`) counts physics steps without support at `+0x124` (`0x008e9a90`, one step per frame). The transitions of the three
  actions (for example `0x00c0ec30`) start the fall, action 0xB, when it is above 20 and the player is not grounded (`+0x8A0`): 333 ms at 60 fps, 83 ms at 240.
  `+0x120` (`0x008e98c7`) counts steps on something that is not ground, limits 60 and 120.
- **Push.** On the ground `0x00b7ade0` sets the vertical speed to 0 and writes the move of the frame anew (`0x00b7b0d6` -> `0x008e0c00`). The physics step adds
  gravity * dt^2 (`0x008e94f0`), which therefore never adds up: it is a constant speed of gravity * dt, 0.61 m/s at 60 fps and 0.15 at 240. A slope that falls away faster is lost.
- **Reach.** The look-ahead that clears the counter (`0x00b86ea0`, cast `0x008eb310`) contains the move of one frame.
- The ninja run (action 0x47) skips `0x00b7ade0`, does not read the counter and falls by a height, so it is right at every frame rate.

**Patch** (`src/groundcontact.inl`, `[Fixes] GroundFix`, default 1, all or nothing): the counters step by whole 60 Hz ticks; while grounded the push gets
`g / 3600 * step^2 * (1 / mult - 1)` added, which makes it 0.61 m/s at every frame rate; the look-ahead divides the move by the multiplier. In a small model of these steps on a
bumpy slope there were 34 to 56 falls in 20 s at 240 fps, and the same number as at 60 fps with all three; any one or two of them were not enough.
- Same file: the horizontal speed carried from the free run over an edge, `* 0.8` per frame (`0x00bdeab1`, `0x00bca3c5`). In `timesteps.inl`: the fall without the stick,
  `* 0.93` per frame (`0x00bc0544`; its twin with the stick was already patched).
- **Jump onto a missile** (`OvercomeMissileStatePl0010`, `0x00be03c0`): every frame it moves by the way that is left / (seconds left * 60). At 240 fps Raiden arrived far too early.
  The 60 at `0x00be05b8` is divided by the multiplier.

**Checks.** `tests/test_groundcontact.cpp` runs the hooks at six frame rates. Played on 2026-12-23 with a target of 360 fps: in a 23 s recording on the same beach
the repeated floating and landing did not occur; the missile jumps and the tower run went through. Whether the reported trouble in the tower run came from these places is not known.

**Running off steep ground (reported in issue 4 for 0.4.3, 2026-12-31).** The character is put on the ground below him twice per frame, not per 1/60 s:
- `0x00c06b51`, in the run and the ninja run (actions 2, 3, 0x47, flag `+0x3B68`) on surfaces with the attribute 0x30000000 (`+0x3B64`): up to 0.2 m;
- `0x00bf3082`, in the pass between the update and the physics step, only in the ninja run (`+0xBF0`, set by `DashStatePl0010` `0x00bdd54e`): up to 0.5 m.

The physics step then adds the same way again: with the flag `+0x118` of the proxy (also set by the ninja run) and no support, `0x008e9b46` lowers the vertical speed by the length of the
whole move. At 60 fps a step on a steep rock is longer than 0.5 m, so he comes off it and falls. At 240 fps the steps are short enough: he sticks to the rock and goes down along it, measured
up to 76 m/s at the start of R-07. Stepping off slowly falls the same at both rates (0.59 m/s per tick each second in six falls).
Copies: first snap Sam and Wolf `0x00abb852`, Sam in one place with 0.4 m (`0x0085c810`); second snap Sam `0x0089f06f` (0.5 m), Wolf `0x008a190e` and `0x008d375e` (0.25 m).

**Patch** (`groundcontact.inl` part 5, `GroundFix`): both snaps together may take him down by their largest way within the last 1/60 s. The physics step needs no change, it is proportional to
them. A step down is still taken in one frame, so stairs do not start a fall; while he goes up, only the share of one frame counts. `tests/test_groundcontact.cpp` runs down a steep rock, a
slope and stairs. A first version limited only the first snap and was not enough; a second one tried again in the frame after a miss, now the next try is 1/60 s later.
Not enough either on the steep side: the fall itself did not start.

**The fall check.** `DashStatePl0010` ends the ninja run in a fall when he is not supported and more than 0.5 m are measured below him at the start of a frame (`0x00bddc4b`, height `+0x41E4`
from `0x00b95720`, limit at `+0x160` of the player's parameters). Standing gives 0.35 to 0.37. On the same line of the rock (normal y 0.35) one step left a gap of 0.19 m at 60 fps, which is a
fall, and 0.05 m at 200 fps, which never was one: the gap grows with the length of the step, the limit does not. Divided by the step both are 0.15 to 0.2; about 7000 other values of the ninja
run stayed below 0.10, the limit is 0.135. **Patch** (part 6): the part of the limit above his radius is multiplied by the length of the step that made the gap (`0x00bddc68`). Played on
2026-12-31: he comes off at y 11.8 and 11.6, with F9 at 10.7 and 10.4. The smaller limit counts only after a frame of the run itself: a turn on stairs leaves 0.10 m, which the run closes
in its first frame (he fell there in the first version; four turns on the same stairs were right afterwards).

**Jumps in the tower run (R-00, reported in issue 4).** While he runs down the tower, "down" points to the wall. Two look-aheads wait for the end of a jump (action 0x39):
- `0x00b7ade0` stops the fall when the wall is within the speed of one 1/60 s plus 41 mm, 0.24 m at 0.2 m per tick, at every frame rate;
- `0x00b86ea0`, asked by `0x00b7fd30`, ends the jump. It does not turn its direction to the wall, so only a part of it counts: about 0.14 m.

At 60 fps one step is 0.2 m and mostly jumps over the first distance. At a high frame rate the first always came first. He then hung 45 mm off the wall, 4 mm too far for the second: in a recording
the end of the jump took up to 5.9 s (0.3 to 0.6 s at 60 fps), and a jump is only accepted after it. **Patch** (part 7, `0x00b7fd47`): the jump also ends when he falls or hangs within 0.14 m of
the wall. Played on 2026-12-31: four jumps ended after 0.45 to 0.55 s.

**Not a fault:** the slow motion after a part of METAL GEAR RAY is cut asks for 60 frames at rate 0.01 (`0x00ae9c45` -> `0x00b7ab80`) and is counted with the multiplier
(`0x00bc27f1`): 1.0 s at every frame rate, as in the player's clip.

## 46. Camera snapping to a new target (static, 2026-12-23)

Reported in GitHub issue 4: at 240 fps the camera jumps to another enemy or weak point almost at once, most visible against METAL GEAR RAY.

**Cause 1, a mistake in the game.** The boss cameras do read the multiplier, but turn the share `k` of an ease into `k ^ mult` (power function `0x00fdc1f0`) instead of
`1 - (1 - k) ^ mult`. Both are `k` at 60 fps. At 240 fps 0.3 becomes 0.74 per frame instead of 0.085: 99.99% of the way in 33 ms instead of 51%.
The state is `0x00dd1c90` with `[cam+0x8B4]` = 1 (RAY, `0x00dc98b0`), 2 (tower), 3 (`BELL`), 4 (`NEWTOWER`). 78 calls between `0x00da1000` and `0x00dc9d12` / `0x00dca70f` use the
result as a share; six more are part of easing curves and six have k = 1.

**Cause 2, shares without the multiplier** in the cameras for normal enemies: lock-on blend 0.08 (`0x00dc6f9f`), yaw 0.3 and 0.1 (`0x00dc3f10`, `0x00dc3f92`), pitch (`0x00dc4175`);
battle and free camera: followed point (`0x00dc6e46`, `0x00db3613`), height 0.2 (`0x00db257a`, `0x00db376a`) with a blend over 120 frames (`0x00db2607`, `0x00db37f7`), automatic
turning (`0x00da44bc`, `0x00da4561`); a camera that follows an animation adds 1 per frame when the animation has no step (`0x00dbd2a6`).

**Patch** (`src/cameraease.inl`, constants in `timesteps.inl`, `[Fixes] CameraFollowFix`): the 78 calls go to a function with the right formula; shares of 1 or more, and F9, use
the game's own. The others get `1 - (1 - k) ^ mult` or a scaled step. `tests/test_cameraease.cpp` compares the gap after the same time at seven frame rates. Played on 2026-12-23 at a
target of 360 fps: in 65 s of the RAY fight no sudden jump to a new target; the sharpest changes of the picture were the ends of Blade Mode, a parry, objects in front of the camera and
turns over several frames.

**Left:** the view step in RAY's mash QTE on the tower went away with section 47 (see section 48). The turn limit at `0x00dbe5c9` was not followed. The same wrong formula exists in
enemy and player code (for example `0x0047d3cc`, `0x00551893`, `0x00b8032e`, `0x00bdb48b`), not patched yet.
- **Crash in 0.4.1 (issue 16, fixed 2026-12-24):** the hooks for the followed point, the automatic pitch and the lock-on pitch replace plain x87 loads, so the game keeps using its
  registers. For a share of exactly 0 or 1 (or outside) `EaseShare` went on to the game's pow `0x00fdc1f0`, which changes EAX, ECX and EDX; the next `FLD [ECX+0x20]` read address
  0x1FFA0. Found by the reporter in a crash dump. `EaseShare` now returns such a share as it is and keeps every register. The other hooks were checked for the same mistake: none.

## 47. The same wrong formula in enemy and player code (static, 2026-12-23)

Section 46 found `k ^ mult` used as the share of an ease in the cameras. A small tracker followed the result of all 546 calls of the power function below `0x00da0000` through
the x87 code to the place where it is stored. Most are right (`x *= k ^ step`, `1 - k ^ step`). 75 are not:
- **60 shares of a gap** (`x += (target - x) * k ^ step`): enemies' aim and turn values, and characters pulled to their partner in a grab or paired attack
  (`0x0046ae6c`, `0x00b9a628`, `0x00bea683` and copies). At 240 fps they were at the target within one or two frames.
- **5 for Raiden's glide toward the target of an attack** (`+0x1020`): the result is a speed, multiplied by the step again when it is used (`0x00c06c90`).
- **10 forces of swinging or hovering bodies** (`0x004998eb` and copies, `0x006154b4`): 0.002 to 0.02 per frame, multiplied by the step afterwards. As `0.02 ^ 0.25` the force
  was 0.38 at 240 fps, 19 times too strong.

**Patch** (`src/easepow.inl`, `[Fixes] EnemyTimingFix`): the calls go to functions that give the 60 fps result over the same time. In slow motion the game itself uses
`k ^ slow` at 60 fps; that is kept, also for the cameras of section 46. Three eases have a largest step of 0.1 per frame, now scaled (`0x00481a25`, `0x006bde75`, `0x007b3cb5`).
`tests/test_cameraease.cpp` checks shares, speeds and forces at several frame rates and slow-motion factors. Played for about eight minutes without a visible fault; which enemies are affected was not traced.

**Diagnostic for the menu flicker of issue 4** (`src/uidiag.inl`, `[Display] LogUiOrder=1`, off by default): the UI is queued by several worker threads and sorted by an order number,
then by arrival. The log shows every 2 s whether quads of different threads share a number, which quads change colour or texture for a single frame, and which change most often.

## 48. RAY's throw cut short, cut trees flying apart (measured in the running game, then static, 2026-12-23)

**The scene after RAY's throw.** At high frame rates the shot of Raiden hitting the tower was missing. The player state is `0x00548800` (action `0xF8`), RAY's `0x00558d60`. When RAY's
last animation ends, event 3 is raised (`0x005597da`), the fight script plays `pl0010_908a.mot` on Raiden, and the script of the next part, "btl_ray02_2_end" (`0x00d60590`), waits before it
asks for "btl_ray02_3_start". That wait is `INC [ESP+0x10]` at `0x00d60787`, compared with 120: one per rendered frame. Measured: 0.43 s at about 260 fps instead of 2 s.
The earlier sweeps looked at counters in objects; this one is a local of a script. A scan of every script loop that waits for the next frame
found no other whole-number counter of this kind.
- **Patch** (`src/intcounters.inl`, `[Fixes] EnemyTimingFix`): the `INC` adds the whole 60 Hz ticks of the frame. Played on 2026-12-23: 2.13 s, and the shot of the impact is back.

**The view step in the mash QTE on the tower** (section 46, "Left") is gone in the recording made with section 47: its two eases, `0x00549ade` and `0x00549bcf`, are among the 75.

**Cut trees and lamps: no fault of the frame rate, nothing patched.** The upper part starts inside the stump, and Havok pushes the two apart. The original game does this too.
- Each physics step removes a share of the overlap: tau 0.3, damping 0.9 (`0x011c00b0`, solver type 1), speed = tau / damping * depth / dt (`0x011b3078`, `0x011b5800`). The game does
  one step per frame, so this speed does grow with the frame rate.
- For a cut tree it does not matter: the overlap is so deep that the part reaches the limits of its body, 7.32 m/s and 10.2 rad/s, in the third step. Measured at 200 to 300 fps
  (nine trees) and with F9 at 60 fps. How fast it falls to the side depends on the cut (6 to 10 rad/s across the trunk).
- Tried and removed: scaling tau and the five values derived from it (`hkpWorld` `+0x1F4`, `+0x1FC`, `+0x240..0x24C`) by the frame multiplier. The trees behaved the same.
  It would change every contact and joint, and no other fault is known that needs it.
- `hkpRigidBody`: `+0x170` centre of mass, `+0x1A0` inverse inertia and mass, `+0x1B0` linear velocity, `+0x1C0` angular velocity.

## 49. The logo of the main menu too fast (clips, movie file, static, 2026-12-23)

Reported in GitHub issue 4: the lightning on the main-menu logo depends on the frame rate.
- **It is a movie.** Logo and lightning are `movie_ui/Title_Alpha.usm`: 136 pictures at 30 per second with an alpha channel, repeated. Comparing each picture of a clip with the file gives the speed:
  the player's clip at 240 fps shows about 240 pictures per second, eight times too many, and 60 while the game ran at 60. Tunahan's clips at up to 360 fps show 30, on the title screen and
  in the main menu. The player had come back to the menu after 25 minutes of play. Returning after half a minute of play, or minimising the game for 8 s, does not cause it here.
- **Mechanism.** Per drawn frame `0x00dfab30` asks the movie library whether the next picture is due (`0x012e2580`, called at `0x00dfab86`). When the clock of the library is ahead of the movie the
  answer is always yes, so each drawn frame moves it one picture. The original menu runs at 30 fps, where this is the right speed. Why the clock is ahead is not known.
- **Patch** (`src/titlemovie.inl`, `[Fixes] LogoMovieFix`): for files in `movie_ui/` a picture is also due only when its own time has come. Cutscene movies are untouched. `tests/test_titlemovie.cpp`.
  Played 2026-12-23 with the patch: 30 pictures per second. The patch had nothing to hold back (no "clock ran ahead" line), so it is only proven by the unit test.

**Menu flicker, what is known now.** It happens while a box is open over the menu. Measured in the player's clip (30 frames per second, 1280x720), part by part, box open:
- In a bad frame every part drawn after some point has about a quarter of its opacity (black texts too, so it is alpha, not colour). The point can fall between a row and its text. Later in the
  drawing order, in the box, the parts are often right again. In most frames of the clip some parts are too faint. On Tunahan's computer the same screen is steady (clip of 2026-12-23).
- 0.25 is also the time multiplier at 240 fps. Whether that is a coincidence is open.
- The menu is not shown from a texture: no quad of the types 1 to 8 (`+0x78`) is queued while the box is open.
- **Frame layout.** `0x00a4f560` runs two jobs at once: game logic (`0x00a4d130`) and the drawing of the queue of the last frame (`0x00a4d150` -> `0x00f9ae10`). Then the main thread queues the
  next frame (`0x00a51080`, layouts on several workers). Queued parts are built new for each frame.
- **Checked and not the cause at the title screen:** a queued part is not changed before it is drawn, not even when the drawing starts 4 ms late. The shared colours of the UI manager
  (`0x01dc2020` to `0x01dc205c`) are only written in its constructor and in `0x00d1e1e0`.
- **With the box open, 38 s at 240 fps on Tunahan's computer (1920x1200), half of it with the drawing 4 ms late:** no part changed between queue and drawing, none was queued with a different
  opacity, no jump in the clip. So neither 240 fps nor the overlap of the two jobs is enough. The player says that it does not depend on the frame rate and suspects 2560x1440. This screen
  cannot show that, so the next measurement has to be the player's.
- **Diagnostic** (`LogUiOrder=1`): "ui alpha" = parts queued with a clearly different opacity than in the last frame, "ui race" = parts changed between queue and drawing, "ui list" = the queue
  when the number of parts changed, "ui gpu" = blend states and shader constants that differ from the last frame.
  `UiDrawDelay=N` starts the drawing N ms late, `-N` switches that on and off every 4 s.

## 50. Enemy moves that are too slow at high frame rates (static, 2026-12-23)

Reported by a player on Nexus: boss Sam, after losing his sword, charges and grabs slowly and at close range.
- Boss Sam is Em0020 (dispatcher `0x00438a80`). His lunge without the sword is `0x00430290` (animations 0x144, 0x145, 0x149). Closer than 9 units the animation speed is
  `distance / 9 * [+0x910] * 1.2` (`0x004303b9`); from 9 units on it is 1.2. `[+0x910]` is the time step, and the animation is scaled by time again, so at 240 fps the
  lunge ran at a quarter of its speed, only at close range.
- This is the mistake of the jump (section 25) and of Blade Mode (section 13, cause 7): a speed that already contains the step. The sweep of section 44 looked for changes **without**
  time, so it could not find time counted twice. A scan for `[+0x910]` and getRate() stored in a field (183 places; most are distances of one frame, which is right) found:

| What | Where | Patch |
|---|---|---|
| Sam's dash, animation speed for the distance | `0x0042799b`, `0x0042af85` | step / mult |
| Sam's lunge without his sword | `0x004303b9` | step / mult |
| Sam pushed back, start speed 0.1 | `0x0042feaa`, `0x0043010a` | constant / mult |
| start of a fall, -0.03 (three copies) | `0x00637757`, `0x00729657`, `0x00b4b247` | constant / mult |
| jump of an enemy class, 0.03 | `0x005f75cb`, `0x005f96af` | (2 + mult) / (3 mult), as for Raiden |
| `speed = speed * 0.8 * step` per frame (three copies) | `0x004e4e7e`, `0x006e200e`, `0x007e7b0e` | 0.8 ^ mult / mult; it stopped far too soon |

- **Patch:** `src/stepspeed.inl`, `[Fixes] EnemyTimingFix`, the jumps `JumpFix`. Same as the game at 60 fps. `tests/test_stepspeed.cpp`.
- **Left alone:** `+0x894` in `0x004290a0` and `0x004229c0` (Sam): the position comes from a path in these states, so the value should not matter; blend times at `0x004c0911`, `0x004ce230`.
- Played 2026-12-23: from the red flash to the hit 1.0 to 1.3 s at 200 to 240 fps, 1.2 s at 60 fps. Every lunge was parried, so the grab itself was not seen.

## 51. Monsoon's wheel does not come far enough (static, 2026-12-23)

Reported in GitHub issue 4 with a clip (0.4.0 at 240 fps): the "wheel of death" stops short, so the player has to run to it to parry.
- Monsoon is Em01a0. The attack is `0x00531070` (animation 0x32); it creates the object "Yoyo" (`0x000f00d5`, class `MonYoyoObj`), which moves by itself: `0x0053b0f0`.
- **Rolling** (`0x0053b9fc`): `speed = (speed + 0.018 step) * 0.98 ^ step`; forward vector `speed * step` (`0x0053ba3d`); the velocity `+0x1840` eases to that vector; position += velocity * step
  (`0x0053bac1`). The step is in it twice, so in the same time the wheel goes a quarter of the way at 240 fps. The way back (`0x0053bf63`, `0x0053bf7a`) has the same fault.
- **On the ground:** `+0x18a4` counts frames of contact, and above 30 the wheel starts to roll: after 0.13 s instead of 0.5 s at 240 fps.
- **Turning to the player:** 0.3 of the gap per frame (`0x0053b372`, `0x0053c0cf`); only its largest step was scaled by the game.
- **Patch** (`src/stepspeed.inl`, `[Fixes] EnemyTimingFix`): as in section 50; the ground counter in 60 Hz ticks from the sixth frame on. `tests/test_stepspeed.cpp` runs the roll: within 3%
  of the way at 60 fps, and `way * mult` without the patch. Played 2026-12-23: the wheel reaches the player again.

The scan of section 50 only looked at fields. The wheel's value goes over the stack and a matrix helper (`0x01436f2c`), so a second scan follows values through the x87 stack, locals and that helper.
It finds the known places and, besides the wheel:
- `cScrObj` (stage objects): angle += speed * getRate() * getRate() / 60 (`0x009f8739`). Patched in the same way.
- **Not patched:** life times of cut pieces (`BehaviorDebrisActor`, `BehaviorDebrisArmor`, `BehaviorDebrisEmActor`, `Em0010DebrisActor`: `0x005dab78`, `0x005dabc5`, `0x005ddfda`, `0x005de545`, `0x005de5ae`,
  `0x005e6685`, `0x005e66ee` and copies) are seconds * rate, so pieces stay up to four times longer at 240 fps. Correcting it would make them vanish sooner than players of the mod know.

## 52. Moves that go too short or too far (static, 2026-12-23)

Sections 50 and 51 followed values inside one function. A value can also be stored in one state of an object and used in the next, so this sweep compared every field with all its users.
- **Units.** `+0x890..0x898` is a velocity per 60 Hz frame; the engine multiplies it by the step (`0x00ac41b0`, Raiden's classes `0x00b7ade0`). Root motion (`0x0044fd10`, `0x00e332b0`), `pos - [+0x900]`
  and the difference of two points on a path are the way of **one rendered frame**: the step is in them already. `0x00a581b0` and `0x008e0c00`/`0x008e0c50` want such a way.
- **Too short, a frame's way used as a speed:** Blade Wolf's running jump (`+0x5454`, and `0x008b2f5b`), em0220 following a path, em0040 released in the air, GEKKO leaving a jump path, the end of flight paths
  (21 places), aim in front of the player (`0x005624e5` and copies: 1/16 at 240 fps; `0x00b24b41`: 1/4), soldiers that count as stopped below 0.01 per frame.
- **Too far, a speed added once per rendered frame:** Raiden's 0.7 per frame (`0x00b9a069`, `0x00ba808f`) and `0x00bc6387`, `0x00bc6627`; the DLC characters `0x008ad94f`, `0x0087f946`, `0x0087fab4`, `0x0087fdd9`;
  the turn of the slider (`0x005919bf`); Monsoon (`0x0054038d`, `0x00540907`); em0220 flying back; em0080 pushed back; em0180 turning on; the lean at `0x004faf86`, `0x004fb238`.
- **Patch:** `src/movespeed.inl`, 112 places, `[Fixes] MoveSpeedFix` (needs `EnemyTimingFix`). A speed that is damped as `k ^ step` gets the factor `(1 - k^m) / (1 - k)`, so the whole way is the one at 60 fps.
  Only the frame multiplier is taken out or put in, never slow motion. `tests/test_movespeed.cpp` runs every generated stub and whole moves.
- **Not patched, correct as they are:** `0x008adbe7` (0.4) happens once, at the start of a move; `0x00674c08` hands over the way of one frame, as wanted.
- The turn helpers are in section 54. The 112 places were played on 2026-12-23.

## 53. Radar: the map does not fit its icons (static and measured in a recording, 2026-12-23)

Reported by the player at 1920x1200: the map moves in a wrong way and the enemies' red dots go through walls. Not a timing fault.
- The buildings on the radar are a 3D model (`RadarMapObj`) that `cRadarMapManager` (`0x00c46690`) puts in front of the game camera. The frame, Raiden's mark,
  the grid and the icons are UI. `0x00c2fd40` takes the frame's centre in UI pixels (1094, 144 on 1280x720), asks `ScreenToWorld` (`0x00d9fab0`) for the world
  position there and builds the model's matrix; the same matrix and `WorldToScreen` give the pixels of the icons.
- **Cause:** our own HudAspect (section 26). It scales what the UI draws, so at 1920x1200 the frame's centre moves from y = 240 to 276, and the way of an icon from
  the centre shrinks by 10% in y. The model kept its old place. 16:9 screens are not affected.
- **Measured** in a 60 fps recording, Raiden standing and turning: the map turns around a point 30 to 36 pixels above his mark (22 pairs of frames, steps of 6 pixels).
- **Patch:** `src/radarmap.inl`, 6 calls, part of `[Display] HudAspect`. `0x00c2ff1a` gets the point where the centre is really drawn; the four icon calls
  (`0x00c46cef`, `0x00c46d76`, `0x00c46df5`, `0x00c46e7e`) go through the same wrapper as the other markers; the grid's call (`0x00c4696f`) keeps its way in screen pixels.
  `tests/test_radarmap.cpp` compares where the model and the icons are drawn at five sizes. Confirmed in game by the player.

## 54. Turning towards a target (static, 2026-12-23)

The game turns things with a few helpers that take a share of the angle that is left and a largest angle, both per call.
- **Characters turn too fast.** `0x00a8db10` (49 calls), `0x00755760`, `0x00b069d0`, `0x00660780` (43 of 45 calls), `0x00848b40` (5) and the slerp `0x00ddefe0` get constants:
  shares from 0.05 to 0.35, largest angles from 3 to 16 degrees. At 240 fps they run four times as often. Some callers scale the largest angle by the step already; only the share
  is corrected there. Two calls (`0x0075ad09`, `0x00b0bf39`) pass `1 - k ^ step` and were right. Five slerps were corrected before (section 44).
- **Homing bullets and missiles turn too slowly.** `0x00acc460` (39 calls, `BehaviorBulletBase` and its classes) multiplies the share and the largest angle by the bullet's step
  (`+0xf20`), because its last argument is always 1. In 35 calls the largest angle contains the step already, so at 240 fps the limit was a quarter of the original.
  This helper was first listed as too fast; reading every caller showed the opposite.
- Three calls pass `k ^ step` as the share (`0x00ad4694`, `0x00adb84c`, `0x00b00a90`): it grows towards 1 with short steps. The step is taken out again.
- **Patch:** `src/turnspeed.inl`, 143 constants and 40 calls, `[Fixes] TurnSpeedFix` (needs `EnemyTimingFix`). Shares become `1 - (1 - k) ^ m`, constant limits `k * m`, limits
  with the step twice are divided by `m`. Slow motion is not touched. The tables come from `turngen.py` (not published), which walks back from each call to the constant.
  `tests/test_turnspeed.cpp` turns characters and missiles at 60, 120, 240 and 360 fps.
- **Armstrong turns too slowly (reported in issue 4 for 0.4.3, 2026-12-31).** The helper that most enemies and the players use, `0x00a984b0` (vt+0x308: share, smallest angle,
  largest angle, offset), multiplies the share and the largest angle by the object's rate. 84 of its about 1300 callers pass `limit * [obj+0x910]`, so the limit had the step twice: a
  quarter of the turn at 240 fps. 37 are Armstrong's (Em0700), 38 the DLC Armstrong's (Emc700, `0x0084014c` to `0x00852ef3`), the others are in RAY (`0x00aec399`), a few more enemies and one
  move of Raiden (`0x00ba2b5a`). In the reporter's clips the grab follows Raiden at 60 fps and runs past him at 240. These loads now give the step without the multiplier
  (`FldStepNoMult`, `FmulStepNoMult`), slow motion as in the game. No other helper that applies the step itself gets a value with the step in it.
  Played on 2026-12-31 at about 190 fps: he turns with Raiden again. The DLC fight was not played.
- **Left alone:** `0x004ef95c`, whose result does not seem to be fed back. Played on 2026-12-23: nothing wrong seen.

## 55. Switches for film grain and the Ripper Mode and Blade Mode glow (static, 2026-12-24)

Asked for in issue 14. All in `src/screeneffects.inl`, `[Display]`, default 1 = as in the game.
- **`FilmGrain`:** the last full-screen pass `0x00a20b10` draws with the shader object `0x01edcea8` (`FilterShaderGatherNoise`), or with `0x01edce10` (`FilterShaderGather`) when
  a virtual of the player asks for it. Both shaders do the same colours, bloom add and brightness; the first also multiplies the picture by `lerp(1, noise * colour, strength)`
  (constants c189 and c190, values at `0x01b83d40` and `0x01b83d50`, set per area). With 0 the pass always takes the plain shader: the operand at `0x00a20c59`.
- **`RipperGlow`:** Ripper Mode (`0x00b85190`) starts effect 100 of package 0x10010. Entries 10 to 12 cover the screen (red edges), the others are sparks and fire on the body.
- **`BladeModeGlow`:** the player's slow-motion update `0x00bc27a0` starts effect 2 of package 0 (dark frame, blue dots and flare) in Blade Mode, and effect 0 (blue frame) in Ripper
  Mode and in timed slow motion outside Blade Mode.
- `0x00f12490` creates the entries of an effect and leaves out those with bit 0x20000000 at entry `+4`. The hook at `0x00f12586` also leaves out full-screen entries (int16 `+0x0e` = -3)
  of the effects above: package at emitter `+0x60`, effect at `+0x68`. Slow motion, sounds and the red low-health edges (a UI layer, section 26e) do not depend on them.
- `tests/test_screeneffects.cpp` runs the hook. Played on 2026-12-24: all three work, the low-health edges stay.

## 56. Bridge prompt, Raptors in the lab, Sliders, GRAD (static, 2026-12-24)

Reported in GitHub issue 4 with clips (0.4.2 at 240 fps). The sweep of section 44 looked for a constant added per frame. These are the forms it missed: a value from a
parameter file or a function argument, a step counted per button press, and a movement next to a counter that the mod had already corrected.
- **Bridge prompt (`OvercomeBridgeStatePl0010`, `0x00bcb5b0`).** Every press adds `step / 60 * 60` (`0x00bcbf93`) and three are needed: 3 presses at 60 fps, 12 at 240, in about a second.
  The 60 is divided by the multiplier.
- **Raptor out of its tank (em0060, `0x00447ab0`, copy `0x0077e230`): the mod's own mistake, since section 44.** After the jump the game lets it down by 0.2 per frame for 5 frames.
  The mod counted the 5 frames in real time but left the 0.2 alone, so at 240 fps it went down by 4 instead of 1 and ended up below the floor (`0x00448023`). Being let down in the tank
  (`0x00447c51`) had no time in it either.
- **The same mistake with boss Sam:** `0x0042a121`, `0x0042a3ca` (0.06 and 0.03 per frame sideways; only the height next to them was corrected).
- **Slider (em0120 and two copies):** the climbing speed grows by a parameter per frame (`0x004db970`, 26 calls), sinking has no step (`0x004db8de`), and so has the acceleration of the
  attack from the air (`0x004e61c0` and others, 18 places). The same in em0100 (6 places) and in a gauge of a DLC character (`0x008c69a8`).
- **GRAD (em0190 and copy):** it looks 10 or 14 frames ahead for walls with the way of one rendered frame, so at 240 fps only a quarter as far (21 places). While flying, 0.08 of the
  gap to its place per frame (`0x0050009b`). Its walking speeds have the step. Whether this explains the clip, where it moves back very fast, is **not known**.
- **Pulled towards the target during attacks:** 0.1 or 0.2 of the gap per frame in 12 places (`0x0045aa97`, `0x0052d157`, `0x00540da0`, `0x00b64006` and others).
- **Patch:** `src/movespeed.inl`, `[Fixes] MoveSpeedFix`: 51 more stubs, 44 more constants, 3 hooks. `tests/test_movespeed.cpp` counts the presses, lets the Raptor down, lets a Slider climb
  and GRAD fly at 60 to 360 fps, and shows that the unpatched moves fail.
- **Left alone:** `0x005b25aa` (has the step). `0x00bae8d2` was left alone here and is corrected in section 57.
- Played on 2026-12-24: the bridge prompt and the Raptors are right. The Sliders needed section 58. GRAD not played.

## 57. Moves of the third timing sweep (static, 2026-12-24)

A search for more faults like those of section 56. Numbers: 60 against 240 fps, worked out from the code, not measured.
- **The mod's own mistakes (a timer made real time, the movement next to it not):** Raptor pushed back after a hit, `-0.025 * time left` per frame (`0x00451b08`, two copies), about 4 times
  as far; one kind of falling bullet, whose gravity had the step but not its way (`0x00ada3d4`); the largest climb of a hovering vehicle, 0.03 per frame (`0x005d066d`, two more).
- **Slider along a path and sideways:** a parameter is the way of one frame (`0x004e569d`, `0x004e468d`, 0.05 at `0x004e43af`, with copies): 4 times as fast.
- **Playable Sam, four slides:** the way per frame shrinks with the step but is added per frame (`0x0087ac56`, `0x0087b3d7`, `0x0087b656`, `0x0087bd36`). What is left per frame is 0.96, 0.84 or a parameter.
- **Monsoon:** flying at Raiden gains 0.08 or 0.03 of a direction per frame while 0.97 is kept with the step (`0x0053fce9`); hovering has neither the way nor the phase in time
  (`0x00522abb`, `0x00522ae6`, `0x00522d19`, `0x00522d44`); what he throws turns after Raiden by 0.1 of the angle (`0x0052e978`, `0x005381a3` and others).
- **Raiden:** narrow beams, 0.05 to 0.25 per frame in three states (`0x00bad4d6`, `0x00bae739`, `0x00baf0d4` and others; in the first state the same number is the distance of the ray casts,
  which stays). Every step follows a ray that hits something; whether it is the walk itself or a correction towards the beam is open, but it is a way per frame in both cases. Three scripted jumps, a share of the gap equal to the part of the time that has passed, and a height (`0x00bdfd66`, `0x00be0862`, `0x00be0265`); pulled to a target, 0.3 of
  the gap (`0x00b985ed`, `0x00b98c80`; the same number goes on to a turn that has the step); quick turn in the ninja run, stick let go by 0.15 in one frame (`0x00bdd7a7`).
- **Raiden's attack in the air without a target (`0x00ba138d`):** a speed is added per frame. With a target the sum is written new every frame and is right, so only the way through
  `0x00ba1336` is scaled.
- **Five kinds of enemies pulled to the player,** 0.1 of the gap (`0x0046b72d`, `0x006a754d`, `0x0079eedc`, `0x0078f4b5`, `0x006289ae`, `0x0071ad1e`), and GRAD's turret and aim
  (`0x00504593`, `0x005045a6`, `0x0050fb03`, with copies).
- **Patch:** `src/movespeed.inl`: 12 more stubs, 51 more constants, 14 hooks. `tests/test_movespeed.cpp` runs every hook with stack and registers checked, and Sam's slide, the Raptor's push,
  Monsoon's flight and hovering at 60 to 360 fps. `tests/check_signatures.py` also compares the values of the constants with the game.
- **Not covered:** 65 of 106 player state classes, most physics impulses, menus. GRAD's fast retreat has no explanation yet. Played on 2026-12-24: the bridge and the Raptors are right, the Sliders
  still arrived too fast (section 58).

## 58. Moves along a curve (static, 2026-12-24)

The Sliders still arrived too fast with sections 56 and 57 (played at 200 to 360 fps). They fly in along a Bezier curve (state `BezierMove`, `0x004e5090`).
- **`0x00a581b0(out, distance, t)`** goes `distance` further along a curve and returns the new `t`. The step has to be in the distance. The earlier searches looked for sums and for moves
  through a virtual call; here the place is simply overwritten with a point of the curve.
- **Without the step:** Slider, 0.25 per frame (`0x004e521c`, two copies): 15 units a second at 60 fps, 60 at 240. Its roll out of a curve, 0.005 per frame (`0x004e5323`), while rolling in was
  corrected already. Boss Sam, 0.49 per frame (`0x004229c0`). Two groups of enemies, 0.3 (`0x004802b0`) and 0.15 (`0x0062ff40`) per frame, and enemies on a rail (`0x004815f0`, `0x00481c90`,
  `0x00482270`, `0x00491ba0`), all with two copies: speed, and a push that keeps 0.7 per frame.
- **`0x00418220` (boss Sam)** returns `max(0.4, 0.0392 * way * step)`. One state multiplies this by the step again, two do not use it at all. The step is taken out there and put into the two.
- **Right already:** 13 calls that pass the length of this frame's root motion, and those with the step.
- **Patch:** `src/movespeed.inl`: 35 more stubs, 7 more constants. `tests/test_movespeed.cpp` runs them at 60 to 360 fps. Played on 2026-12-24: the Sliders arrive at the right speed. Boss Sam and the others not played.

## 59. GRAD: one slow frame, and height (static, 2026-12-25)

Issue 4 reports two GRADs that are too fast (0.4.2 at 240 fps). Both are `Em0080` and were right again with section 58, measured on 2026-12-25 against the original 60 fps: from sight to the
smashed car in R-03 0.75 s and 0.77 s (0.16 s in the 0.4.2 clip, `0x004802b0`); along the rail at the end of R-02 2.8 units a second in both (`0x00491ba0`). Its fast retreat is the game's own:
18.6 units in 0.55 s at 60 fps. The faults below are in the other GRAD, `Em0190`. They were found by reading its code; nobody reported them.
- **A move along a curve takes its speed from one frame** (`0x0050fdc0`, copy `0x008019b0`): while it starts, `+0x928` keeps the largest change of its place on the curve in one frame
  (`0x00510047`); afterwards that is added every frame (`0x00510101`). At an even frame rate this is right, but one slow frame near the end of the start sets the speed of the whole move.
  Worked out from the code: 1.5 s at 60 fps and at an even 240 fps, 0.52 s after one frame of 12.5 ms.
  Now the change is kept per 60 Hz frame and multiplied by the step.
- **Height:** GRAD goes to its height by a share of the gap that has the step, but the limits of that way do not: 0.15 per frame for hovering (`0x004fd330`), 0.1 or 0.12 in six other states, all with
  copies. Far from its height it went up and down 4 times as fast at 240 fps.
- **Patch:** `src/movespeed.inl`: 4 more stubs, 32 more constants. `tests/test_movespeed.cpp` runs both at 60 to 360 fps, the curve also with a slow frame.
- **Played** on 2026-12-28 in R-03 (phase `0x330`, about 180 to 260 fps), 65 s of the fight recorded: no fault seen. Beside the recording at 60 fps the entrance runs at 23.4 to 23.8 and
  23.3 to 23.9 units a second, the leap (action `0x14`) reaches 47 and 50 sideways and 25.4 and 25.4 upwards. The move along a curve of the first point did not occur in the recording.

## 60. Blood stains that stay on the floor (2026-12-26)

**Measured** at a place where the game itself keeps dripping blood (the fight with Sam in the tunnel, prologue), reading the list of live
effects from outside, with the mod at 180-250 fps and with F9 at 60 fps:
- The stains are effect 94 of package 0 (three layers). They live 3.17 s with the mod and 3.20 s with F9 (57 and 34 stains of layer 0), with
  the same alpha curve. So the mod does not shorten them; about 3 seconds is the game's own time.
- The effect pool holds 10,000 effects; about 100 were in use.

**Structure**
- `EspListThread` (vtable `0x016dfcc8`): `+0x0C` pool size, `+0x10` count, `+0x18` first node, `+0x1C` end node; node = effect, previous, next.
- An effect: `+0x60` package, `+0x68` effect number, `+0x40C` entry, `+0x4C` class, `+0x118` age in 60 Hz frames, `+0x25C` alpha, `+0x398`
  spawn number (`0x00f42209`).
- A stain is class 0 without a parent (`+0x50` = 0). Its fade is `0x00ef9d70`, called only from `0x00f0b0a8`: from the start frame on
  (150, some layers 50) alpha is multiplied by 0.9 per frame, below 0.01 the result 0 deletes the effect. Nothing else ends it.
- Effects 94, 97, 98, 99, 325 and 327 are all built this way: class 0, turned 90 degrees with a random direction, no speed, no growth.
  Only 94 was seen in this measurement; 99 in an earlier one. The others are included because of their data.

**Patch** (`src/bloodstains.inl`, `[Debris] KeepBloodStains`, default 100 splashes, 0 = off, at most 300)
- The call at `0x00f0b0a8` goes to `StainFadeHook`. For the last N x 3 stain layers it returns 1 without fading. A stain that lost its
  place is older than its start frame, so the game's own fade takes it away over 43 frames.
- Layer 2 of effect 94 carries flag `0x800000` at `+0x3C`. Seen in game: such layers disappear in groups at full alpha, whatever their age, so something
  else deletes them (not found). They are left to the game's own fade; kept, they would pop away.
- The hook runs on the effect worker threads: a ring of 32-bit words without a lock, keyed by address and spawn number.
- Cost in the test: 0.03 ms per frame for 300 stains. `tests/test_bloodstains.cpp`.
- A new area or checkpoint rebuilds the effect manager and clears the stains. 
- Played on 2026-12-26 (R-03 street fight): the stains stay (117 layers alive, the oldest 55 s), at 0.0 height on the street, seen from enemies as well.
- Frame rate, same view and standing still, 65 stain layers alive, then the limit set to 0 in the running game: 138-144 fps with the stains, 146-150
  without (about 0.25 ms per frame, close to the noise). Not measured with the full 300 layers in view.

## 61. Skipping the eye on the title screen and the credits (static, 2026-12-28)

Asked for in issue 14. Both are off by default.

**The eye**
- The Raiden of the title screen is `Pl0110` (vtable `0x01666824`). Its init `0x005f0c90` plays animation `0001`, the eye opening. When that has ended, the update `0x005f09b0` starts the
  idle `0000` and 1/12 s later sets the flag `[0x01b3920c]`.
- `cTitleStart` waits for the flag in state 1 (`0x009a7249`), after the title has loaded (`0x00a4d630`). The phase `cPf01` waits for it as well (`0x00d4fb8c`) before it takes a button.
- The game has a way without the eye, for coming back from another screen: the end of the init calls `0x005f0ba0`, which starts everything in `0000`.
- **Patch** (`[General] SkipTitleEye`, `src/skips.inl`): the jump over that call at `0x005f1197` is removed, and the test at `0x009a7249` becomes `MOV [0x01b3920c],1`.

**The credits**
- `cCredit` (`0x00d421b0` creates it, `0x00d37460` runs it, state `+0x68`: 2 = rolling, 3 = done) belongs to phase `cPf09` (after the story) and `Pf32` (phases `F32` and `F34`, the DLC campaigns).
- State 0 of both phases (`0x00d5f812`, `0x00d65d22`) waits for state 3, or goes on at once when there is no `cCredit`. Then: fade to black in 2 s, 3 s of waiting, the title logo with thunder,
  in `cPf09` a radio talk (`pf09_001`), any button, the results (`F07`).
- **Patch** (`[General] SkipCredits`): the two calls that create it (`0x00d5f6c6`, `0x00d65bb6`) become `XOR EAX,EAX`. The cleanup of both phases tests for this (`0x00d50bd0`, `0x00d57030`).
- Not known: what plays the music of the credits, and whether it goes on under the logo.

**Played** on 2026-12-28: the eye is skipped, starting a chapter works, and coming back to the title as well. `SkipCredits=1` is not played yet. With 0 the
  story credits ran for 7 minutes at 360 fps, the talk, the results and the title after them were in order.

## 63. Fourth sweep: copies, stick flicks, and two wrong patches of ours (static, 2026-12-30)

The biggest find of this sweep, enemy decisions that were never corrected, is section 65.

Every site was read in the code and all tests pass. Played on 2026-12-30 without a fault, but not compared with 60 fps: soldiers, the kill from above, Blade Mode, the whole Monsoon fight. RAY and the DLC are not played yet.

**Wrong patches, now out.** Both counted events, not frames, so the correction made them too rare or too quick:
- `0x00b3b07b`: the hits an em0010 soldier takes before he guards. At 240 fps he guarded about 4 times too rarely.
- `0x0078012b`, `0x00780146` (Emc060, the DLC copy of the Raptor): the pause added after each shot. At 240 fps it fired about 4 times too fast.

**Our own faults**
- Weapon switch: a press of the button in a menu waited up to 10 s and changed the weapon when the next scene started. Presses count only in normal play now (`src/weaponswitch.inl`).
- Playable Sam's stored button press (`0x0085dc23`): the game waits for exactly 0, the scaled countdown went past it and the press never ran out. It stops at 0 now (`SamBufferHook`).
- EmC010 at 30 fps (`0x0070a3e7`): the counter goes up by 2 and the game asks for equality. Now "is or is past" (`JNE` to `JL`).
- Camera of the kill from above: the hook of section 46 sat on a branch that is not used while the animation plays. The other branch is `0x00dbd2b9`.

**Blade Mode stick flicks** (`0x00bd6221` Raiden, `0x00890021` Sam, `0x008c2ec1` Blade Wolf). The game keeps the last 20 stick positions, one per rendered frame, and cuts when the stick
crossed over within 7 of them, or left the middle within 4. 7 frames are 117 ms at 60 fps and 29 ms at 240. One position per 60 Hz tick is stored now (`StickHistoryHook`).
`tests/test_stickhistory.cpp` runs the game's own code.

**Missing the frame time**

| What | Sites | Now |
|---|---|---|
| Projectiles of kinds 0x2D to 0x32: the way per frame | `0x00ae77c7`, `0x00ae77d3`, `0x00ae77df`, `0x00ae7de8`, `0x00ae7df4`, `0x00ae7dfd` | real time |
| Projectiles with their own acceleration | `0x00ad24a3`, `0x00ad3f43`, `0x00ad689c` | real time |
| Blade Mode cut angle, Sam and Blade Wolf | `0x008719b0`, `0x008b3e40` | as for Raiden |
| Raiden slipping off, forward; boss event 7, pulled object | `0x00bb1a7e`; `0x00bfa0e5`, `0x00bfa11c` | real time |
| GRAD looking ahead for a wall; Slider rolling back | `0x0050d34d`; `0x004db7c4`, `0x006dc898`, `0x007e33c8` | real time |
| em0220 and copies: turn, pitch, pushed out of a wall | `0x00569ee6`, `0x006f7611`, `0x0082f5f6`; `0x00561548`, `0x006f10b8`, `0x00826c6f`; `0x00575c8a`, `0x0083a5fe` | real time |
| Emc200's size; copies of em0040 leaving a path | `0x008182cc`; `0x00678924`, `0x007732d0` | real time |
| "Hardly moved" (Monsoon, em0070, copies): the limit, and the count of frames | `0x0051c4da`, `0x004695fa`, `0x006a466a`, `0x0079cdaa`; `0x0051c4f7`, `0x00469617`, `0x0079cdc7` | per 60 Hz frame; whole ticks |
| RAY pulled towards Raiden: 7.6 units at 60 fps, 30 at 240 (animation 0x98, 76 frames) | `0x00af2fc1` | real time |
| Seagulls: way and turn; how long they fly straight already had the step | `0x00b78408`; `0x00b7849f`, `0x00b784ba` | real time |
| Em0110 held at a distance during a prompt; em0220 and copy turning along a path | `0x004c7c34`; `0x00563b71`, `0x00829351` | real time |
| Projectile of kind 0x22: x1.5 per frame while off the screen | `0x00adf7fd` | 1.5 ^ step |
| Blade Mode pose of Raiden, Sam, Blade Wolf: 5 frames before it fades | `0x00be262f`, `0x00895f8e`, `0x008cb0ae` | real time |
| Codec: the call ends when no line comes for 120 frames | `0x0099c0b6`, `0x0099c118`, `0x0099c210`, `0x0099c2ff` | UI ticks |

**Animation flags.** `0x00a8c760(n)` tests bit n of `+0x790`/`+0x794`. The bits come from the `FlagsTrack` in the `*_seq.bxm` files (start, end, "one update only"), so a file shows whether
code behind a flag runs once or in every frame of a span.

**Left alone:** `0x004212f1` counts hits. `0x00dc8ad5` is written new in every call. `0x00bf0530` (Raiden's short zandatsu) reaches the same end point, a little sooner. The push away from a blast (`0x00be9de3`,
`0x0086e873`, `0x008a9c55`): not known whether it runs on one frame or on all.

**Shadows on tall screens.** `0x00a3c710` fits the shadow maps to a frustum of its own (`0x00a3c7b8`) that did not get the Vert+ angle, so shadows could be missing at the top and bottom edge
on 16:10 and 4:3. It goes through the hook of section 11b now.

**Wide screens.** Four calls that turn a world position into a screen position were missing from the list of section 26, so panels that follow Raiden sat too near the centre on
every shape but 16:9: `0x009876e8`, `0x00987846`, `0x0098458a`, `0x00993731`.

## 64. The list of game controllers overflows at start (static + test, 2026-12-30)

Players report a white window at start that closes at once; for some it helped to unplug a controller or remove its driver. One of them (Steam forum, 2018) named the place `009db19c`,
which read as an offset in the exe is `0x00ddb19c`.

- `0x00ddb140` runs once at start (from `0x00ddb2a0`). It asks DirectInput for every attached game controller. The callback `0x00dda170` stores the device at `[0x01dd05a8 + 4 n]` and
  "the product name contains `XBOX 360`" at `[0x01dd0598 + 4 n]`. Both have room for four, and nothing checks `n` (`[0x01dd0808]`).
- The flag of the fifth device lands on the pointer of the first one. With 1 (an XBOX 360 pad, real or virtual) the game crashes at `0x00ddb19c`, reading address 1. With 0 it takes the
  list for empty and releases it (`0x00ddaf70`): no DirectInput controller works. An XBOX 360 pad as sixth to eighth device crashes at `0x00ddaf7d`.
- **Patch** (`src/padguard.inl`, always on): the callback stops the listing after four devices. `hfblade.log` says so when it happens.
- **Checks:** `tests/test_padguard.cpp` runs the game's own code with 0 to 9 fake devices: without the patch it crashes at the reported place, with it every case lists the first four.
- This is one cause of a start that fails, not all of them: a missing DirectX file (`0xc000007b`) or a broken graphics driver looks the same to the player. Not played with five real devices.

## 65. Enemy decisions were never corrected; kept bodies; HighFrameRate=0 (dumps, log, tests, 2026-12-30)

**Enemy decisions (section 44).** The code that repeats a roll within a 60 Hz tick worked only on the thread of the frame limiter, the main thread. The game never updates its objects there:
- The main thread resumes a task and waits (`0x00dd8da0`, from `0x00a4a507`). The task has a thread of its own (`0x00dd8810`) and runs the update: `0x00a50700`, `0x00a4f680`, `0x00aa11d0`.
- `0x00a98ae0` shares the objects of one priority group out to that thread and four or five helpers. Each takes the next one with `LOCK CMPXCHG` (`0x00a8f520`).
- A crash dump shows it: the main thread waiting in `0x00dd8da0`, an enemy's update on another thread.

So from 0.4.0 to 0.4.3 every roll was fresh, and in states that roll on every frame enemies still tried four times as often at 240 fps as at 60. The test passed because it used one thread.
- **Now:** every roll goes through a table under a lock, whatever the thread. The generator is always called first, so nothing is called with the lock held.
- The key is the call site and the object in `ESI`. 21 sites keep the object in `EDI` or `EBX`; 4 have it in no register and stay as they are. So 1,113 of 1,117.
- `hfblade.log` says how many rolls there were and how many were repeats (`enemy decisions: ...`).
- `tests/test_moresteps.cpp`: four threads, 12 objects, a 5% roll per frame: 4.97% of the ticks at 60 fps, 5.01% at 240 (18.5% expected without the repeats).

**Kept bodies (sections 15 and 37).**
- Bodies that a scene change removes never ask to vanish, so they stayed in the list of released bodies. When it was full (32), each new entry replaced the newest one, and only one body went per half
  second. Seen in a log: an area load waited 3.5 s for 8 bodies. The oldest entry goes now.
- A new enemy at the address of an old body was kept without leaving the fight (alert or wave could hang). Not seen in a log. The handle at `+0x4F0` tells them apart now.

**HighFrameRate=0** also switched off the rumble and triggers of a DualSense, infinite health and fuel cells, and the weapon switch, because they ran from the limiter hook. They run from the controller
poll (`0x00ddb430`) then. Photo mode still needs the limiter hook.

**Played** on 2026-12-30, 15 minutes at 140 to 250 fps (soldiers, Monsoon): 1,762 rolls, 882 of them repeats. Nearly all repeats came in one stretch of 8 seconds (74% of the rolls there). In these
fights most decisions are rolled once per action, so the difference is smaller than the number of patched places suggests. The other parts of this section are not played yet.

## 66. Menus that flicker above 1080p: the frame's drawing memory is full (static + log, 2027-01-01)

Reported in GitHub issues 4 and 24: with a box open over a menu, and in the customize, collection and ranking screens, rows and buttons turn dark from one frame to the next at 2560x1440.
- **The parts are missing, not drawn wrong.** Recording everything 150 frames were drawn with (states, samplers, constants) showed no difference in any state. The number of parts did differ: 320, 340 or 369 on
  the same screen. From some point on the quads were gone and only texts followed. What shows is the picture under them.
- **Cause.** Interface parts, texts and effects of a frame take their room from three blocks of fixed size, each split in two for two frames: objects 0x280000, vertices 0x34A000, indices 0x20B000 bytes
  (`0x00a521fc` and `0x00a53234` -> `0x00eaf5e0` -> `0x00fa6050`; current blocks at `0x01edd490`, `494`, `498`). When one is full the part is skipped; the messages for it go to an empty function
  (`0x00dd5650`). At 2560x1440 with a box open 1,749,984 bytes of vertices were used, the block has 1,724,416. 1.63 MB of that are there as soon as the 3D picture behind the menu is drawn. That part is taken to grow
  with the number of pixels (not measured at other sizes). The game itself offers 1920x1080 at most.
- A chapter and difficulty without a result table has fewer parts and did not flicker, which was the hint.
- **Patch** (`src/primheap.inl`): above 1920x1080 the blocks for vertices and indices get the game's size times the number of pixels against 1080p, times 1.25, at most eight times the pixels. With twice the
  size the flicker was gone in chapter select, customize and collection; with the final size also in the ranking list, which needs the most (1,976,832 bytes). `tests/test_primheap.cpp`. `LogUiOrder=1` logs the use of each block every second and the game's messages.
- Checked and not the cause: colour space, other threads on the device, the HUD aspect matrices (section 26), vertex data overwritten while in use.

## 67. Homing missile lock-on is a box in pixels (static, 2027-01-01)

Reported in GitHub issue 24: the higher the resolution, the closer to the middle an enemy has to be for the missile to lock on. A fault of the original game.
- While a sub-weapon is aimed, `0x00bc54c0` asks `0x00c58180` for the targets in a box around the centre of the picture, with two fixed halves: 300.0 to the sides (`0x00bc5751`) and 200.0 up and down
  (`0x00bc573a`). The targets come from `Camera::WorldToScreen` in pixels of the render size (`0x01f206dc`, `0x01f206e0`), and nothing scales the box. At 1280x720 it covers 47% x 56% of the picture, at
  1920x1080 31% x 37%, at 2560x1440 23% x 28%. Only weapon type 6 keeps the target (handle at player `+0x26f0`): the homing missile.
- The other target searches of the same kind (`0x00c58840`) use angles and do not depend on the size. The list also has a limit of 2000 pixels from the centre, far outside the box up to 3840x2160.
- **Patch** (`src/lockon.inl`, `[Display] LockOnScale`, default 1): both loads read our own values, 300 and 200 times the smaller of width / 1280 and height / 720, each frame. `tests/test_lockon.cpp`.
- **Played at 1920x1200 (two clips, 2027-01-01):** the thin frame the game draws on the screen while aiming is exactly the box at 1280x720, grown with the picture. With the patch, enemies anywhere in that frame are
  locked on to. With `LockOnScale=0` an enemy inside the frame but outside the 300 x 200 pixels is not.

## 68. Doors, falling rubble and the burning elevator ran by frames (static + clips, 2027-01-01)

Reported in GitHub issue 4 (2027-01-01) at 240 fps.
- **Doors.** The time an animated object moves on in a frame comes from `0x00e22e70`: its rate / 60, or a fixed 1/60 second (`0x00e22e7b`) when flag 0x10 is set in the animation unit (`+0x94`). Only `DoorBehaviorBase`
  sets that flag (`0x00409ea9` at its start, `0x00409123`), for every door, so that doors ignore slow motion. At 240 fps they played four times too fast. Checked on a clip: a door with an opening of 30 frames (0.5 s) opened
  in about 0.13 s.
- **Rubble at the end of the building run** (room `r406`, object `ba0d09`, 174 frames): the game treats it as a door too, so it has the same cause. At 240 fps it closed the
  hole in about a quarter of a second (clip of the reporter); with the patch, at 360 fps, in about 1.5 seconds.
- **Burning elevator** (`Ba5000`, `0x00406280`): the time of the fall counts with the rate, the way does not: height -= speed once per frame (`0x00406302`), so at 240 fps four times as fast and as far. A scan of all code
  that moves an object through its class functions (`vt+0x68`, `vt+0x6c`) found no second place. Clips: at 240 fps the platform was out of sight about 0.3 seconds after the blast; with the patch, at 360 fps, it is seen falling for
  the whole scene, almost 4 seconds.
- **Patch:** two rows in `src/timers2.inl`: 1/60 and -1.0 times the frame multiplier (no slow motion in it, as in the original). `tests/test_moresteps.cpp` runs the game's own door code at 30 to 360 fps.
- **Open:** uneven footsteps on grates: the floor is asked for per foot (`vt+0xf4` -> `0x00aa0c30`, probe `0x00a92b10` each frame, result one frame later), no frame step found in it; needs a recording. Lines in the loading
  symbol: section 69. "Odd elevator appearing": no frame count found, not compared with 60 fps.

## 69. Lines flash at the loading symbol: interface curves that jump (data + code + clip, 2027-01-01)

Reported in GitHub issue 4: above 60 fps lines flash at the loading symbol. Seen by Tunahan at its lower right corner; gone with F9. In a clip at 240 fps one picture has a vertical line there.
- **Data.** Interface layouts (`.uid`): part 0x1B0 bytes, track 0x20 bytes (keys, count, channel, base, factor), key = float time in seconds, uint16 value. The symbol is `core0007.uid`. Part 10, the line at the
  lower right, has a key every 1/60 second; its turn goes 180, -179.5, -178.1 ... degrees.
- **Cause.** `0x00cabec0` takes the straight line between two keys. From 180 to -179.5 that sweeps through all angles. At 60 fps no picture falls between the two keys; at 360 fps five in a row do, once in every
  half-second round.
- **The same in the HUD:** `hud0530` (2 parts), `huda530` (2), `hud0513`, `hud0545` turn by about 180 or 360 degrees within one frame.
- **Patch** (`src/uicurves.inl`, `[General] CounterFix`): angles of two keys at most 0.02 s apart that differ by more than 2 radians are not joined; the old angle stays until the next key, which is what 60 fps shows.
  About 30 HUD parts also change their place by more than 200 pixels within one frame. A first build held those too; taken out again, because no fault was seen from them.
  `tests/test_uicurves.cpp` runs the game's own function. Played at 360 fps: the lines are gone.

## 70. Fuel cells did not light up one after another: a wrong jump of ours (clip + code + test, 2027-01-01)

Seen by Tunahan at the start of a chapter, where the HUD switches on from 0%: with F9 the cells of the fuel bar light up from left to right within half a second. At 360 fps only the first and the last one did; the four
between them came all at once a second later.
- `0x00cec200` counts ticks at `+0x1f0` and shows the next cell every four; then it hides all cells behind the current one, whose number is in EDI.
- **Cause: our stub of section 44 at `0x00cec232`.** Without a 60 Hz tick it went on at `0x00cec295`, where EDI is still 0, so every picture between two ticks hid all cells again. In the mod since 0.4.0.
- **Patch** (`src/timers2.inl`): it goes to `0x00cec2bb` now, the end of the function. The other stubs that jump (`0x0048e292`, `0x00618565`, `0x00b2a575`, `0x00cc91b0`, `0x009499b6`, `0x00cd90e6`) were read again; their targets
  use nothing that is set in between.
- `tests/test_moresteps.cpp` had only checked that the stub reaches the expected place, and the expected place was wrong. It runs the whole function now: with the old jump each of the four cells is lit in 1 of 144 pictures.

## 71. The result and ranking lists filled up by drawn frames (code + test, 2027-01-01)

Reported in GitHub issue 24 as a guess: the speed of the ranking list depends on the frame rate. It does.
- `cGameResult` and `cGameAllResult` build their lists in `0x00d09750` (result rows), `0x00d37800` (ranks, one every 5 frames) and `0x00cc5290` (the two columns at the side, one every 9 frames). All count drawn frames. The menus
  run at 30 frames a second in the game, so a list takes 45 frames or 1.5 seconds; at 360 fps it took 0.13 seconds.
- The counters have 16 bits (`+0x19a`, `+0xdc`). The sweeps of sections 34, 36 and 44 looked for 32-bit ones only.
- **The chapter menu (X) does not show this:** it sets "complete at once" (`+0x632` of the result, `+0xa32` of the ranking). What a player sees there is another fault: the menu waits 3 frames (`0x009acfc4`) and fades the
  screen in by 0.125 per frame (`0x009acf84` result, `0x009ad057` ranking, `0x009ad28d` chapter list). Recorded on 2027-01-01: with F9 the list fades in over about 0.27 s, at 360 fps it was simply there.
- **Patch** (`[General] CounterFix`): the three list functions run once per original frame and the wait counts original frames (`src/resultscreens.inl`); the fades are three more rows of `src/timesteps.inl`.
  `tests/test_resultscreens.cpp` runs the game's own code for the wait, two fades and two of the lists. Played on 2027-01-01: the chapter menu opens its screens as with F9. The row by row lists have not been seen in play.
- **Other 8 and 16 bit counters:** in the menus the rest are numbers of a state or a selection. In the game code three count frames and are not patched: `0x00606266` (every 6 frames), and `0x00817673` with its copy
  `0x00aeb06e` (15 and 30 frames of an enemy). What they do in play is not known.
