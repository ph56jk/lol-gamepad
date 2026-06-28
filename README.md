# lol-gamepad 🎮

> Play League of Legends (WASD mode) with an **Xbox controller** on macOS — because sometimes you just don't have a mouse.

---

## What is this?

A lightweight C++ daemon that reads your Xbox controller via **SDL2** and translates it into keyboard/mouse events using **CoreGraphics** — letting you play LoL's WASD movement mode with a gamepad, fully on macOS.

**Key features:**
- ⬅️ Left stick → WASD movement (true 8-directional with 135° overlapping sectors + 5° hysteresis — no stuttering at diagonal boundaries)
- 🖱️ Right stick → mouse cursor (aim skillshots, click targets)
- 🎯 Aim acceleration: hold stick → cursor gradually speeds up to 2× for fast reposition
- ⌨️ All skills, summoners, items mapped to face buttons / bumpers / DPad
- 🌏 Auto-switches to US English input on activate, restores your IME on deactivate (no more "ư" instead of "w")
- 🔄 **Back button** toggles the controller on/off instantly — type normally when off
- Runs at **1000 Hz** poll rate (1 ms latency)

---

## Requirements

- macOS (Apple Silicon or Intel)
- Homebrew
- Xbox controller (Bluetooth or USB)
- League of Legends with **WASD movement mode** enabled

---

## Install & Build

```bash
brew install sdl2 pkg-config

git clone https://github.com/ph56jk/lol-gamepad.git
cd lol-gamepad

clang++ -std=c++17 main.cpp -o lolpad \
  $(pkg-config --cflags --libs sdl2) \
  -framework ApplicationServices \
  -framework Carbon
```

---

## Permissions (macOS — required)

macOS blocks synthetic key/mouse events without explicit permission.

**System Settings → Privacy & Security → Accessibility** → enable for **Terminal** (or whichever app you run `lolpad` from).

> Without this, the binary runs but nothing reaches the game.

---

## Run

Connect your Xbox controller (Bluetooth or USB), then:

```bash
./lolpad
```

Press **Back / Select** to toggle on/off. `Ctrl+C` to quit (all held keys are released cleanly on exit).

---

## Button Map

> Matches this in-game keybind setup: Skill1=MB2 · Skill2=LShift · Skill3=E · Skill4=R · Summoner1=Q · Summoner2=F · Items=1234

| Controller | Key | In-game action |
|---|---|---|
| **Left stick** | WASD | Move (8 directions) |
| **Right stick** | Mouse cursor | Aim skillshots / target |
| **RT** | Left click | Move / attack |
| **LT** | Right click (MB2) | Skill 1 |
| **X** | LShift | Skill 2 |
| **A** | E | Skill 3 |
| **B** | R | Skill 4 (Ultimate) |
| **Y** | Q | Summoner Spell 1 |
| **LB** | F | Summoner Spell 2 |
| **RB** | V | Mission / extra |
| **DPad ↑** | 1 | Item slot 1 |
| **DPad ←** | 2 | Item slot 2 |
| **DPad →** | 3 | Item slot 3 |
| **DPad ↓** | 4 | Trinket |
| **Start** | B | Recall (Back to base) |
| **R3** (right stick click) | Space | Center camera |
| **Back / Select** | — | Toggle lolpad on/off |

> Keybinds are customizable — edit the `btns[]` array and `KEY_*` enums in `main.cpp`.

---

## Tuning

At the top of `main.cpp`:

```cpp
MOVE_HI      = 0.12   // stick threshold to start moving (lower = more responsive)
MOVE_LO      = 0.06   // stick threshold to stop moving (hysteresis, avoids micro-stutters)
AIM_DEADZONE = 0.06   // right stick dead zone
AIM_SPEED    = 700.0  // cursor speed in px/s at full stick
AIM_EXPO     = 2.0    // curve (higher = slower at small deflections, better precision)
AIM_ACCEL    = 2.5    // acceleration multiplier when holding stick
AIM_ACCEL_MAX= 2.0    // max speed multiplier from acceleration
LOOP_HZ      = 1000   // poll rate (1000 = 1 ms latency)
```

---

## How it works

```
Xbox controller (Bluetooth/USB)
        │
      SDL2  ←── reads HID gamepad state at 1000 Hz
        │
  lolpad (this tool)
        │  maps stick/buttons to key+mouse events
        │  switches input source to US English while active
        ▼
  CGEventPost (CoreGraphics / Quartz)
        │
      macOS HID event system
        │
  League of Legends (WASD mode)
```

---

## Limitations

- **Skillshot aiming** still requires moving the mouse cursor with the right stick — it works, but takes practice, especially for fast skillshots.
- Only tested on macOS 15 (Sequoia) with an Xbox Series X controller.
- This is **1:1 input remapping** — you're always in control. Do NOT add any automation (auto-combo, auto-dodge, etc.) — that's a permanent ban.

---

## License

MIT
