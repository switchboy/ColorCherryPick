# Code review, round 1 (2026-12-18)

Four reviewers were asked; three delivered. All read-only, same brief, same repository state (`44c4b6c`).

| Reviewer | Model | Status |
|---|---|---|
| Sonnet 5.5 | `claude-agent/sonnet` | delivered |
| DeepSeek V4.1 Flash | `opencode/deepseek-v4.1-flash-free` (hosted free tier) | delivered |
| Qwen | `ollama-local/qwen3.8-flash-next-gyro-gyro-s` (local) | **pending at time of writing** (see end of file) |
| Fable 5.2 | `claude-agent/fable` | not run: needs paid usage credits |

Every finding was checked against the code before anything was changed. Reviewers got some things
wrong, and one suggestion would have broken access to the keyboard (see "Corrections").

## What was fixed

Each fix started with a test that failed first, except where noted.

| # | Finding | Found by | Verdict | Commit |
|---|---|---|---|---|
| 1 | Errors while the keyboard stays connected (wrong echo, rejected mode) were never shown: the banner only appeared when disconnected, and the 30 s poll wiped `errorText` | Sonnet High, DeepSeek Medium | real | `b6cfd39` |
| 2 | udev rule tagged every hidraw node and every USB device of vendor 046a, including the boot-keyboard node (keystrokes) and raw USB | Sonnet High, DeepSeek Medium | real | `6d2f06d` |
| 3 | A timeout mid-transaction left the keyboard transaction open | Sonnet | real | `8df16ef` |
| 4 | The late echo of the best-effort End packet could be taken for the answer to the next packet | Sonnet, DeepSeek | real, reproduced in a test | `8df16ef` |
| 5 | `make uninstall` after a staged install would delete files from the real `/usr` (manifest has no DESTDIR) | DeepSeek | real | `f7c7dc4` |
| 6 | `install` depended on `build`, so `sudo make install` compiled as root | Sonnet | real | `f7c7dc4` |
| 7 | QML scene was destroyed after the objects it binds to | Sonnet | real ordering, no observable symptom | `224d011` |
| 8 | Preview announced 74 colours 30 times a second even when nothing changed | Sonnet, DeepSeek | real (cheap fix only, not profiled) | `224d011` |
| 9 | `read`/`write`/drain did not retry on EINTR; poll deadline truncated | Sonnet, DeepSeek | real, low impact | `8df16ef` |
| 10 | Opener returning success without an fd was accepted; a factory returning no backend crashed the worker | DeepSeek | real, defensive | `8df16ef`, `b6cfd39` |
| 11 | Permission message could name the wrong node | Sonnet, DeepSeek | real | `8df16ef` |
| 12 | `hidraw10` sorted before `hidraw2` | Sonnet | real | `8df16ef` |
| 13 | Directory iteration could throw out of the worker thread | DeepSeek | real | `8df16ef` |
| 14 | HID descriptor parser ignored Push/Pop | DeepSeek | real, low relevance | `8df16ef` |
| 15 | README said `ctest` never touches the keyboard, but one test opened the real node | Sonnet, DeepSeek | real | `8df16ef` |
| 16 | A test that claimed to check "foreign report bytes never appear in error messages" could not fail | Sonnet, DeepSeek | real | `8df16ef` (new test with recognisable payloads) |
| 17 | `EFFECTS-PROPOSAL.md` said 54 bytes / 125 slots; verified layout is 56 / 126 | DeepSeek | real, my own doc error | `224d011` |
| 18 | Misleading comment in `KeyboardPreview.qml`; hardcoded smoke-test range | Sonnet, DeepSeek | nit | `224d011` |

New tests: timeout mid-transaction, late End echo, short echo, endless foreign noise (still times out on
time), foreign bytes in messages, opener without fd, discovery order and permission message, descriptor
Push/Pop, six error-visibility cases, null backend factory, idle preview frames, udev rule scope and syntax.

While testing the Makefile fix I found a bug of my own: CMake's manifest has no trailing newline, so
`read` skipped the last file and `uninstall` left the licence behind. Fixed in the same commit.

## Corrections: where a reviewer was wrong

- **Sonnet: "`make uninstall` double-prefixes DESTDIR".** False. I tested it earlier: the manifest
  contains no DESTDIR at all. The real problem was the opposite one (DeepSeek's finding 5).
- **Sonnet: suggested udev rule** `ATTRS{idVendor}==..., ATTRS{idProduct}==..., ATTRS{bInterfaceNumber}==...`.
  It can never match: udev requires every `ATTRS` key in one rule to match the same parent device, and the
  interface number lives on the interface, the product id on the USB device (checked with
  `udevadm info -a`). Following it would have removed your access to the keyboard. The shipped rule matches
  on `ENV{ID_VENDOR_ID}`, `ENV{ID_MODEL_ID}` and `ENV{ID_USB_INTERFACE_NUM}`, which `udevadm info` shows on
  the device itself, and a ctest forbids `ATTRS{` in the rule.
- **DeepSeek: "close the fd after an aborted transaction"** as one option. Not adopted: the backend now
  waits for the abort echo and discards it, and only closes if no echo arrives.

## Not changed, needs your decision

1. **Restrict discovery to product id 00c4 in the app** (Sonnet). The udev rule now limits who can open the
   node, which gives the same effect for normal users. A code-level allow-list would also stop root users
   and other Cherry models. Your call: allow-list by default, other models behind an opt-in?
2. **Per-key frames (`applyFrame`) assume every chunk is echoed** (Sonnet). Unknown until spike S2.
   Also: our Custom header uses speed Slow, brightness as given, colour black (what cherryrgb-rs does);
   the vendor-tool vector has speed 0 and colour `e0 03 00`. Probably irrelevant, but unverified, and this
   path writes keyboard memory. Gate the UI behind S2.
3. **Two running instances can interleave transactions** (Sonnet, speculative). A single-instance lock is
   cheap. Want it?
4. **Retry button** after a failed Apply (Sonnet, product decision).
5. `customLedChunk` returns a valid empty packet for an out-of-range index (both, nit). Unreachable through
   the public API; left as is.
6. Preview: moving to a model or shader instead of 74 delegates (both, low confidence). Needs profiling first.
7. Project version is still 0.1.0.

## Test gaps still open
Controller destroyed while a request is in flight; an Apply racing a poll probe; QML-level check that the
banner text is visible (the logic is tested through `problem`, the binding is only covered by the smoke
launches); install checks beyond the udev rule; a demo-timing test (`aBurstOfChangesGivesOneDemo`) has a tight
margin on a loaded machine (ran 12 times without failure).

## Actions for you
1. Install the tighter rule, reload udev and replug:
   `sudo install -m 644 packaging/udev/70-cherry-rgb.rules /etc/udev/rules.d/ && sudo udevadm control --reload`
2. Check: `getfacl /dev/hidraw2 | grep user:` should list you; `getfacl /dev/hidraw1 | grep user:` should not.
3. Run the app and press Apply once. If you get "Permission denied", the old rule is in git history:
   `git show 951c091:packaging/udev/70-cherry-rgb.rules | sudo tee /etc/udev/rules.d/70-cherry-rgb.rules`
   and please tell me, because that would mean my reading of the device properties was wrong.
