# Review round 2: multi-model code review of the multi-model work

Scope: everything added after round 1 (model table, layout from the key table, model files, confirmation, single
instance) plus the whole project. Reviewers (each module read by two): Claude Sonnet and a local Qwen on all six
modules (M1 protocol and key table, M2 hidraw backend, M3 model table / files / udev, M4 layout and colour maths,
M5 controller / state / single instance, M6 UI); Claude Opus on the whole project; Claude Sonnet on a UX proposal; the
author's own UI comments. Gemini (free tier has a zero token limit), OpenAI (provider key misconfigured) and DeepSeek (free
limit) returned nothing, so no finding below comes from them.

How findings were weighed:
- raised independently by 2+ reviewers: high weight, still checked in the code;
- raised by one reviewer: verified in the code before acting;
- contradicted by the code, or an artefact of the review set-up: rejected (reason given).

Legend: FIX = done in this round, DECIDE = needs the author, DEFER = real but later, REJECT = not a problem.

## A. Safety gate (highest weight)

| # | Finding | Raised by | Verdict |
|---|---|---|---|
| A1 | The "not verified" confirmation is decided on the UI thread from a cached display string. Bypassed when the device is not yet known (startup, after unplug), after a model swap inside the poll window, by Retry and by a queued request | Opus, Sonnet M5, Qwen M5 (high), Sonnet M6 | FIX: the check moves into the worker, keyed on the opened device's product id and a worker-owned confirmed set, compares the status enum, never strings |
| A2 | The worker's gate passes when the backend cannot name its device | Qwen M5, Opus | FIX: unknown device is refused |
| A3 | `m_lastFailed` survives a device change and is not cleared by a refusal | Sonnet M5, Qwen M5 | FIX |
| A4 | The confirmation dialog stays open after an unplug (Yes then does nothing) and closes silently on Escape | Sonnet M6, Qwen M6 | FIX |
| A5 | A user model file can turn the mouse (0x01A4) into a writable board and put it in the udev rule | Sonnet M3, Qwen M3 (high) | FIX: the mouse is not overridable; the guard also looks at the protocol, not only the status; `writeBlockReason` uses `isSupported` |
| A6 | The opt-in hardware test writes lighting to whatever Cherry node it finds, without the model gate | Opus | FIX |
| A7 | "Verified" is used for five boards that only upstream has run; this app has run on one | Opus | DECIDE (see end) |
| A8 | Fallback layout writes 00c4 slots to a board whose key table could not be read | Opus | FIX: per-key Apply is refused for a non-00c4 board without a table |

## B. Backend (M2)

| # | Finding | Raised by | Verdict |
|---|---|---|---|
| B1 | The opened node is not re-checked: another device can take the same hidrawN between discovery and open | Sonnet M2, Qwen M2 | FIX: HIDIOCGRAWINFO after open |
| B2 | `std::stol` can throw in the discovery sort (hostile sysfs names) | Sonnet M2, Qwen M2 | FIX |
| B3 | `drainInput` is unbounded | Sonnet M2, Qwen M2 | FIX |
| B4 | After a protocol error the abort can swallow the wrong echo | Sonnet M2, Qwen M2 | FIX: the abort looks for the end echo and the backend closes |
| B5 | `readKeyTable` does not abort or close like `sendAll` | Sonnet M2 | FIX |
| B6 | A failure in the tail of a per-key frame leaves no cleanup | Sonnet M2, Qwen M2 | FIX: best-effort end packet, then close; documented |
| B7 | HID_ID bus is ignored and ids are truncated to 16 bits | Sonnet M2, Qwen M2 | FIX |
| B8 | A timeout of 0 makes every exchange time out | Sonnet M2, Qwen M2 | FIX: clamp |
| B9 | Unbounded sysfs descriptor read | Qwen M2 | FIX: cap |
| B10 | Descriptor check does not verify size/count; Report ID before Usage Page is missed | Sonnet M2 | DEFER (no real descriptor does this; noted) |
| B11 | Reply mismatch message prints 8 bytes of the device's own reply | Sonnet M1, Qwen M5 | REJECT: bytes of OUR channel (report id 4) only, header only; rule 3 is about foreign reports |

## C. Protocol, key table, layout maths (M1, M4)

| # | Finding | Raised by | Verdict |
|---|---|---|---|
| C1 | `keySlot()` has no upper bound | Sonnet M1, Qwen M1, Sonnet M4 | FIX |
| C2 | `isValidReadReply` does not bound the length byte; `parseKeyTable` trusts index bytes | Sonnet M1, Qwen M1 | FIX |
| C3 | Out-of-range `customLedChunk` builds an unknown packet shape (a test locks it in) | Sonnet M1 | FIX: refuse instead |
| C4 | Gradient/preview maths: NaN and zero-width box reach `lround` (UB) | Sonnet M4, Qwen M4 | FIX |
| C5 | `SlotMap` overload of `buildFrame` has no duplicate-slot check | Sonnet M4, Qwen M4 | FIX |
| C6 | `previewKeyIndexByHid(0)` matches the first usage-less key | Sonnet M4, Qwen M4 | FIX |
| C7 | An all-hidden layout returns the full box | Sonnet M4, Qwen M4 | FIX |
| C8 | `paint()` counts duplicates; `addStop` gap search ignores the ends | Sonnet M4, Qwen M4 | FIX (count) / REJECT (UI heuristic) |
| C9 | Gradient parameter uses box corners, so end stops are never fully reached | Sonnet M4 | REJECT: intended and tested ("near"), comment reworded |
| C10 | Curve wrap by box height, SingleKey ignores speed in the preview | Sonnet M4, Qwen M4 | DEFER (preview is an approximation, documented) |
| C11 | `KeyTable.h` includes `PerKeyColors.h` (layering smell) | Sonnet M1 | DEFER |

## D. Model table, files, access (M3)

| # | Finding | Raised by | Verdict |
|---|---|---|---|
| D1 | `static_cast<int>(double)` before the range check: UB on 1e300 (model files, confirmed models) | Sonnet M3, Qwen M3 | FIX |
| D2 | `interfaceNumber` is stored, documented as working, read by nothing | Opus, Sonnet M3, Qwen M3, Qwen M2 | FIX: field removed, docs say interface 1 is assumed |
| D3 | `layout` hint is validated and documented but used nowhere | Opus | FIX: removed from the table; old files that still carry it keep loading (unknown fields are ignored) |
| D4 | Pointers from `findModel` die on `setCustomModels`; the mutable table is protected only by a comment | Opus, Sonnet M3, Qwen M3 | FIX: the table is frozen after startup, later changes are refused |
| D5 | A model file renaming a verified row keeps "verified" while the docs say "custom, not verified" | Opus | FIX: a custom entry always shows as custom; status text keeps the built-in tier |
| D6 | Symlink to a FIFO could hang the loader; file cap counts only opened files | Sonnet M3, Qwen M3 | FIX |
| D7 | Control characters other than ASCII (bidi, C1) in names | Sonnet M3 | DEFER (names are shown as plain text; checked) |
| D8 | `kCherryVendorId` defined in two headers of one namespace | Opus | FIX |
| D9 | udev scope test is weak | Sonnet M3 | FIX (checks the PID list shape) |
| D10 | Rule generator can widen the rule from user files without saying so | Sonnet M3 | FIX: it lists the custom PIDs on stderr |

## E. Controller, state, single instance (M5)

| # | Finding | Raised by | Verdict |
|---|---|---|---|
| E1 | Saved picture is restored through the 00c4 slot map before the real layout is known | Sonnet M6, Qwen M5, Qwen M6 | FIX: the saved slots are re-mapped when the layout arrives |
| E2 | `StateStore` reads without a size cap; an empty frame still starts the per-key tab | Sonnet M5, Qwen M5 | FIX |
| E3 | Single instance: two simultaneous starts can both win; /tmp fallback can be pre-created by another user | Sonnet M5, Qwen M5 | FIX |
| E4 | `m_thread.start()` result unchecked | Qwen M5 | DEFER (cannot fail in practice) |
| E5 | `layoutChanged` lambda outlives the editors it points to | Qwen M5 | REJECT: no event loop runs during teardown, so the lambda cannot fire; checked |
| E6 | Black keys are not saved | Qwen M5 | DEFER (documented) |
| E7 | `--smoke-test` / `--screenshot` without `--fake-backend` skip the lock and use the real keyboard | Opus | FIX: they imply the fake backend unless told otherwise |

## F. UI (M6, author, design proposal)

| # | Finding | Raised by | Verdict |
|---|---|---|---|
| F1 | "Edit these keys" silently replaces the hand-painted per-key picture | Qwen M6 (high) | FIX: asks first when the editor has colours |
| F2 | Hard-coded white strokes and orange text fail on a light theme | Sonnet M6, Qwen M6, design proposal | FIX |
| F3 | Painting keys and moving stops are mouse-only | Sonnet M6, Qwen M6 | DEFER to a follow-up (needs a design: focusable keys and a position field) |
| F4 | `canApply` goes stale at brightness Off | Sonnet M6 | FIX |
| F5 | Frame glow can come from a hidden key; hidden keys may still take presses | Sonnet M6, Qwen M6 | FIX |
| F6 | Gradient bar rebuilds its sample lists on every read | Sonnet M6, Qwen M6 | FIX (cache) |
| F7 | Hex field rejects pasted text with spaces | Sonnet M6 | FIX |
| F8 | Author: tab design, About + how-to, golden-ratio spacing, picker at the same height in every mode | author, design proposal | FIX (real tabs on a panel, spacing scale, fixed picker slot, About dialog) |
| F9 | Design proposal: "window is light with unreadable text" | design proposal | REJECT: artefact of headless screenshots; the real session renders dark and consistent |

## G. Publication readiness (Opus)

| # | Finding | Verdict |
|---|---|---|
| G1 | LICENSE missing, install fails | REJECT: removed from the review snapshot on purpose (it carries the author's name); the real file is in the repo |
| G2 | README privacy section says the rule covers one model | FIX |
| G3 | Stale comments (spike S1/S2 "unverified", "not known yet", `kStrings`, "74 delegates", "104 keys", a test comment that says only two apply methods exist) | FIX |
| G4 | Internal process docs ("the author", planning, contradictory progress lists) | FIX: moved to docs/history, short ARCHITECTURE and HARDWARE-NOTES added |
| G5 | Qt Network and Qt Test not listed as build dependencies | FIX |
| G6 | Tests that can pass by accident (substring "verified" matches "not verified", fixed 50 ms waits, FakeBackend vectors read across threads) | FIX |
| G7 | CONTRIBUTING, SECURITY, issue template, AppStream metainfo, probe tool promised in the plan | FIX (docs) / DEFER (probe tool, AppStream) |
| G8 | Dead helpers (`setStatic`, `staticColorTransaction`, `applyStatic`), `Pending` wrapper, duplicated store condition | FIX where trivial |

## Open decisions for the author
1. Tier naming (A7): "verified" for boards only upstream tested overstates. Proposal: `Verified` = this app on hardware (the 00c4),
   `Tested upstream` = shown as such and asked like not-verified boards.
2. Removing `interfaceNumber` and the layout hint (D2, D3) changes what model files can say.
3. Author line in the About dialog.

## Outcome

Fixes, each with tests written first (and, for the abort path, checked by mutating the fix away):

| Commit | Covers |
|---|---|
| `5a0c22d` gate | A1 A2 A3 A4 A6: the per-key confirmation moved into the worker; unknown device refused; stale Retry dropped; dialog closes and ignores Escape; hardware test gated |
| `b4d9d93` models | A5 D1-D6 D8-D10 G2: mouse cannot be overridden, UB casts, table sealed after startup, dead fields removed, udev scope test, README rule text |
| `a77135c` backend | B1-B9: node re-check, strict discovery parsing, abort waits for the End echo, bounded drain, timeout 0 means default |
| `1222efe` core | A8 C1-C8 G3: out of range chunk refused, key table numbering checked, NaN and empty box guards, per-key needs the keyboard's slots, stale comments |
| `ae433fa` app | E1 E2 E3 F1 F4-F7: restore through the real layout, state file caps, lock file for the single instance, replace confirmation, hex field, hidden keys |
| `5fbdfcd` ui | F2 F8: real tabs, spacing scale, picker position, About dialog, palette colours |
| docs | G4 G5 G7: history moved to `docs/history/`, ARCHITECTURE, HARDWARE-NOTES, CONTRIBUTING, SECURITY, issue template, build dependencies |

Where the first verdict changed while fixing:
- **A5 / D3 / D2:** removing `interfaceNumber` and the layout hint was done as planned; model files that still carry a `layout` key load.
- **B4:** the first plan ("close after a protocol error") would have broken the contract that the backend stays open and the next
  Apply works. The abort now waits for the End echo specifically instead.
- **C2:** a key table whose index bytes differ from the entry position is now refused. This is stricter than before: such a board
  keeps its effects but gets no per-key colours until someone verifies its numbering.
- **E3:** `listen()` first was tried and did not work (Qt 6.12 lets a second server take over an address in use; the new test
  showed it). A `QLockFile` decides who is first.
- **E7 (smoke test / screenshot use the real keyboard): REJECTED.** Those flags only connect and read the key table; nothing in
  them can write. Tests pass `--fake-backend`.
- **E5 (layout lambda outliving the editors): REJECTED**, no event loop runs during teardown.

Deferred (real, not done): B10 descriptor size/count check, C10 preview approximations (Curve wrap, SingleKey speed), C11 `KeyTable.h`
including `PerKeyColors.h`, D7 non-ASCII control characters in names (names are shown as plain text), E4 `QThread::start`
result, E6 black keys in the saved state, F3 keyboard access for painting keys and moving gradient markers, G7 AppStream
metainfo and a probe tool.

Still open for the author: A7 (tier naming), the author line in the About dialog.

Verification notes: the sanitizer run (ASan + UBSan, flags confirmed in the build) is clean on every suite. A ThreadSanitizer build
of the controller and backend suites reports races only inside Qt's own queued event allocation and the QtTest watchdog
(Qt is not instrumented, and its futex based synchronisation is invisible to TSan, including the blocking shutdown call): it is
inconclusive, not a clean bill. One earlier "sanitizer clean" run in this round used an uninstrumented build directory by
mistake and was discarded.
