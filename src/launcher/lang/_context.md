# Translator brief: HF Blade launcher

HF Blade is a free, open-source PC mod for METAL GEAR RISING: REVENGEANCE (a 2014 action game by
PlatinumGames/Konami; you play the cyborg Raiden and cut enemies with a high-frequency sword). The mod makes
the game run above 60 fps without speeding it up, fixes wide screens, keeps cut pieces and bodies on the
ground, and adds a photo mode. This file explains the settings window ("launcher") whose texts you translate.
Players are PC gamers; use the short, plain wording a game's settings menu uses in your language. Use the
informal or formal "you" the way game menus in your language usually do, consistently.

## Hard rules

1. Output one JSON object with **exactly the same keys** as `en.json`, in the same order. Values are your
   translations. No comments, no extra keys, nothing outside the JSON.
2. Keep every printf placeholder exactly and **in the same order**: `%s`, `%hs`, `%d`, `%%`, `%02X`. The
   program fills them in order, so they cannot be reordered. Rephrase the sentence around them if needed.
3. Keep every `\n` line break: the same number in the same places. In the `photo.*` texts each line is one
   row of a table; line N of `photo.pad_keys` belongs to line N of `photo.pad_actions` (same for `kb`).
4. Respect the maximum length (characters) given below; shorter is always fine. Texts over the limit get cut
   off on screen. Descriptions (`desc.*`, `note.*`, `msg.*`) wrap, so they have no hard limit, but keep them
   about as long as the English.
5. Do **not** translate these; write them exactly as here:
   HF Blade, METAL GEAR RISING: REVENGEANCE, Raiden, Jetstream Sam, Sundowner, L'Etranger, Blade Mode,
   Ripper Mode, QTE, FPS / fps, VSync, HUD, DLDSR, NVIDIA, Steam, Steam Input, ReShade, PlayStation, Xbox,
   DualSense, DualShock, DirectInput, dinput8.dll, hfblade.ini, Vert+, Hor+, Enabled=0, Program Files,
   1920x1080, 16:9, 16:10, and key and button names: F8, F9, F10, F12, PrtSc, Ctrl, Shift, Alt, Tab, Space,
   W A S D, Q / E, Z / X, F / G, LT / RT, LB / RB, L3, Back, cross, circle, L1, OPTIONS.
   You may translate generic words around them ("Left stick", "Right stick", "D-pad", "Mouse", "arrow keys",
   "Wheel") with the usual gaming term of your language.
6. Game item names: "Repair Unit" (health item), "Electrolyte pack" (energy item), "fuel cells" (the energy
   bar used by Blade Mode). Use the official name from the game's own translation in your language only if
   you are sure of it; otherwise keep the English name.
7. Texts in CAPITALS (`card.*`, `sum.*`, `photo.*_title`, `btn.save_play`) are section headings: write them in
   capitals too where your script has capitals.
8. Windows menu names in `msg.save_failed` ("Properties", "Read-only", "Run as administrator") must be the
   names Windows itself uses in your language.

## Where each text appears, and its maximum length

| keys | where | max chars |
| --- | --- | --- |
| app.subtitle | under the big HF BLADE title on the banner | 70 |
| app.settings_launcher | small line in the sidebar, followed by "· v0.2.2" | 22 |
| app.memory_note | small print at the bottom of the sidebar, wraps over 3 lines of ~28 chars | 75 |
| nav.* | sidebar page buttons | 14 |
| card.* | headings of the cards on each page (small bold capitals) | 30 |
| card.cheats_note | follows "CHEATS ·" in the same heading | 45 |
| label.* | label left of a drop-down list | 34 |
| label.blood | label left of a list whose items are "Off", 50, 100, 200, 300 (how many blood splashes stay on the ground) | 34 |
| label.pieces, label.bodies | label left of a list whose items are "Off", 1, 2, 3, ... 16 (how many of the most recent cuts / kills keep their pieces / bodies) | 34 |
| label.qte_ease | label left of a slider showing a percentage | 24 |
| toggle.* | text left of an on/off switch, one line | 60 |
| btn.save | small button | 12 |
| btn.save_play | main button, shown after a ▶ symbol | 18 |
| btn.refresh, btn.open_folder | buttons on the log page | 14 |
| note.res | paragraph under the render-size setting, wraps | (wraps) |
| photo.pad_title, photo.kb_title | column headings of the photo-mode controls table | 20 |
| photo.pad_keys, photo.kb_keys | one control per line (the key column) | 20 per line |
| photo.pad_actions, photo.kb_actions | what that control does, per line | 22 per line |
| desc.* | explanation under each setting, also shown as a tooltip; wraps | (wraps) |
| opt.on, opt.off | values in lists and in the large summary numbers | 8 |
| opt.* (others) | items in drop-down lists | 24 |
| opt.res_off | first item of the render-size list | 36 |
| opt.yours | tag after the user's own screen size, after an arrow: "2560 x 1440  ← yours" | 8 |
| opt.custom | tag after a size that is not in the list: "2400 x 1350  (custom)" | 10 |
| opt.custom_value | list item for a value not in the list | 16 |
| opt.ss_cleanest, opt.ss_lighter | tags after "2.25x" and "1.78x" | 12 |
| opt.lang_system | first item of the language list (follow the Windows language) | 24 |
| sum.title | heading of the settings summary on the Play page | 30 |
| sum.fps, sum.render, sum.weapon, sum.photo_key, sum.cheats | captions over the five summary values (very narrow columns) | 14 |
| sum.game_default | a summary value in large type | 12 |
| shape.* | captions on the screen-shape diagram (the coloured area is extra picture) | 50 |
| res.* | one line under the render-size list; `%s` is a shape like "21:9", `%d x %d` a size | 90 |
| hint.in_game | left part of a one-line hint; keep the spacing roughly | 55 |
| ds.* | status line at the top of the DUALSENSE card; what happened in the last game; may wrap to two lines. "Properties > Controller" in desc.dualsense are Steam's own menu names | 150 |
| log.title | follows "hfblade.log ·" | 30 |
| status.* | status line at the bottom left (after a ● or ✓ symbol) | 30 |
| warn.* | warning line at the bottom left (after a ⚠ symbol) | 60 |
| run.* | the mod's status from the last game start; `%s` is a date and time like "12-09 14:34", `%hs` a version like "0.2.2", `%d` a count | 55 |
| pick.title, pick.sub | first-start theme picker window: title and sub-title | 30 / 60 |
| pick.blue, pick.red | colour names under "Raiden" / "Jetstream Sam" | 20 |
| pick.later | hint at the bottom; "Launcher" is the page called `nav.launcher` (use your translation of it) | 70 |
| msg.* | message boxes; `%s` is a folder path | (wraps) |

## Meaning notes

- `nav.effects` page: switches for effects the game draws over the picture. On = as in the original game. "Ripper Mode red glow" and
  "Blade Mode blue glow" are coloured edges of the screen, not lights in the scene. "Film grain" is the fine noise of film.
- "Blade Mode" is the game's slow-motion precise-cutting mode. A "button-mash QTE" is a quick-time event where
  you press a button repeatedly to fill a gauge; "QTE ease" makes that gauge drain more slowly.
- "Render size" = the resolution the game draws at. "Supersampling" = drawing larger than the screen and
  shrinking for a smoother image. "Aspect-correct field of view" = the view is widened correctly for 16:10
  or ultrawide screens, instead of zooming in.
- "AFTERMATH" = what stays on the ground after fights (cut pieces, bodies, blood).
- "Flurry of cuts" / "Single cut" = two styles of the opening animation (sword slashes across the window).
- "step / slow motion" (photo mode) = advance the frozen game by one frame / let it run very slowly.
- "Cheats ... applied to the running game when saved" = changes reach a game that is already running as soon
  as you press Save.
