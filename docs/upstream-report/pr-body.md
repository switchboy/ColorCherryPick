# Description

Reports the **CHERRY MX BOARD 2.0S FL RGB (USB 046a:00c4, US layout)** as working, and updates its row in `docs/COMPATIBILITY.md`
(Tested ✅, Animation ✅, Custom Colors ✅, Key Remap ❌ not tested).

Tested on Arch Linux, keyboard on a normal USB port. No kernel driver detach is needed; the control channel is the hidraw node of
interface 1, usage page 0xFF1C, report id 0x04, as described in this repo.

## What was verified (by eye, on the keyboard)

- **`cherryrgb_cli 0.2.10`, `-p 0x00c4`:**
  - `animation static ...`: static red, green and blue work (checked at low brightness).
  - `custom-colors ff0000 00ff00 0000ff` lit exactly Esc (red), backtick (green) and Tab (blue); every other key went dark.
- **An independent hidraw implementation of the same protocol** (I wrote it for a desktop GUI): all official modes (wave incl. the
  rainbow flag, spectrum, breathing, rolling, curve, scan, radiation, ripples, single key), all five brightness levels, and per-key
  frames (start, `SetAnimation` Custom, trailer, end, 7 `SetCustomLED` chunks). The keyboard echoed every packet, including the data
  chunks, and the lit keys matched what was sent, one to one. The brightness setting scales the whole per-key frame.
- **Sending only start, `SetAnimation`, the second `SetAnimation` and end is enough** for a set; the state-query exchange at the
  start of every `cherryrgb_cli` run is not required.
- **The settings survive unplugging and replugging the keyboard** (lighting is kept in the keyboard).
- The lighting **cannot be read back**: the replies to `0x03`, `GetKeymap` and `GetKeyIndexes` were byte for byte identical in five
  different lighting states (static, wave, breathing, per-key, static).

**Not tested:** key remapping.

## Key indexes for this model (what `custom-colors` / `color-profile-file` indexes mean)

`GetKeymap` returns 126 entries of 3 bytes `(flags, modifier, HID keycode)`; `GetKeyIndexes` returns one byte per slot (`0xff` = no key).
The slots form a **21 column x 6 row matrix, column by column: index = 6 * column + row.** I checked 17 slots by lighting
them (in small groups, in different colours) and looking: W A S D, the arrows, Esc, Space, numpad Enter, the Cherry key, Fn, the
calculator key and the three media keys. All matched the table; the rest of the typing keys follow the keyboard's own key table.

<details>
<summary>Index map (row = index % 6, column = index / 6)</summary>

| row \ col | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 | 15 | 16 | 17 | 18 | 19 | 20 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 0 | Esc | Cherry | F1 | F2 | F3 | F4 | F5 | F6 | F7 | F8 | F9 | F10 | F11 | F12 | PrtSc | ScrLk | Pause | Calc | Prev | PlayPause | Next |
| 1 | ` | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 0 | - | = | Backspace | Ins | Home | PgUp | NumLk | KP/ | KP* | KP- |
| 2 | Tab | Q | W | E | R | T | Y | U | I | O | P | [ | ] | \ | Del | End | PgDn | KP7 | KP8 | KP9 | KP+ |
| 3 | Caps | A | S | D | F | G | H | J | K | L | ; | ' | (no LED seen) | Enter | (no LED seen) | (no key) | (no key) | KP4 | KP5 | KP6 | (no LED seen) |
| 4 | LShift | (no LED seen) | Z | X | C | V | B | N | M | , | . | / | (no LED seen) | RShift | (no key) | Up | (no key) | KP1 | KP2 | KP3 | KPEnter |
| 5 | LCtrl | LWin | LAlt | (no key) | (no key) | (no LED seen) | Space | (no LED seen) | (no LED seen) | (no LED seen) | RAlt | Fn | Menu | RCtrl | Left | Down | Right | (no key) | KP0 | KP. | (no key) |

Slots without a name either have no key (index `0xff`: 23, 29, 88, 93, 99, 100, 107, 125) or no visible LED on this US keyboard
(10, 35, 47, 53, 59, 75, 76, 87, 123: ISO/JIS positions and a position the key table lists as a right Windows key; lighting them
white, red, green or yellow showed nothing). Slot 102 is the calculator key. The key next to Right Alt is **Fn** (index 71), not a
Windows key.
</details>

## Two observations that may help other implementations

1. On this keyboard the interface 1 hidraw node also delivers reports with other report ids (seen: 0x03 with 3 bytes, 0x05 with 9 bytes)
   between a command and its echo. A reader that treats the next report as the echo fails intermittently even though the keyboard accepted
   the command. Skipping reports whose id is not 0x04 and waiting for the matching echo fixes it.
2. Replies to read queries (`0x03`, `0x07`, `0x1B`) carry a checksum over the header only (command, length, offset, pad), not over the data.

Nothing else in the repository is changed.

## Type of change

- [x] Adds/updates Documentation
