# Multi-model support: proposal (DRAFT, needs decisions)

> **Design history.** Written while the project was being built and kept for reference. Parts are superseded by the code;
> the current design is in [../ARCHITECTURE.md](../ARCHITECTURE.md) and what is known about the hardware in
> [../HARDWARE-NOTES.md](../HARDWARE-NOTES.md).

Author request (2026-12-18): do not lock the app to one keyboard. Borrow the compatibility list from upstream
(cherryrgb-rs), detect the keyboard, show an approximate layout for known models, otherwise default to the
00c4 layout. Possibly take layouts from images.

## The idea that avoids per-model layout data
Spike S2 showed the keyboard describes itself: `GetKeymap` gives, for each of its 126 lighting slots, the key
(HID usage) assigned to it, and `GetKeyIndexes` says which slots exist. Both are read-only and are what every
`cherryrgb_cli` run already sends to every model. So:

1. **Slot map from the keyboard** (HID usage -> slot), read once per connection. No hardcoded slots per model.
   For the 00c4 this must reproduce the hardware-confirmed map exactly (a test compares them).
2. **Layout = our full-size drawing filtered by the keyboard's own table.** Draw only the keys the keyboard has.
   A tenkeyless board has no numpad entries in its table, so the numpad disappears and the drawing re-fits.
   Keys in the table that we do not draw are counted and reported, not guessed.
3. **Fallback:** if the table cannot be read or is empty, show the 00c4 drawing, as the author asked.
4. Special keys (Cherry key, Fn) have `flags 0xa0` entries with no HID usage: their meaning is only known for the
   00c4 (confirmed by eye), so on other models they stay unplaced. Consumer keys (`flags 0x30`: calculator 0x0192,
   previous 0xB6, play/pause 0xCD, next 0xB5) can be recognised from the table on any model.

Why not images: copying layouts from product photos or vendor material is a copyright risk for an MIT project
(the same reasoning as the installer data), and it is unnecessary here because the keyboard reports its own keys.
Our own standard geometry (ANSI, later ISO) plus the keyboard's table is enough. Contributors can improve
the geometry by hand for models that need it.

## Model definition files (author idea: make the app expandable)
Models are DATA, not code. A model file (JSON) lists: USB PID and name, status, the control interface, the
effects the model supports (with their mode bytes, so a family with different numbers works), the layout (key
names, HID usage or slot, position and size in key units) and, optionally, explicit slots for keys that have no
HID usage (Cherry key, Fn, media). Sources, in this order: built-in (embedded; the 00c4 becomes the first model
file, so there is no special-case code left), the user's config folder (`~/.config/ColorCherryPick/models/*.json`),
and files contributed to the repository.
- **A file can never inject raw packets.** "Commands" means choosing among the commands the app already knows
  (effects, per-key frames, key table read). Free-form packets could brick a keyboard and are out of scope.
- Strict validation: slot numbers within 0..125, sizes bounded, unknown fields ignored, a bad file is skipped with
  a message and never stops the app. User files can add or override a model, and the UI says "custom model file".
- The same format is what a contributor submits to add a model, together with the output of the read-only probe tool.
- Version field in the file so the format can grow.

## Model list
A data table (PID, name, status) taken from upstream's `docs/COMPATIBILITY.md` (MIT, credited in the file).
- **Verified:** rows upstream marks tested, plus the 00c4 (us).
- **Probable:** rows upstream lists but has not tested: same protocol family, allowed with a visible notice
  "not verified on this model, please report it".
- **Unsupported:** the legacy-protocol board (MX BOARD 6.0 RGB, 0x00B8) streams frames continuously; that conflicts
  with the author's no-streaming rule. Mice (MC 2.1) are not keyboards.
- **Unlisted** Cherry devices: no udev access (see below), so the app reports "not a supported model".

## Access (udev)
The udev rule is generated from the table: one `ENV{ID_MODEL_ID}` alternation of the supported PIDs, interface 1
as now. A ctest compares the rule with the table so they cannot drift. Models whose control interface number
differs from 1 need an entry in the table (`interface`), verified from `udevadm info`.

## Safety
- Same packets as today and as upstream sends to every model; nothing new is written.
- "Probable" models: effects and per-key writes allowed, with the notice. First-run per-key write on an
  unverified model shows a one-line confirmation ("this model has not been verified").
- A model the keyboard's table contradicts (no slot for a key we draw) never writes outside the slots it reports.

## Progress
- [x] WP1 read-only `readKeyTable()`: core/KeyTable (parse, header-only reply checksum, slot map and consumer keys from the table, the 11 vendor query packets pinned), Hidraw + Fake, simulated-device tests (exact packets, noise, bad checksum, wrong command, timeout), verified on the real 00c4: 0 differences from the golden capture, the map derived from the keyboard equals the hardware-confirmed one

- [x] WP2 model list from upstream's compatibility table (24 rows, MIT, credited in THIRD_PARTY_NOTICES.md): tiers verified / not verified / unsupported (legacy streaming board, mouse, boards without RGB), service-mode PIDs recognised and never written to, udev rule GENERATED from the table (`make udev-rule`, a test compares the file), detected model and status shown in the footer, writes refused for unsupported / unlisted / service-mode devices (no pointless Retry)
- [x] WP3 layout from the keyboard's own key table: `core/Layout` (visible keys, slots, bounds, undrawn slots; the real 00c4 table gives exactly the hardware-confirmed layout, tested), frames/gradient/preview maths follow the visible box, the controller reads the table read-only once per connection (never for unsupported models; failure falls back to the full 00c4 drawing), editors and preview follow it. Cherry key and Fn are only drawn on the 00c4 (slots confirmed there only).
- [x] WP4 (v1) model definition files: `~/.config/ColorCherryPick/models/*.json` (version 1: pid, name, layout hint), strict validation, caps on size and counts, cannot carry packets / claim verified / touch service-mode ids or the legacy board, `ccp-gen-udev-rule --models-dir` includes them in the udev rule. Deferred: per-model effect lists, hand drawn layout geometry, the 00c4 as a built-in data file (the table stays in code).
- [x] WP5 notices and gating: footer notice (WP2), writes refused for unsupported/unlisted/service-mode (WP2), and now a one-time yes/no before the first PER-KEY picture on a not-verified model (also custom-file models); nothing is sent until yes, the answer is remembered per product id in `confirmed-models.json` next to the state file. Firmware effects are not gated. Known gap: the question needs the model to be known, i.e. after the first successful connection.

## Work packages (each small, tested, author-approved before the next)
1. Backend: read-only `readKeyTable()` (interface extension), Hidraw + Fake, header-only checksum for read replies,
   golden tests from the real 00c4 capture.
2. Model table from upstream's list + tests + udev rule generation/check.
3. Slot map and layout derived from the key table; 00c4 equivalence test; app shows model name and status.
4. Model definition files (format, loader with validation, the 00c4 as the first built-in file, tests with malformed files);
5. Notices and gating for Probable/Unsupported; README section "Adding or verifying a model" and a read-only probe
   tool (the S2 tool, tidied) so other users can send us their key table safely.

## Decisions needed
1. Derive slots and layout from the keyboard's own key table (recommended), instead of per-model data?
2. Allow "Probable" models with a notice and a one-time confirmation before the first per-key write?
3. ~~Mark the legacy streaming model unsupported, for the no-streaming rule?~~ **Amended by the author (2026-12-18):** it is marked
   *not implemented yet*, open to contributions: our packets are not its protocol so writes stay gated, but nothing prevents
   a later backend (docs/ADDING-A-MODEL.md). The no-streaming rule was about flash wear on boards that store what they are sent.
4. Credit and embed upstream's list as data (MIT), no images, no vendor data?
5. Model definition files as described (data only, no raw packets), user folder plus built-ins?
