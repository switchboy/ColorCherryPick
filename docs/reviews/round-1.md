# Code review, round 1 (2026-12-18)

Four reviewers were asked; three delivered. All read-only, same brief, same repository state (`b0f1ad3`).
The fixes below were made while Qwen was still running, so its line numbers referred to the older code;
its findings were matched by content.

| Reviewer | Model | Status |
|---|---|---|
| Sonnet 5.5 | `claude-agent/sonnet` | delivered |
| DeepSeek V4.1 Flash | `opencode/deepseek-v4.1-flash-free` (hosted free tier) | delivered |
| Qwen | `ollama-local/qwen3.8-flash-next-gyro-gyro-s` (local, nothing left the machine) | delivered last |
| Fable 5.2 | `claude-agent/fable` | not run: needs paid usage credits |

Every finding was checked against the code before anything was changed. Reviewers got some things
wrong, and one suggestion would have broken access to the keyboard (see "Corrections").

## What was fixed

Each fix started with a test that failed first, except where noted.

| # | Finding | Found by | Verdict | Commit |
|---|---|---|---|---|
| 1 | Errors while the keyboard stays connected (wrong echo, rejected mode) were never shown: the banner only appeared when disconnected, and the 30 s poll wiped `errorText` | Sonnet High, DeepSeek Medium | real | `133c64b` |
| 2 | udev rule tagged every hidraw node and every USB device of vendor 046a, including the boot-keyboard node (keystrokes) and raw USB | Sonnet High, DeepSeek Medium | real | `eb24669` |
| 3 | A timeout mid-transaction left the keyboard transaction open | Sonnet | real | `ca51fa5` |
| 4 | The late echo of the best-effort End packet could be taken for the answer to the next packet | Sonnet, DeepSeek | real, reproduced in a test | `ca51fa5` |
| 5 | `make uninstall` after a staged install would delete files from the real `/usr` (manifest has no DESTDIR) | DeepSeek | real | `54164c7` |
| 6 | `install` depended on `build`, so `sudo make install` compiled as root | Sonnet | real | `54164c7` |
| 7 | QML scene was destroyed after the objects it binds to | Sonnet | real ordering, no observable symptom | `7ba1595` |
| 8 | Preview announced 74 colours 30 times a second even when nothing changed | Sonnet, DeepSeek | real (cheap fix only, not profiled) | `7ba1595` |
| 9 | `read`/`write`/drain did not retry on EINTR; poll deadline truncated | Sonnet, DeepSeek | real, low impact | `ca51fa5` |
| 10 | Opener returning success without an fd was accepted; a factory returning no backend crashed the worker | DeepSeek | real, defensive | `ca51fa5`, `133c64b` |
| 11 | Permission message could name the wrong node | Sonnet, DeepSeek | real | `ca51fa5` |
| 12 | `hidraw10` sorted before `hidraw2` | Sonnet | real | `ca51fa5` |
| 13 | Directory iteration could throw out of the worker thread | DeepSeek | real | `ca51fa5` |
| 14 | HID descriptor parser ignored Push/Pop | DeepSeek | real, low relevance | `ca51fa5` |
| 15 | README said `ctest` never touches the keyboard, but one test opened the real node | Sonnet, DeepSeek | real | `ca51fa5` |
| 16 | A test that claimed to check "foreign report bytes never appear in error messages" could not fail | Sonnet, DeepSeek | real | `ca51fa5` (new test with recognisable payloads) |
| 17 | `EFFECTS-PROPOSAL.md` said 54 bytes / 125 slots; verified layout is 56 / 126 | DeepSeek | real, my own doc error | `7ba1595` |
| 18 | Misleading comment in `KeyboardPreview.qml`; hardcoded smoke-test range | Sonnet, DeepSeek | nit | `7ba1595` |
| 19 | fd leak when an opener fails after opening; unvalidated timeout; per-frame colour allocations; explicit worker deletion; extra tests (see Qwen section) | Qwen | real | this round's last commit |

New tests: timeout mid-transaction, late End echo, short echo, endless foreign noise (still times out on
time), foreign bytes in messages, opener without fd, discovery order and permission message, descriptor
Push/Pop, six error-visibility cases, null backend factory, idle preview frames, udev rule scope and syntax.

While testing the Makefile fix I found a bug of my own: CMake's manifest has no trailing newline, so
`read` skipped the last file and `uninstall` left the licence behind. Fixed in the same commit.

## Qwen's findings

Most duplicated the other two (invisible protocol errors, udev scope, EINTR, the test that cannot fail,
54/125 doc error, README claim, hardcoded smoke range). What was new, with verdicts:

| Qwen finding | Verdict |
|---|---|
| `open()` can leak an fd if the opener fails after opening something | real, fixed (`HidrawBackend::open`), test added |
| `timeoutMs` is not validated | fixed (clamped to 0..60000 ms) |
| Preview allocates colours per delegate per frame | fixed (constants hoisted) |
| `BackendWorker` may leak because `finished` -> `deleteLater` may not run | **not supported**: address/leak sanitizers are clean over ~25 create/destroy cycles. Still changed: the worker is now deleted explicitly after the thread stops, which makes the order obvious |
| Custom header sends speed `Slow`, vendor vector has speed 0 | same as the open question for you (below); now pinned by a test so a change is deliberate |
| Tests missing: short echo, probe sends nothing, noise after the echo, shutdown while busy, flash-wear invariant | all added |
| **"HID long items are parsed wrong"** | **wrong.** A long item is `0xFE`, a data-size byte, a tag byte, then the data: `3 + size`, which the code does. Qwen applied the short-item size rule. A new test pins the length from both sides (data that looks like a Report ID is skipped, the real one right after is found) |
| "A late echo of packet N is read as the answer to N+1" (speculation) | **not possible** as described: packet N+1 is never written before N's echo has been read. The real instance of this, the abort packet's echo, was already fixed |

## Sanitizers (not requested by the reviewers, run to check their threading concerns)
- **AddressSanitizer + LeakSanitizer + UndefinedBehaviorSanitizer**: clean on every test binary and on the app
  launched in every effect mode (so including the real shutdown order).
- **ThreadSanitizer**: inconclusive. It reported races only against Qt's own queued-event and thread-exit
  synchronisation (Qt is not built with TSAN, so its futex based locks are invisible to it) and then crashed
  internally (`sanitizer_thread_registry.cpp CHECK failed`). It proves nothing in either direction here.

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

0. **Does the keyboard keep its lighting after a power cycle?** (Qwen question 4.) Unknown. If it does not, the app
   would have to reapply on start, which contradicts "writes only on Apply". You know this one: after you replugged the
   keyboard earlier, did it keep the last effect?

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
   `git show 64cc33f:packaging/udev/70-cherry-rgb.rules | sudo tee /etc/udev/rules.d/70-cherry-rgb.rules`
   and please tell me, because that would mean my reading of the device properties was wrong.
