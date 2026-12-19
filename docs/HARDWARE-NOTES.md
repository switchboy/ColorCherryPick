# Hardware notes: what is verified, what is assumed

This project has been run on **one keyboard**: a CHERRY MX BOARD 2.0S FL RGB (USB `046a:00c4`, US layout). Everything
below that says "verified" means: checked by eye on that keyboard, by the author. Nothing here was checked on any other model.

## Verified on the 046a:00c4
- The control channel: hidraw node of interface 1, usage page 0xFF1C, report id 0x04; every packet is echoed.
- All ten effects the app offers (static, wave, spectrum, breathing, rolling, curve, scan, radiation, ripples, single key),
  with their colour, speed and rainbow behaviour, and all five brightness levels.
- Per-key colours: one frame (start, set-animation Custom, trailer, end, seven data chunks) lights exactly the keys it names.
- The key table: 126 slots in a 21 x 6 matrix; `GetKeymap` and `GetKeyIndexes` give a key code per slot. The slot of 17
  keys was checked by lighting it (W A S D, arrows, Esc, Space, numpad Enter, the Cherry key, Fn, the calculator key and
  the media keys); the rest follow the keyboard's own table.
- The lighting is kept in the keyboard and survives an unplug. It cannot be read back: the answers to the read queries
  were identical in five different lighting states.
- Six unofficial firmware modes that cherryrgb-rs lists (radar, vortex, fire, stars, rain, wave-mid) are ignored by this
  keyboard. A second colour in an effect packet is ignored too. See `spike-1.md`.

## Assumed, not verified
- The strict echo check (every answer must equal the packet) is what the 00c4 does. Another model could answer slightly differently;
  the app then says so and offers a loose, risky fallback that has never been tried on real hardware.
- The recovery after a per-key picture fails half way (write it again up to three times, then switch the lights off) has
  only been exercised with simulated devices. Nobody makes a real keyboard fail half way on purpose.
- Every other model in the table. The list of models, their names and which ones are tested come from cherryrgb-rs'
  compatibility table (MIT). The app marks the boards that table lists as tested "verified" and the rest "not verified";
  none of them has run this app.
- That every model keeps its control channel on interface 1 (the udev rule grants only that).
- That the key table's index bytes equal the slot positions on other models (true on the 00c4). A table that disagrees is
  not used, and per-key colours are then refused for that board.
- The legacy MX BOARD 6.0 RGB speaks another, streaming protocol and is not implemented.

## Reports are welcome
If you own another Cherry RGB keyboard, a report of what worked or did not is the most useful contribution. See
[../CONTRIBUTING.md](../CONTRIBUTING.md). Please do not paste raw hidraw dumps: that node also carries keystroke related reports.

Details and the raw findings: `spike-0.md` (protocol), `spike-1.md` (effects), `spike-2.md` (key table and per-key frames).
