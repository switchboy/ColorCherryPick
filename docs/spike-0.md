# Spike 0: does cherryrgb-rs work on a 046a:00c4?

Result: **YES** for static colour + brightness. Verified on 2026-12-17.

- Device: CHERRY MX BOARD 2.0S FL RGB, `046a:00c4`
- Tool: cherryrgb_cli 0.2.10 (upstream commit 495a52c), built with cargo, no root.
- Command: `cherryrgb_cli -p 0x00c4 -b low animation static medium 0000ff`
- Observed: keyboard turned blue at low brightness; typing normal; no ghost
  keys or lag noticed; every packet echoed back by the device with a valid checksum.

## Access (udev)
- Needed `uaccess` ACLs on the hidraw nodes; see `packaging/udev/70-cherry-rgb.rules`.
- **Lesson:** the rule file must sort before `73-seat-late.rules`. At `99-` the tag
  is set but the ACL is never applied. Also needs a real replug to take effect.
- No kernel driver detach and no libusb were needed.

## Transport
- `/dev/hidraw` node of **interface 1**, vendor usage page **0xFF1C**
  (this keyboard exposes two hidraw nodes; the other is the normal keyboard).
- 64-byte reports, report ID `0x04`. Same layout for OUT and the echoed IN report.

## Packet layout (derived from debug log, not yet from a spec)
```
byte 0      report id = 0x04
byte 1..2   checksum, u16 little endian
byte 3      command
byte 4..    payload, zero padded to 64 bytes
checksum    = sum of bytes 3..63 (verified for all 4 packets in the log)
```
Commands seen: `01` TransactionStart, `06` SetAnimation, `02` TransactionEnd.

SetAnimation payload (offsets from start of report):
```
4..8   09 00 00 55 00   unknown, constant in this capture
9      mode        (Static = 0x03)
10     brightness  (Low = 0x01)
11     speed       (Medium = 0x02)
12     pad
13     rainbow flag
14..16 R G B       (blue = 00 00 ff)
```
RGB offsets 14..16 verified with red (`ff 00 00`), green (`00 ff 00`) and
blue (`00 00 ff`); the user confirmed all three displayed correctly.
Captured red report head: `04 69 01 06 09 00 00 55 00 03 01 02 00 00 ff 00 00`.

Sequence for one change:
1. TransactionStart
2. SetAnimation (the requested effect)
3. SetAnimation `01 18 00 55 01 ...` (mode Wave, brightness Off, colour 0).
   Purpose unknown. Replay it exactly until we understand it.
4. TransactionEnd

## Verified later (milestone 2 captures)
- Brightness byte (offset 10): off 0, low 1, medium 2, high 3, full 4.
- Speed byte (offset 11): very_fast 0, medium 2, slow 3 (ignored by static mode).
- The set transaction is the LAST four packets only. The CLI first sends a
  state-query transaction (commands `03`, `07`, `1b`, about 12 packets) that we
  do not replicate yet.

## Open questions
- ~~Is the state-query preamble required before a set?~~ **No.** Verified in M4
  with our own HidrawBackend: the bare 4-packet set changed the lighting
  (red full for 3 s, then green medium), confirmed visually.
- Meaning of the second SetAnimation and of the `09 00 00 55 00` constants.
- Mixed colours (e.g. 80c0ff) and gamma/white balance not yet tested.
- Brightness range: CLI offers off/low/medium/high/full; confirm byte values.
- Descriptor detail: the control node is the hidraw of interface 1 whose report
  descriptor has report id 4 under usage page 0xFF1C (id 5 also exists there).
- ~~Does the keyboard persist~~ **Yes, lighting survives unplug and replug** (author, 2026-12-18); the app never needs to reapply on start.
- (old wording) Does the keyboard persist the setting across power cycles, or must we reapply?
- Behaviour when the device is unplugged mid transaction.

## Conclusion for the architecture
A zero-dependency native backend over `hidraw` is feasible: open the correct
node (match vendor `046a`, interface 1, usage page `0xFF1C`), write 64-byte
reports, read the echo. Enumerate via sysfs/udev or the HID report descriptor
instead of hardcoding `hidrawN`.

## Vendor-tool packet vectors (not hardware captures)
cherryrgb-rs unit tests contain 20 SetAnimation packets from the Cherry vendor tool
(wave, spectrum, breathing, rolling, curve, scan, radiation, ripples, single key,
static, custom) and the 7 all-zero SetCustomLED chunks. `tests/tst_protocol.cpp`
checks our encoder reproduces every one. Per-key layout: command 0x0B, length at [4],
byte offset u16 LE at [5..6], RGB triples from [8], 56 bytes per chunk, 126 key slots, 7 chunks.
These prove the layout matches the vendor's; they do not prove the 00c4 accepts them.

## Finding (S1): the hidraw node carries other report ids
Seen on the real 00c4 while switching modes: reports with id 0x03 (3 bytes) and id 0x05
(9 bytes) arrive on the same hidraw node between our packet and its echo. They are not
ours (our channel is id 0x04). The first backend version treated any report as the echo
and failed intermittently with "unexpected report" even though the keyboard applied the
command, leaving the transaction half-open. Fix: skip reports whose id is not 0x04,
wait for the echo until the timeout, never print foreign report contents (they may
reflect keyboard activity), and best-effort send TransactionEnd after a mismatch on our own channel.

## Can the current lighting be read back? (2026-12-18)
No, not with any read command we know. The replies to 0x03, GetKeymap and GetKeyIndexes were byte for byte identical in five lighting
states (static green, wave, breathing, per-key, static again). The app therefore saves what it last applied (see docs/history/PROPOSAL.md).
