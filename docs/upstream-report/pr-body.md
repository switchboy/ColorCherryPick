# Description

Reports the **CHERRY MX BOARD 2.0S FL RGB (USB 046a:00c4)** as working, and updates its row in `docs/COMPATIBILITY.md`.

Tested on Linux (Arch, kernel 7.x), keyboard on a normal USB port, no kernel driver detach needed.

**Works (verified by eye on the keyboard):**
- `cherryrgb_cli 0.2.10`, `-p 0x00c4`: static colour (red, green, blue) and brightness.
- Through an independent hidraw-based implementation I wrote against the same protocol: every official mode
  (wave incl. the rainbow flag, spectrum, breathing, rolling, curve, scan, radiation, ripples, single key), all
  five brightness levels. Colour and speed bytes behave as documented here.
- The control channel is the hidraw node of interface 1, usage page 0xFF1C, report id 0x04, as in this repo.
  Sending only `TransactionStart`, `SetAnimation`, the second `SetAnimation` and `TransactionEnd` is enough;
  the state-query preamble (`GetKeymap` etc.) is not required for a set.

**Not tested:** custom per-key colours, key remapping.

**One observation that may help other implementations:** on this keyboard the interface 1 hidraw node also
delivers reports with other report ids (seen: 0x03 with 3 bytes, 0x05 with 9 bytes) between a command and its
echo. A reader that treats the next report as the echo will fail intermittently even though the keyboard accepted
the command. Skipping reports whose id is not 0x04 and waiting for the matching echo fixes it.

Nothing else in the repository is changed.

## Type of change

- [x] Adds/updates Documentation
