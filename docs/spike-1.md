# Spike S1: built-in firmware effects on a 046a:00c4

Date: 2026-12-17. Each mode was sent through our own `HidrawBackend::applyEffect`
(`Effect{mode, colour, speed, rainbow, brightness}`) and judged by the keyboard author.
All parameters below were medium speed (2) and high brightness (3).

| Mode | Byte | Result | Uses colour | Rainbow flag |
|---|---|---|---|---|
| Wave | 0x00 | blue wave sweeping across the keys | yes | yes: moving rainbow, left to right, medium speed |
| Spectrum | 0x01 | all keys cycle through colours **in sync** | ignored | n/a |
| Breathing | 0x02 | whole keyboard fades bright and dark in one solid colour | yes | not tried |
| Rolling | 0x0A | rainbow moving **down**; ignores the colour | ignored | n/a |
| Curve | 0x0C | colour sweeps left to right, then right to left one row lower (snake) | yes | not tried |
| Scan | 0x0F | colour moving diagonally, corner to corner, **bouncing back and forth** (author correction) | yes | not tried |
| Radiation | 0x12 | **reactive.** Pressed key's **row only** lights, ripples outward along it, other keys dark, a dark wave follows behind the front | yes | not tried |
| Ripples | 0x13 | **reactive.** Spreads from the pressed key over **all rows** to the keyboard edge, faster than Radiation, other keys dark, lit area **stays lit until the ripple reaches the end of the keyboard, then fades out**; ripple speed and fade follow the speed setting (author correction) | yes | not tried |
| SingleKey | 0x15 | **reactive.** Only the pressed key lights, **slow fade-out**, others dark | yes | not tried |
| Static | 0x03 | solid colour (verified earlier) | yes | n/a |

## Answers to the original wishes
- **Ripple that explodes from the pressed key, dark background:** built in. Use **Ripples** (whole board) or **Radiation** (row only, with a fading trail).
- **Ripple over a solid background:** **not available** in any of the ten built-in modes. All reactive modes keep the other keys dark.
  Without host rendering (rejected for flash wear) this stays out of scope.
- **Moving gradient:** built in as Wave (one colour or rainbow), Rolling (rainbow, downward), Curve and Scan (one colour).
  **Your own multi-colour moving gradient:** not available.
- **WASD in another colour (game mode):** per-key Custom mode, spike S2.

## Not verified yet
- Whether speed has a visible effect in every mode that supports it (only medium was tried).
- Whether brightness works the same in every mode.
- Rainbow flag on modes other than Wave.
- The six unofficial modes were tried one at a time on a 046a:00c4 (author watching, standard effect packet, only the mode
  byte changed, acknowledged by the keyboard every time): radar 0x04, vortex 0x05, fire 0x06, stars 0x07, rain 0x0B and
  wave-mid 0x0E. **None of them does anything on this model**: the keyboard keeps showing the previous picture. A
  following official effect (Static) was applied normally, so the keyboard was still listening. Conclusion: they are not
  usable on the 00c4, and are not offered. Other models might differ; nobody has tested them.

## Bug found by this spike
The first run failed intermittently because the hidraw node also delivers report ids
0x03 and 0x05; see the finding at the end of `spike-0.md`. Fixed in `b5557b7`.

## Implication for the UI (E1)
Each mode has a capability set; the UI should show only the controls that apply:
colour (Wave, Breathing, Curve, Scan, Radiation, Ripples, SingleKey, Static),
rainbow toggle (Wave), speed (all animated modes, to be checked), brightness (all).
Spectrum and Rolling have no colour control. Reactive modes should be labelled
"reacts to key presses" in the UI.

## Can an effect use two colours? (research, no hardware test)
Sources: Cherry's operating manual for the MX BOARD 2.0S (document 64410100-02) and the
MX 3.1 manual, which lists the same built-in effects.
- The keyboard itself selects an effect (FN+F12) and then **one colour, or "rainbow colours"**
  (FN+Space). Nothing in the manuals or in any vendor packet we have seen offers a second colour.
- The MX 3.1 manual lists exactly our ten modes plus "Customized": Wave, Spectrum, Breathing, Rolling,
  Curve, Scan, Radiation, Ripples, Single Key, Static, Customized.
- "Customized" is the per-key mode. Factory default: **W, A, S, D and the arrow keys red.**
  Per-key colours are "retained as part of the current profile", i.e. stored in the keyboard.
- Cherry's own Utility stores its settings directly in the keyboard too.
- Effect speed is also adjustable on the keyboard (FN keys), consistent with the speed byte.
Conclusion: effects are one colour or the firmware rainbow. A second colour is not offered by
the vendor and is not expected to work.

**Tested on a 046a:00c4 (author watching, author approved this one departure from "known packet shapes only"):** a standard
effect transaction in which only bytes 17..19 of the animation packet (always zero in vendor traffic, right after the
colour at 14..16) held a second colour, checksum recomputed, nothing else changed. Breathing (red + blue) showed red only;
Curve (red + green) showed red only. The keyboard acknowledged both and showed the new effect, so it was listening: it
simply ignores those bytes. **Conclusion: effects take one colour or the firmware rainbow; there is no second colour.**
Not tried on other models.

## Key index map (spike S2): clean-room sources only
Decision (author): **do not download or extract Cherry's installer.** Its licence terms are
unknown to us and copying their layout or skin data into an MIT project is a legal risk.
Allowed sources:
1. The keyboard's own read-only answers (`GetKeymap` 0x07, `GetKeyIndexes` 0x1B), which should
   give a HID usage per key index. HID usage names come from the public USB HID usage tables.
2. Empirical checks on the author's keyboard: light one slot, the author says which key lit.
3. Our own key geometry for the preview, drawn by us.
Not allowed: copying code or data tables from GPL projects (OpenRGB is GPL-2.0) or from vendor software.
The two-colour experiment was done afterwards, see above.
