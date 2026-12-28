# MGR: Revengeance notes for moveset mods

From the reverse-engineering work behind HF Blade (PC Steam version). Everything here is about moves: time, gravity, input, actions and the `_seq.bxm` files.

**How sure is it?**
- **[code]** read in the game's code
- **[game]** also seen or measured in the running game
- **[idea]** follows from the code, but nobody has tried it yet

**Addresses** are written as `base + X`, the same as `shared::base + X` in the plugin SDK. In IDA (image base `0x400000`) add `0x400000`.
`player + X` is an offset in the player object. The player pointer is at `base + 0x19C14C8`.

---

## 1. Count time, not ticks

The game keeps a frame multiplier at **`base + 0x17E942C`** (float): 1.0 at 60 fps, 2.0 at 30 fps. The original game never goes below 1.0. With HF Blade it does: 0.5 at 120 fps, 0.25 at 240. **[game]**

If your tick runs once per frame, a window of 45 ticks lasts 0.75 s at 60 fps but only 0.19 s at 240. To keep it the same everywhere:

```cpp
inline float FrameStep() { return *(float*)(shared::base + 0x17E942C); }

static float timer = 0.0f;
timer += FrameStep();          // instead of timer++
if (timer >= 45.0f) { /* 0.75 s at every frame rate */ }
```

- Compare with `>=`, never `==`. The timer can step over an exact value. For something that must happen once, add a `bool done`.
- `player + 0x910` is the player's own step: the multiplier times slow motion. Use it if the timer should slow down in Blade Mode too. **[code]**
- Easing: `x += (target - x) * k` per tick is also too fast at high fps. Use `1 - pow(1 - k, FrameStep())` instead of `k`.

**What already contains the step, and what does not [code]**

| Value | Unit |
|---|---|
| velocity `player + 0x890 / 0x894 / 0x898` (x, y, z) | per 60 Hz tick. The game multiplies it by the step itself, so do not do it again |
| gravity `player + 0x8A8` | per tick, per tick. Also multiplied by the game |
| animation speed | plain factor, 1.0 = normal. Do not multiply it by the step |
| root motion | the distance of this one frame. The step is already in it |

## 2. Gravity: a dash that does not fall

`base + 0x77ADE0` moves the player for most ground and air actions. Each time it runs, it lowers `velocity.y` by `gravity * step` (a little less in some falls). Gravity is a normal field: **`player + 0x8A8`**, 0.01 by default. Some of the game's own moves change it. **[code]**

So for an air dash you can switch gravity off instead of fighting it every tick **[idea]**:

```cpp
float& gravity   = *(float*)((char*)player + 0x8A8);
float& velocityY = *(float*)((char*)player + 0x894);

static float savedGravity = 0.01f;

// when the dash starts (once, not every tick)
savedGravity = gravity;
gravity = 0.0f;
velocityY = 0.0f;

// when the dash ends, for ANY reason (finished, hit, cutscene, Blade Mode)
gravity = savedGravity;
```

- The second part matters most. If the dash is interrupted and gravity stays 0, Raiden floats. The safest way is to check every tick: "dash animation not playing, but I switched gravity off" means restore it.
- If he still sinks with gravity 0, the movement comes from the animation's root motion and not from gravity.
- `player + 0x884` not 0 skips this whole function, so there is no gravity but also no movement from velocity. Probably not what you want for a dash.
- A normal jump starts with `velocity.y = 0.03`, plus 0.03 per tick for 7 ticks while the button is held. Good numbers to compare your own values with.

## 3. "On ground" is not reliable, and why

The ground flag is **`player + 0x8A0`**. The function above sets it to 0 every time it runs, and only sets it back to 1 if `velocity.y` is below 0 **and** there is ground under the player. **[code]**

- With `velocity.y` at 0 or above, it reads 0 even when Raiden stands on the floor.
- Ninja Run (action `0x47`) does not use this function at all, so the flag is not updated there.
- The game itself does not trust it for one frame either. A normal run only turns into a fall after more than 20 ticks without support.

For "reset the dash when he lands", wait until the ground state has held for a few ticks (counted as in section 1). You can also use the landing actions `0xC` to `0xE`.

## 4. Forward-forward and back-forward: the game already detects them

The player object has counters for these inputs, for both the stick and WASD. Each one counts down to 0, and "above 0" means the input is active. **[code]**

| Field (int) | Meaning | Length in ticks |
|---|---|---|
| `player + 0x25F8` | tapped twice in the same direction (less than 45 degrees apart) | 10 |
| `player + 0x25F4` | tapped twice in opposite directions (more than 135 degrees apart) | 10 |
| `player + 0x25EC` | time left for the second tap | 20 |
| `player + 0x2568` / `0x256C` | light / heavy attack was pressed (input buffer) | 10 |
| `player + 0x2570` | a parry was accepted and is waiting to start | 10 |
| `player + 0x257C` | how long the stick has been tilted (counts up). A parry needs less than 15 | |

```cpp
int& doubleTap = *(int*)((char*)player + 0x25F8);
if (doubleTap > 0 && xPressed)
{
    doubleTap = 0;             // use it up, as the game does
    StartMyMove();             // your own function
}
```

Why use them:
- The timing feels the same as the game's own forward-forward attacks.
- HF Blade already keeps these counters correct at high frame rates **[game]**, so your input would be right as well.

"Same direction" means the two taps match each other. It does not check that they point at the enemy.

## 5. Actions

| Field (int) | Meaning |
|---|---|
| `player + 0x618` | current action |
| `player + 0x61C` | step inside the action |
| `player + 0x628` | previous action |

`base + 0x68CAF0` is `SetAction(action, step, a, b)` (thiscall). It only writes these fields. The new action starts when its handler runs. `SetAction(0, 0, 0, 0)` puts Raiden back into a clean idle. **[game]**

| Action | What | Action | What |
|---|---|---|---|
| 0 | idle | `0xC` - `0xE` | landing |
| 2, 3 | run | `0x47` | Ninja Run |
| 4 | jump | `0x51` | attack that pulls Raiden to the target |
| 5 | jump from Ninja Run | `0x9B` | air attack without a target |
| `0xB` | falling | | |

A custom action of your own does not run the code of these actions. Steering, cancels and landing only work if you do them yourself.

## 6. `_seq.bxm`: what the game really reads

This is the full list of fields the game reads for an **AttackTrack** entry **[code]**:

`LayerFlag`, `StartTime`, `EndTime`, `SeqFlag`, `No`, `Shape`, `Dir`, `Power`, `PartsNo`, `Offset`, `Rot`, `Size`, `LayerNo`

And for a **FlagsTrack** entry: `LayerFlag`, `StartTime`, `EndTime`, `SeqFlag`, `Config`, `Flag0`, `Flag1`, `FreeArg`, `LayerNo`

**LayerFlag is a filter.** An entry only runs if it shares a bit with the layer mask of the animation that is playing.
- 4294967295 has every bit, so it always runs.
- A value with one bit, such as 512 (bit 9), is a single layer. It runs only when that layer is active.
- We do not know yet what sets the mask, so a custom action may have a different one than a normal attack.

**LayerNo** is a field you may not see in the vanilla files. If it is there (0 to 31), the game ignores `LayerFlag` and uses `1 << LayerNo`.

**Checking flags in code.** The active flags are two ints: `player + 0x790` (Flag0) and `player + 0x794` (Flag1). `base + 0x68C760` is the game's own `CheckFlag(index)`: 0 to 31 for Flag0, 32 to 63 for Flag1. **[code]**

## 7. Animation speed

The speed of a playing motion is a float at `node + 0x70`. `base + 0x696030` sets it by node number. **[code]**

**Blade Mode.** Do not cancel slow motion with `1 / rate` when the rate comes from the game (`player + 0x910`, for example). It contains the frame multiplier too, so the animation runs twice as fast at 120 fps. Use `FrameStep() / rate`. The game makes this mistake itself in more than 30 places. **[game]**

## 8. Two crashes to avoid

- **Changing the boss weapon during or just after an attack.** Raiden's current animation can still point into the old weapon's data after it is unloaded, and the game crashes at `base + 0xA23924`. HF Blade stops the world until the new weapon has loaded, then restarts the idle with `SetAction(0, 0, 0, 0)`. **[game]**
- **Max health.** `base + 0x77C980` returns the player's max health, but it takes one int argument that it does not use. Calling it without the argument breaks the stack. Current health is `player + 0x870` (int), base max is `player + 0x874`. **[game]**

---

## Not known yet

- What sets the layer mask (section 6), and what each layer means.
- What the `Shape` numbers stand for.
- Which table the attack `No` points into.

If you find out any of these, I would love to hear it.

More details, including the high frame rate work, are in the HF Blade research log: <https://github.com/Tunakal/hf-blade/blob/main/docs/RESEARCH.md>
