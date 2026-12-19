# ColorCherryPick: Proposal

> **Design history.** Written while the project was being built and kept for reference. Parts are superseded by the code;
> the current design is in [../ARCHITECTURE.md](../ARCHITECTURE.md) and what is known about the hardware in
> [../HARDWARE-NOTES.md](../HARDWARE-NOTES.md).

Status: DECIDED (rev 2). C++17 / Qt6, native HID backend, MIT, global colour first.
CLI spike (milestone 0) comes first to confirm protocol compatibility.

## Decisions (rev 2)
- Language: C++17 with Qt6 (QML UI), CMake. No Python in the shipped app.
- Backend: native, no third party runtime dependency beyond Qt where possible.
  Candidates to settle after the spike: raw `hidraw` (zero deps, Linux only)
  vs libusb. Protocol was observed via cherryrgb-rs, which uses libusb and
  detaches the kernel driver. The spike decides which transport we need.
- Scope v1: global colour, brightness, basic static effect. Per-key and rainbow later.
- Licence: MIT (cherryrgb-rs is MIT, so porting packet layouts is compatible;
  do NOT copy OpenRGB code, it is GPL-2.0).
- Nothing runs as root. One udev rule is installed by the user.

- Name: ColorCherryPick. Tests: Qt Test. UI: plain QtQuick Controls, KDE
  (Breeze, light and dark) style via `org.kde.desktop`, no Kirigami.
- Layout: `core/` (no Qt), `backend/` (interface, fake, hidraw), `app/` (QML).

## Progress
- [x] M0 hardware spike (docs/spike-0.md)
- [x] M1 skeleton: CMake, `core` lib with `Rgb`, Qt Test, empty themed window
- [x] M2 protocol encoder (`core/Protocol.*`, golden tests from captured packets)
- [x] M3 `KeyboardBackend` interface (blocking, `Status` results), `FakeBackend`, shared contract tests
- [x] M4 `HidrawBackend` + sysfs discovery + descriptor parser; contract passes on fake, socketpair device and real hardware (`CCP_HARDWARE_TESTS=1`)
- [x] M5 app: `KeyboardController` (worker thread, newest-request-wins), colour picker, brightness steps, keyboard preview, corner spinner, disconnect banner. Sends only on Apply.
- [x] M5.1 poll every 30 s: close+reopen the node to notice unplug/replug (no backend interface change, no spinner flicker)
- [x] M6a packaging: Makefile wrapper, `make install/uninstall`, desktop entry, icon, udev rule, licence
- [x] M7 backend: `applyEffect` + `applyFrame`, generalised encoder, per-key chunk encoder; golden tests from 20 vendor-tool packets (not hardware captures)
- [x] S1 spike: all 10 firmware modes verified on the 00c4 by eye (docs/spike-1.md); found and fixed the foreign-report bug
- [ ] S2 spike: read-only index map; first per-key write on hardware
- [x] E1 effects UI: mode selector, contextual controls, animated preview (core/PreviewAnimation, tested without a screen), one smoke launch per mode
- [x] E1.1 preview fixes from author feedback: Scan ping-pong, Ripples fade when the front reaches the end (speed-scaled), automatic demo press on G for reactive modes (debounced)
- [x] E2a groundwork (no hardware): full-size ANSI drawing (104 keys) with names and USB HID usage ids, per-key colour model (fill, clear, paint WASD / arrows), pure `buildFrame(colors, slotMap)`, Whole keyboard / Per key tabs. Per-key Apply is DISABLED: no verified key map yet, nothing is wired to applyFrame.
- [x] S2/S2b: the keyboard's own key table read (read-only), per-key writes verified by eye on the 00c4, special keys identified (docs/spike-2.md)
- [x] E2b: verified slot map, real layout (Cherry key, calculator, media keys, Fn), per-key Apply wired through the controller (one frame per Apply, retryable); author checked: Apply is a 1:1 copy of the picture, brightness scales the whole frame
- [x] E2c author feedback: base colour. Brush and Base swatches (the one picker edits the selected one), Fill all with base, right-click paints a key back to the base colour. Headless UI integration test drives the real Main.qml (tests/tst_ui_colours.cpp)
- [x] E3 remember the last applied settings (the keyboard cannot be read back): app/StateStore (JSON, atomic write, tolerant load), saved only after a successful write, restored into the tabs and controls; fake keyboard and smoke tests never touch the real file
- [x] E4 gradient tab: 2..6 colour stops with draggable markers on a bar, angle, live preview on the full layout; computed per key and sent as one per-key frame; own preview so hand-painted keys are never overwritten; 'Edit these keys' copies into the per-key tab. Real mouse drags are tested headlessly (found a real bug: a list model rebuilt the dragged marker mid-drag)
- [ ] M-multi multi-model support: docs/history/MULTI-MODEL-PROPOSAL.md (needs the author's decisions)
- [ ] (old entry) after spike S2: HID usage -> lighting slot map from the keyboard's own read-only answers; enable per-key Apply; first per-key write on hardware (author present)
- [ ] E2 (older entry) per-key editor; E2 per-key editor with whole-keyboard default + per-key toggle (docs/history/EFFECTS-PROPOSAL.md)

## Superseded section below
The stack comparison and milestones below were written before these decisions.
Milestones 1 to 4 now mean: CMake skeleton, C++ core + profile store,
`KeyboardBackend` interface + fake + tests, `HidBackend` replaying the verified packets.


## Goal
A native-looking Qt6 GUI for configuring RGB on a Cherry keyboard under
KDE Plasma / Wayland, replacing the Windows-only Cherry Utility and the
terminal-only community tools.

## Prior art (we reuse the protocol knowledge, not the UX)
- cherryrgb-rs (MIT): Rust lib + CLI. Animations, brightness, per-key colours,
  colour profiles from files. Most complete. AUR package `cherryrgb`.
- OpenRGB `CherryKeyboardController` (GPL-2.0): independent implementation
  of the same protocol, lists PID 0x00C4.
- cherrymxboard30s-rgb (C++): older, superseded.

## Risks
1. **PID 0x00C4 is listed as UNTESTED** in cherryrgb-rs. The protocol is
   probably identical, but this is unverified. We must verify before building on it.
2. The protocol is reverse engineered. Wrong packets could misbehave; the
   projects warn about bricking. We only replay known-good packet shapes and
   never touch firmware or bootloader commands.
3. Known quirk: after LED changes some boards spam ghost keycodes
   (kernel HID driver conflict). Upstream works around it with kernel driver
   detach or a UHID service. Needs a decision if it reproduces here.
4. Colours cannot be read back from the keyboard. The app must own and persist
   its state (profiles on disk) as the source of truth.

## Proposed architecture

```
 QML UI (Kirigami / QtQuick Controls, org.kde.desktop style)
        |  Qt properties, signals
 ViewModels (Python, QObject): DeviceModel, ProfileModel, KeymapModel
        |  plain Python API
 Core (no Qt imports): Profile, Effect, Colour, ProfileStore (TOML/JSON)
        |  KeyboardBackend (abstract interface)
 Backends: FakeBackend (tests) | CherryRgbCliBackend | NativeHidBackend
```

Key rule: **the Core and backends never import Qt**, so they are testable
headless and swappable. The backend interface is the main architectural seam.

### Stack options for the architecture decision
| | A. Python + PySide6 + QML (recommended) | B. Rust core + cxx-qt | C. C++ Qt6 + QML |
|---|---|---|---|
| Iteration speed | Fastest | Slow builds, FFI friction | Medium |
| Reuse cherryrgb-rs | Via CLI, or port protocol | Direct crate use | Reimplement or FFI |
| KDE look | QML + Kirigami works | Same | Same, best KDE integration |
| Packaging | Python deps (AUR ok) | Single binary | Single binary |
| Fit for agent workflow | High (small testable modules) | Medium | Medium |

Recommendation: **A**, with the backend behind an interface. Start with
`CherryRgbCliBackend` (wraps the proven CLI), and only write `NativeHidBackend`
once the UI and profile model are stable and we know the exact surface we need.
This keeps early milestones low-risk and shippable.

## Milestones (each is a small, reviewable deliverable)

| # | Deliverable | Done when |
|---|---|---|
| 0 | **Hardware spike** (no app code): install cherryrgb, add udev rule, set a static colour on the 00c4 | Colour changes, no ghost keys; findings in `docs/spike-0.md` |
| 1 | Repo skeleton: pyproject, ruff, pytest, CI-less local `make check` | `make check` passes on empty app |
| 2 | Core domain model + ProfileStore with tests | Round-trips profiles; no Qt, no hardware |
| 3 | Backend interface + FakeBackend + contract tests | Same contract tests can run against any backend |
| 4 | CherryRgbCliBackend | Contract tests pass against the real keyboard (opt-in marker) |
| 5 | Minimal window: pick effect, colour, brightness, speed; Apply | Works on Wayland, follows Breeze theme |
| 6 | Per-key colour editor (keyboard layout view, click and drag paint) | Layout for 2.0S ISO/US from key index map |
| 7 | Profiles: save, load, switch, tray icon, restore on login | Survives reboot via user systemd unit |
| 8 | Polish: Kirigami, dark/light, i18n hooks, desktop file, icon | |
| 9 | Optional: NativeHidBackend, per-app profile switching (KWin script/D-Bus) | |

## Agent workflow
- **You own architecture.** Agents never change the layering, the backend
  interface or dependencies without an approved proposal note.
- **One milestone = one branch = one PR-sized diff** (target under ~400 changed lines).
- **Agent loop per milestone:** (1) agent restates the contract and acceptance
  criteria, (2) you approve, (3) agent implements with tests first, (4) agent
  reports what it ran and what it did not, (5) you review the diff, (6) merge.
- **Subagents** are used for bounded, parallel work with an explicit contract:
  inputs, outputs, files they may touch, and a test that proves it. Examples:
  protocol research from upstream sources (read-only, produces notes),
  keyboard layout key-index map, test fixtures. A subagent never touches the
  hardware or edits files outside its listed scope.
- **Hardware safety:** only the main session sends packets to the real
  keyboard, only through the backend interface, and only with your go-ahead.
- Conventional commits, no force pushes, `main` stays green.

## Decisions needed from you
1. Stack: A (recommended), B or C?
2. Backend strategy: CLI wrapper first (recommended) or native HID from the start?
3. Scope for v1: effects and global colour only, or per-key colours as well?
4. Name and licence (MIT matches upstream; GPL-2.0 if we port from OpenRGB).
5. OK to run Milestone 0, which needs `sudo` for the udev rule and an AUR install?

## Code review round 1 (2026-12-18)
Reviewers: Sonnet 5.5, DeepSeek V4.1 Flash, Qwen (local). Fable 5.2 was unavailable (needs usage credits).
See docs/reviews/ for findings, verdicts and what changed.

## Open items on hold
- Upstream compatibility report: POSTED as skraus-dev/cherryrgb-rs#74 (docs/upstream-report/).
