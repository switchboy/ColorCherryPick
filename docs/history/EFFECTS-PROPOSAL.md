# Effects proposal

> **Design history.** Written while the project was being built and kept for reference. Parts are superseded by the code;
> the current design is in [../ARCHITECTURE.md](../ARCHITECTURE.md) and what is known about the hardware in
> [../HARDWARE-NOTES.md](../HARDWARE-NOTES.md).

## Decisions (rev 2, 2026-12-17)
- **Built-in features only.** No streamed or app-rendered effects: they might wear the
  keyboard's flash, and the author does not want that risk. Dropped: E3 (host-rendered
  gradients), E4 (key events, ripple over a background via the app), S4 (key event spike),
  the replug persistence test and the fps cap. The key-capture privacy question goes away with them.
- **No firmware modification.** Closed firmware, unknown MCU, undocumented bootloader,
  real brick risk, and it would only buy custom multi-colour moving gradients.
  The "never touch firmware or bootloader" safety rule stays.
- Per-key custom colours are still in: one write per user Apply (what the vendor tool does), never per frame.
- "Ripple over a solid background" is only possible if a firmware mode does it. S1 checks.
- **Approved:** `KeyboardBackend` now has `applyEffect(Effect)` and `applyFrame(Frame, Brightness)`.
  `applyStatic` stays as a non-virtual convenience. Done in commit "extend backend with effects and frames".
- **UI requirement:** the default is whole-keyboard change (one colour/mode for all keys);
  a toggle switches to per-key editing (E2). Whole-keyboard stays the simple path.

- **Legal hygiene:** only MIT-compatible, clean-room sources (see `spike-1.md`). No vendor installer data, no GPL tables.
- **Done, negative:** two-colour experiment (docs/spike-1.md): the keyboard ignores a second colour in the packet.
- **Preview:** animated approximation of each effect (author: "will look cool"). Reactive modes react to mouse clicks on the preview keys.

- **E2a done (2026-12-18):** the drawing is a full-size ANSI layout (109 keys with the Cherry, Fn, calculator and media keys), every key has a name and its USB HID
  usage id (public standard). Spike S2 should therefore only have to produce HID usage -> lighting slot; `buildFrame`
  already consumes such a `SlotMap`. Until it exists, per-key Apply is disabled in the UI.
- Whole keyboard stays the default tab; Per key is the toggle (author decision).

Remaining plan: S1 (firmware modes) -> S2 (index map, read-only) -> E1 (firmware effects UI)
-> E2 (per-key editor, game mode, static multi-colour gradients) -> E5 optional.

The sections below are the original draft; items marked dropped above are superseded.

---


Wishes:
1. Moving gradients with multiple colours.
2. Ripple that explodes from the pressed key, with and without a solid colour on the other keys.
3. Game mode: WASD in a different colour.

Everything below marked (upstream) comes from cherryrgb-rs source and is NOT yet
verified on the 00c4. Spikes verify it before any feature depends on it.

## What the hardware can probably do

### Firmware effects (keyboard animates by itself, no app running)
Mode byte at offset 9 of the SetAnimation packet (we already send mode 0x03 = static):

| Mode | Byte | Colour | Speed | Note |
|---|---|---|---|---|
| Wave | 0x00 | yes (+ rainbow flag at offset 13) | yes | moving gradient, one colour or the fixed rainbow |
| Spectrum | 0x01 | no | yes | colour cycling |
| Breathing | 0x02 | yes | yes | |
| Static | 0x03 | yes | no | done |
| Ripples | 0x13 | yes | yes | **explodes from the pressed key** |
| SingleKey | 0x15 | yes | yes | pressed key lights up |
| others | 0x04..0x0F, 0x12 | some | some | radar, vortex, fire, stars, rain, rolling, curve, scan, radiation (some unofficial) |

### Per-key "Custom" mode (static, firmware holds it)
Mode 0x08, then `SetCustomLED` packets (command 0x0B): 56 data bytes each (the last one 42),
3 bytes (RGB) per key slot, 126 slots, so 7 packets per full frame (matches the vendor packets in
`tests/tst_protocol.cpp`). An earlier draft of this document said 54 bytes and about 125 slots; that was wrong.
Keys are addressed by INDEX. The index to physical key mapping for the 00c4 is
unknown. The state queries the vendor tool sends (commands 0x07 `GetKeymap`,
0x1B `GetKeyIndexes`) probably give it to us for free. Read-only, safe.

## How the wishes map

| Wish | Firmware or host? | Needs app running? |
|---|---|---|
| WASD game mode | Custom per-key, set once | No |
| Ripple from pressed key, no background | Firmware Ripples | No |
| Ripple over a solid background | Unknown if firmware can; otherwise host-rendered | Probably yes |
| Moving gradient, one colour or rainbow | Firmware Wave / Spectrum | No |
| Moving gradient, your own several colours | Host-rendered frames | Yes |

Host-rendered means the app computes frames (about 20 per second) and streams them
through Custom mode. Ripple over a background additionally needs key press events.

## Risks (honest list)
1. **Flash wear (unknown).** If the keyboard writes every Custom frame to flash,
   streaming at 20 fps could wear it out. Legacy Cherry boards explicitly do not
   store streamed frames; the 00c4 is a different family, so we do not know.
   Cheap test: set a custom frame, replug, see if it persisted. Persisted means
   stored in flash, so streaming must be limited or avoided.
2. **Frame rate (unknown).** One frame is about 11 packets with echo. Fine on paper, to be measured.
3. **Key events = the app sees every key you type.** Needed only for ripple over a
   background. Mitigation: events stay in memory, are reduced to a key index, are
   never logged or stored, and a test asserts no key data reaches any logger. This
   will be stated in the README. If you do not want this, we skip that one effect.
4. **Host effects stop when the app stops.** The keyboard falls back to its last stored mode.
5. **Index map may need hand-checking** on first run.
6. Hardware safety unchanged: only replay known packet shapes, never firmware or bootloader commands.

## Proposed architecture additions
```
core/       Layout (key index <-> key name <-> geometry), Frame (array of Rgb),
            Effect interface: render(time, KeyState) -> Frame
            Effects: Gradient(stops, angle, speed), Ripple(colour, background), GameMode(base, key sets)
backend/    KeyboardBackend gains:  applyEffect(FirmwareEffect)   (mode, colour, speed, rainbow)
                                    applyFrame(Frame)             (Custom mode, per-key)
            KeyEventSource (interface): FakeKeyEvents, HidrawKeyEvents (later)
app/        mode picker + parameters, preview animated by the SAME core effects
```
The effect engine has no Qt and does not care who hosts it. We embed it in the app
(with a tray icon) first. A systemd user daemon with the GUI as client stays a
later option because the engine API does not change.

## Milestones
- **S1 spike, firmware modes.** Through our own backend, send each mode byte
  (wave, spectrum, breathing, ripples, single key, rainbow flag) and let you judge
  what they look like. Output: `docs/spike-1.md`.
- **S2 spike, index map.** Run the read-only 0x07/0x1B queries, compare against HID
  keycodes, build the index table.
- **S3 spike, frames.** Send a custom frame, measure the rate, run the replug persistence test.
- **S4 spike, key events.** Find out which node reports key presses. Only with your explicit go,
  with a timed prompt, printing only which bytes changed.
- **E1** Firmware effects UI (mode, colour, speed, rainbow): gives Wave, Breathing, Spectrum, Ripples, SingleKey.
- **E2** Layout + per-key editor + presets: game mode (WASD), static multi-colour gradients.
- **E3** Effect engine + host-rendered moving gradients with live preview (only if S3 says it is safe).
- **E4** Key events + ripple over a background (only if you accept risk 3).
- **E5** Optional: daemon split, autostart.

## Decisions needed
1. Firmware first: E1 and E2 deliver ripples and game mode with no daemon. Host rendering only after the spikes?
2. OK to extend `KeyboardBackend` with `applyEffect` and `applyFrame`?
3. Key events (risk 3): accept, or skip the ripple-over-background effect?
4. Hosting: embedded in the app plus tray first, daemon later?
5. Flash wear: OK to run the replug persistence test, and cap streaming at about 20 fps by default?
