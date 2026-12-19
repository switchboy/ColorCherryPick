# Adding a keyboard model, or a whole protocol

The app is not meant to be locked to one keyboard. Everything it knows about a model lives in one table
(`core/Models.cpp`), and the way it talks to a keyboard sits behind one interface (`backend/KeyboardBackend.h`).

## 0. Without touching the source: a model file
Put a JSON file in `~/.config/ColorCherryPick/models/` (any `*.json`, read in name order at startup):
```json
{ "version": 1,
  "models": [ { "pid": "0x00b7", "name": "My Cherry board" } ] }
```
- `pid`: number or hex string; `name`: 1 to 64 characters. The layout is not described anywhere: the app reads it from the
  keyboard's own key table. (Older files with a `layout` key still load: unknown keys are ignored.)
- It describes a board of the **standard protocol** only. There is nowhere to put a packet, "verified" cannot be claimed
  (the app shows "custom model file", not verified), service-mode ids and the legacy streaming board cannot be touched.
  Unknown fields are ignored. A broken file or entry is skipped with a warning on the terminal; it never stops the app.
- An entry with the PID of a built-in row renames it and keeps its tier (the app then adds "custom model file" to the
  name). A built-in "no RGB" row can be declared RGB, but only as "not verified". The mouse can never become a keyboard.
- The model table is read once at startup and then sealed: edit your file, then restart the app.
- The app also needs permission to open the device: regenerate the rule including your file and install it, then replug:
  `build/tools/ccp-gen-udev-rule --models-dir ~/.config/ColorCherryPick/models | sudo tee /etc/udev/rules.d/70-cherry-rgb.rules`
  (`sudo udevadm control --reload`). The control interface is assumed to be interface 1.
- Limits: 64 KB per file, 32 files, 64 models per file. Not implemented in v1: per-model effect lists and hand drawn layouts.

## 1. A model of the standard protocol (the 00c4 and its relatives)
These boards speak the protocol the app implements: 64-byte reports, settings kept in the keyboard.
1. Find the USB id: `lsusb | grep 046a`. Check the control interface: `udevadm info -a -n /dev/hidrawN`. The app and the
   udev rule assume the control channel is on interface 1; a board that differs gets "permission denied" and needs a
   change to the rule generator first (open an issue).
2. Add or adjust the row in `core/Models.cpp`: name, PID, `Protocol::Standard`, status `Probable`. Rows come from
   cherryrgb-rs' compatibility table; keep its names.
3. Regenerate the udev rule: `make udev-rule`. A test compares the file with the table. Install the rule, replug.
4. `make test`, then run the app and try an effect and a per-key frame. If something is wrong, open an issue with the
   model, what you saw and (read-only) the key table the app reads from the keyboard.
5. To move a model to `Verified`, say in the pull request what you tried and what the keyboard did. Photos help.
Never put a keyboard's firmware or bootloader commands anywhere in a row or a backend: the app only sends the packets of
the standard protocol, and it never writes to a board that shows its service-mode id.

## 2. A model with another protocol (for example the legacy MX BOARD 6.0 RGB)
Nothing prevents this; it just is not done yet, because the maintainer does not have such a board. You would:
1. Add a value to `Protocol` (core/Models.h) and set it on the models that speak it.
2. Implement `KeyboardBackend` for it: `open`, `close`, `isOpen`, `device`, `applyEffect`, `applyFrame`, `readKeyTable`
   (return `ErrorCode::Unsupported` for what the hardware cannot do). Keep calls blocking, with a timeout.
3. Tests: a simulated device like the socketpair one in `tests/tst_hidraw_backend.cpp`, and the shared contract in
   `tests/BackendContract.h`, which every backend must pass.
4. Mark the protocol implemented (`isImplemented`) and the models `Probable`/`Verified`; regenerate the udev rule.
5. A protocol that must be streamed continuously needs a design of its own (a background service, what happens on
   suspend, replug and exit). Upstream documents the legacy one: cherryrgb-rs `docs/PROTOCOL.md` (MIT).
Ground rules for any backend: read-only probing first; never log or display report contents the app did not ask for (the
control node also carries keyboard activity); never write at animation rate to keyboards that store what they are sent.

## Licence hygiene
Only data that is yours or MIT-compatible: no vendor installer or software files, no tables copied from GPL projects
(OpenRGB is GPL-2.0), no product photos as layout sources. The keyboard's own key table plus standard layouts is enough.
