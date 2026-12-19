# Spike S2: the keyboard's own key table (read-only)

Date: 2026-12-18. Device: CHERRY MX BOARD 2.0S FL RGB (046a:00c4), US layout, firmware unknown.
Written with the author present. **Read-only:** the lighting did not change.

## What was sent
Start, one info query (command 0x03), 7x GetKeymap (0x07), 3x GetKeyIndexes (0x1B), end. These are the
vendor tool's own "fetch device info" packets; cherryrgb_cli sent exactly this at the start of every command
earlier (more than 20 times on this keyboard). No colour data, no settings.

Query packet: `04 <csum lo> <csum hi> <cmd> <len> <offset lo> <offset hi> 00` + zeros (same layout as the
SetCustomLED packets). Queries used: 0x03 len 0x22 @0; 0x07 len 0x38 @ 0x00 0x38 0x70 0xa8 0xe0 0x118 and
len 0x2a @ 0x150 (378 bytes); 0x1B len 0x38 @ 0x00 0x38 and len 0x0e @ 0x70 (126 bytes).

## Protocol facts learned
- **Replies to read queries have a checksum over the header only** (bytes 3..7: command, length, offset, pad),
  NOT over the data. Example: reply to the 0x03 query starts `04 25 00 03 22`, and 0x03 + 0x22 = 0x25. A reader that
  validates reply checksums over the whole report (as `proto::isValid` does for our write packets) rejects them.
  The reply carries the requested data from byte 8.
- Info (0x03, 34 bytes), meaning unknown: `aa 55 00 00 00 7e 10 00 02 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00`
- GetKeymap: 126 entries of 3 bytes `(flags, modifier, keycode)`. Normal key: `20 00 <HID keycode>`.
  Modifier key: `20 <bit> 00` with bit 01 LCtrl, 02 LShift, 04 LAlt, 08 LWin, 10 RCtrl, 20 RShift, 40 RAlt, 80 RWin
  (HID usages 0xE0..0xE7). Other flag values (0xa0, 0x30) are special entries.
- GetKeyIndexes: one byte per slot, the slot number itself, or 0xff for "no key at this slot".
- **The 126 slots are a 21 column x 6 row matrix, column-major:** column = slot / 6, row = slot % 6.
  Seen in the table: column 0 is Esc, `, Tab, Caps, LShift, LCtrl (rows 0..5).

## Match with our drawing (core/PreviewLayout.cpp)
- All 104 typing and keypad keys of our layout appear in the keyboard's table (by HID usage).
- LCtrl (0xE0) appears twice (slots 5 and 71; slot 71 has flags 0xa0, probably the Fn key).
- Slots with no key (index 0xff): 23, 29, 88, 93, 99, 100, 107, 125.
- Extra slots that our ANSI drawing does not have: ISO/JIS positions (0x64, 0x8b, 0x8a, 0x88, 0x32, 0x87, 0x89, 0x85)
  and what look like media keys (slots 108, 114, 120).

## S2b: per-key writes verified on the real keyboard (same day, author watching)
Method: our own `HidrawBackend::applyFrame` (the vendor sequence: start, set-animation(Custom), trailer, end, then
7 SetCustomLED chunks), one frame per test, lighting only the named slots. Every frame returned OK, **all 11 packets
including the 7 data chunks were echoed**, so the sequence is accepted and the echo assumption holds. After the tests
the keyboard was put back on static green with `applyEffect`, which replaces the custom frame.

| Frame | Slots lit | Expected from the table | Seen by the author |
|---|---|---|---|
| 1 | 14 9 15 21, red | W A S D | exactly W A S D, rest dark |
| A | 89 94 95 101 green; 0 and 124 blue; 41 white | arrows; Esc and numpad Enter; space bar | all as expected, nothing else lit |
| B | 47 yellow; 71 magenta; 6 cyan; 102 orange | RWin; (a0 01 00); (a0 03 00); special | three keys lit: a calculator key, the Fn key, the Cherry key. **Misattributed at the time**: the calculator key was matched to the yellow label, but it was lit by slot 102 (orange); see the correction below |
| C | 108 pink; 114 lime; 120 purple; 10 35 53 59 75 76 87 123 white | media keys?; ISO/JIS | Previous (above `/`), Play/Pause (above `*`), Next (above `-`) on the numpad; **no white at all** |

(The author's report called the first colour "purple"; read as pink because pink, lime, purple were lit in that order.)

Conclusions:
- The keyboard's key table is a correct map from slot to key for every key tested (11 typing keys across both ends of the matrix).
- Real keys that our drawing lacked: **Cherry key** (slot 6), **Calculator** (slot 102, see the correction below),
  **Previous / Play-Pause / Next** (slots 108, 114, 120, above `/ * -`).
- The key next to Right Alt is **Fn** (slot 71), not RWin.
- No LED at the ISO/JIS slots 10 35 53 59 75 76 87 123, nor at 102.
- Writes: per-key frames work. They write keyboard memory, as the vendor tool does, so the UI sends one per Apply.

## Correction: the calculator key is slot 102, slot 47 has no LED (found through the app)
The author reported that the calculator key did not light when painted in the app. Single-slot frames then showed
that slot 47 lit **nothing** in red, in green or in yellow, while **slot 102 alone in red lit the calculator key**.
What went wrong in S2b: frame B lit four slots at once; three keys lit; the calculator key (really slot 102, orange)
was matched by eye to the yellow label of slot 47, and "orange: not found" was recorded. The tests then encoded the
wrong conclusion. Lessons: (1) test one slot at a time when the question is "which slot is this key"; (2) the table
already contained the answer: slot 102 is `30 92 01`, flags 0x30 (consumer page) and usage 0x0192 = Calculator,
like the media keys (`b6` Previous, `cd` Play/Pause, `b5` Next); (3) the matrix position of slot 102
(column 17, row 0) IS where the key is, so the earlier remark that matrix positions are not physical was wrong.
Slot 47 is listed as RWin, there is no such key, and it has no LED.

## Verified later through the app (author, 2026-12-18)
- Per-key Apply from the app is a 1:1 copy of the on-screen picture to the keyboard.
- The brightness slider scales the whole per-key frame (brightness is global, not per key).

## Still NOT verified
- Slots not yet seen lit (most of the 104 typing keys are taken from the table on trust; the 11 tested matched).

## Earlier caveat (resolved above)
This is the keyboard's *key assignment* table. That the LED of slot N sits under the key assigned to slot N is an
assumption (very likely, the table is indexed by the same 126 positions) that has to be confirmed by lighting
individual slots (S2b). Ambiguous entries to check by eye: slot 47 (RWin, in the middle of the space bar row),
slot 71, slot 6, slots 102, 108, 114, 120, and the JIS/ISO slots.

## Decoded table
| slot | col | row | flags mod code | HID | key in our drawing | note |
|---|---|---|---|---|---|---|
| 0 | 0 | 0 | 20 00 29 | 29 | Esc |  |
| 1 | 0 | 1 | 20 00 35 | 35 | ` |  |
| 2 | 0 | 2 | 20 00 2b | 2b | Tab |  |
| 3 | 0 | 3 | 20 00 39 | 39 | Caps |  |
| 4 | 0 | 4 | 20 02 00 | e1 | LShift |  |
| 5 | 0 | 5 | 20 01 00 | e0 | LCtrl |  |
| 6 | 1 | 0 | a0 03 00 | - |  | flags 0xa0, unclear (Fn?) |
| 7 | 1 | 1 | 20 00 1e | 1e | 1 |  |
| 8 | 1 | 2 | 20 00 14 | 14 | Q |  |
| 9 | 1 | 3 | 20 00 04 | 04 | A |  |
| 10 | 1 | 4 | 20 00 64 | 64 |  | ISO key (Non-US \) |
| 11 | 1 | 5 | 20 08 00 | e3 | LWin |  |
| 12 | 2 | 0 | 20 00 3a | 3a | F1 |  |
| 13 | 2 | 1 | 20 00 1f | 1f | 2 |  |
| 14 | 2 | 2 | 20 00 1a | 1a | W |  |
| 15 | 2 | 3 | 20 00 16 | 16 | S |  |
| 16 | 2 | 4 | 20 00 1d | 1d | Z |  |
| 17 | 2 | 5 | 20 04 00 | e2 | LAlt |  |
| 18 | 3 | 0 | 20 00 3b | 3b | F2 |  |
| 19 | 3 | 1 | 20 00 20 | 20 | 3 |  |
| 20 | 3 | 2 | 20 00 08 | 08 | E |  |
| 21 | 3 | 3 | 20 00 07 | 07 | D |  |
| 22 | 3 | 4 | 20 00 1b | 1b | X |  |
| 23 | 3 | 5 | 20 00 00 | - |  | no key (index ff) |
| 24 | 4 | 0 | 20 00 3c | 3c | F3 |  |
| 25 | 4 | 1 | 20 00 21 | 21 | 4 |  |
| 26 | 4 | 2 | 20 00 15 | 15 | R |  |
| 27 | 4 | 3 | 20 00 09 | 09 | F |  |
| 28 | 4 | 4 | 20 00 06 | 06 | C |  |
| 29 | 4 | 5 | 20 00 00 | - |  | no key (index ff) |
| 30 | 5 | 0 | 20 00 3d | 3d | F4 |  |
| 31 | 5 | 1 | 20 00 22 | 22 | 5 |  |
| 32 | 5 | 2 | 20 00 17 | 17 | T |  |
| 33 | 5 | 3 | 20 00 0a | 0a | G |  |
| 34 | 5 | 4 | 20 00 19 | 19 | V |  |
| 35 | 5 | 5 | 20 00 8b | 8b |  | JIS key |
| 36 | 6 | 0 | 20 00 3e | 3e | F5 |  |
| 37 | 6 | 1 | 20 00 23 | 23 | 6 |  |
| 38 | 6 | 2 | 20 00 1c | 1c | Y |  |
| 39 | 6 | 3 | 20 00 0b | 0b | H |  |
| 40 | 6 | 4 | 20 00 05 | 05 | B |  |
| 41 | 6 | 5 | 20 00 2c | 2c | Space |  |
| 42 | 7 | 0 | 20 00 3f | 3f | F6 |  |
| 43 | 7 | 1 | 20 00 24 | 24 | 7 |  |
| 44 | 7 | 2 | 20 00 18 | 18 | U |  |
| 45 | 7 | 3 | 20 00 0d | 0d | J |  |
| 46 | 7 | 4 | 20 00 11 | 11 | N |  |
| 47 | 7 | 5 | 20 80 00 | e7 | RWin |  |
| 48 | 8 | 0 | 20 00 40 | 40 | F7 |  |
| 49 | 8 | 1 | 20 00 25 | 25 | 8 |  |
| 50 | 8 | 2 | 20 00 0c | 0c | I |  |
| 51 | 8 | 3 | 20 00 0e | 0e | K |  |
| 52 | 8 | 4 | 20 00 10 | 10 | M |  |
| 53 | 8 | 5 | 20 00 8a | 8a |  | JIS key |
| 54 | 9 | 0 | 20 00 41 | 41 | F8 |  |
| 55 | 9 | 1 | 20 00 26 | 26 | 9 |  |
| 56 | 9 | 2 | 20 00 12 | 12 | O |  |
| 57 | 9 | 3 | 20 00 0f | 0f | L |  |
| 58 | 9 | 4 | 20 00 36 | 36 | , |  |
| 59 | 9 | 5 | 20 00 88 | 88 |  | JIS key |
| 60 | 10 | 0 | 20 00 42 | 42 | F9 |  |
| 61 | 10 | 1 | 20 00 27 | 27 | 0 |  |
| 62 | 10 | 2 | 20 00 13 | 13 | P |  |
| 63 | 10 | 3 | 20 00 33 | 33 | ; |  |
| 64 | 10 | 4 | 20 00 37 | 37 | . |  |
| 65 | 10 | 5 | 20 40 00 | e6 | RAlt |  |
| 66 | 11 | 0 | 20 00 43 | 43 | F10 |  |
| 67 | 11 | 1 | 20 00 2d | 2d | - |  |
| 68 | 11 | 2 | 20 00 2f | 2f | [ |  |
| 69 | 11 | 3 | 20 00 34 | 34 | ' |  |
| 70 | 11 | 4 | 20 00 38 | 38 | / |  |
| 71 | 11 | 5 | a0 01 00 | e0 | LCtrl |  |
| 72 | 12 | 0 | 20 00 44 | 44 | F11 |  |
| 73 | 12 | 1 | 20 00 2e | 2e | = |  |
| 74 | 12 | 2 | 20 00 30 | 30 | ] |  |
| 75 | 12 | 3 | 20 00 32 | 32 |  | ISO/JIS key (Non-US #) |
| 76 | 12 | 4 | 20 00 87 | 87 |  | JIS key |
| 77 | 12 | 5 | 20 00 65 | 65 | Menu |  |
| 78 | 13 | 0 | 20 00 45 | 45 | F12 |  |
| 79 | 13 | 1 | 20 00 2a | 2a | Backspace |  |
| 80 | 13 | 2 | 20 00 31 | 31 | \ |  |
| 81 | 13 | 3 | 20 00 28 | 28 | Enter |  |
| 82 | 13 | 4 | 20 20 00 | e5 | RShift |  |
| 83 | 13 | 5 | 20 10 00 | e4 | RCtrl |  |
| 84 | 14 | 0 | 20 00 46 | 46 | PrtSc |  |
| 85 | 14 | 1 | 20 00 49 | 49 | Ins |  |
| 86 | 14 | 2 | 20 00 4c | 4c | Del |  |
| 87 | 14 | 3 | 20 00 89 | 89 |  | JIS key |
| 88 | 14 | 4 | 20 00 00 | - |  | no key (index ff) |
| 89 | 14 | 5 | 20 00 50 | 50 | Left |  |
| 90 | 15 | 0 | 20 00 47 | 47 | ScrLk |  |
| 91 | 15 | 1 | 20 00 4a | 4a | Home |  |
| 92 | 15 | 2 | 20 00 4d | 4d | End |  |
| 93 | 15 | 3 | 20 00 00 | - |  | no key (index ff) |
| 94 | 15 | 4 | 20 00 52 | 52 | Up |  |
| 95 | 15 | 5 | 20 00 51 | 51 | Down |  |
| 96 | 16 | 0 | 20 00 48 | 48 | Pause |  |
| 97 | 16 | 1 | 20 00 4b | 4b | PgUp |  |
| 98 | 16 | 2 | 20 00 4e | 4e | PgDn |  |
| 99 | 16 | 3 | 20 00 00 | - |  | no key (index ff) |
| 100 | 16 | 4 | 20 00 00 | - |  | no key (index ff) |
| 101 | 16 | 5 | 20 00 4f | 4f | Right |  |
| 102 | 17 | 0 | 30 92 01 | 01 |  | flags 0x30, unclear |
| 103 | 17 | 1 | 20 00 53 | 53 | NumLk |  |
| 104 | 17 | 2 | 20 00 5f | 5f | KP7 |  |
| 105 | 17 | 3 | 20 00 5c | 5c | KP4 |  |
| 106 | 17 | 4 | 20 00 59 | 59 | KP1 |  |
| 107 | 17 | 5 | 20 00 00 | - |  | no key (index ff) |
| 108 | 18 | 0 | 30 b6 00 | - |  | media/consumer key? (flags 0x30) |
| 109 | 18 | 1 | 20 00 54 | 54 | KP/ |  |
| 110 | 18 | 2 | 20 00 60 | 60 | KP8 |  |
| 111 | 18 | 3 | 20 00 5d | 5d | KP5 |  |
| 112 | 18 | 4 | 20 00 5a | 5a | KP2 |  |
| 113 | 18 | 5 | 20 00 62 | 62 | KP0 |  |
| 114 | 19 | 0 | 30 cd 00 | - |  | media/consumer key? (flags 0x30) |
| 115 | 19 | 1 | 20 00 55 | 55 | KP* |  |
| 116 | 19 | 2 | 20 00 61 | 61 | KP9 |  |
| 117 | 19 | 3 | 20 00 5e | 5e | KP6 |  |
| 118 | 19 | 4 | 20 00 5b | 5b | KP3 |  |
| 119 | 19 | 5 | 20 00 63 | 63 | KP. |  |
| 120 | 20 | 0 | 30 b5 00 | - |  | media/consumer key? (flags 0x30) |
| 121 | 20 | 1 | 20 00 56 | 56 | KP- |  |
| 122 | 20 | 2 | 20 00 57 | 57 | KP+ |  |
| 123 | 20 | 3 | 20 00 85 | 85 |  | keypad comma |
| 124 | 20 | 4 | 20 00 58 | 58 | KPEnter |  |
| 125 | 20 | 5 | 20 00 00 | - |  | no key (index ff) |
