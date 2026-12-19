# Architecture

ColorCherryPick sets the RGB lighting of Cherry keyboards through the Linux `hidraw` interface. This page describes how
the code is organised, where each safety rule is enforced, and which parts are deliberately simple. For what has and has
not been checked on real hardware see [HARDWARE-NOTES.md](HARDWARE-NOTES.md).

## Layers
```
core/      no Qt, no I/O      protocol, key table, layout and colour maths, the model table
backend/   no Qt              KeyboardBackend interface, HidrawBackend (the kernel's hidraw node)
app/       Qt + QML           controller (worker thread), editors, preview, state, model files, the QML window
tools/                        ccp-gen-udev-rule: prints the udev rule from the model table
tests/                        the tests, plus tests/support (FakeBackend) and tests/harness (ccp-ui-harness: the window with a fake keyboard)
```
Dependencies point one way: `app` -> `backend` -> `core`. Tests link the layer they test (`tests/`).

### core/
- `Protocol`: the packet layouts (64-byte reports, checksum). Every packet the app can send is built here, from typed
  arguments. There is no function that sends caller-supplied bytes.
- `KeyTable`: the read-only queries that ask the keyboard for its own key table, and the parsing of the answers.
- `Layout`, `PerKeyColors`, `Gradient`, `PreviewLayout`, `PreviewAnimation`: which keys the keyboard has, how a picture
  becomes a 126-slot frame, gradient and preview maths. Pure functions of their inputs.
- `Models`: the table of known keyboards (status, protocol), the user's model files layered on top (sealed after
  startup), and the udev rule generator.

### backend/
- `KeyboardBackend`: a small blocking interface (`open`, `close`, `applyEffect`, `applyFrame`, `readKeyTable`, `device`). A backend
  never closes itself: after any failed call the caller closes it and opens again (the worker does).
- `HidrawBackend` (three files: opening, one packet and its echo, whole sequences): finds the node (vendor page 0xFF1C, a report id 4 of 8 bits x 63 as Output and Input), can list every
  keyboard and open the one the user chose (identified by its physical USB port), checks the opened fd is still that device, writes a
  packet and waits for its echo, skipping reports of other ids without looking at them.
- Not here: the in-memory `FakeBackend` lives in `tests/support`. The shipped program contains no fake keyboard and takes no test
  flags (`--help` and `--version` only); the UI harness (`tests/harness`) has the flags and is not installed.

### app/
- `KeyboardController`: owns one worker thread. The backend lives and dies on that thread; the GUI thread talks to it
  through queued signals that carry copyable values. At most one request is in flight and the newest waiting one replaces
  older ones. A 30 s poll re-opens the node to notice unplug and replug.
- Editors (`PerKeyEditor`, `GradientEditor`) and `PreviewAnimator` hold what the QML window shows; nothing is sent from them.
- `StateStore` remembers what was last applied (the keyboard cannot be read back). `ModelFiles` and `ConfirmedModels` read
  small JSON files. `SingleInstance` keeps a second window from opening.

## One Apply, end to end
1. The user presses Apply. QML calls `applyEffect` or `applyPerKey` on the controller.
2. The controller queues one request for the worker.
3. The worker opens the device, learns its product id, reads the key table once per connection (read-only) and builds the
   layout from it.
4. The model gate runs (below). If it passes, the backend sends the packets, each confirmed by its echo.
5. The controller reports the result; on success the state store records it.

## Safety rules and where they are enforced
| Rule | Enforced in | Tested by |
|---|---|---|
| Only known packet shapes are sent; no firmware or bootloader commands | all packets come from `core/Protocol` builders; `customLedChunk` refuses an out of range chunk; `Mode::Custom` is refused by `applyEffect` | `tst_protocol`, `tst_hidraw_backend` (`sendsExactly...`) |
| Lighting is written once per Apply, never streamed | no timer writes; frames only through `applyPerKey` | `tst_keyboard_controller` |
| A model is written to only if the app supports it; boards in service mode, unlisted devices and devices that cannot be identified never are | `BackendWorker::refuse()` + `writeBlockReason()`, in the worker, from the product id of the device that is really open | `tst_models`, `tst_keyboard_controller` |
| Per-key pictures on a model this app has not been verified on need a one-time yes | the worker holds the picture back (`needsConfirmation`); the controller asks | `tst_keyboard_controller` |
| A per-key picture needs the keyboard's own slots (except the 00c4, whose slots were confirmed by eye) | the worker refuses when the key table could not be read | `tst_keyboard_controller` |
| Reports of other kinds on the node are never inspected or logged | `HidrawBackend::readOwnReport` skips them unread; error messages carry only header bytes of our own channel | `tst_hidraw_backend` |
| A picture that fails half way never stays on the keyboard as a mix | `HidrawBackend` reports `ErrorCode::PartialFrame`; the worker writes the picture again up to three times (through the model gate every time), then switches the lights off with a static, black, brightness-off effect and reports it. Simulated tests only. | `tst_keyboard_controller`, `tst_hidraw_backend` |
| A bit flipped in a key table read does not misplace keys | the reply checksum covers only the header, so for a known model (the 00c4) a table that does not match the confirmed slot map, and any failed first read, is read again: up to three reads, the first table that comes up twice is taken as the truth, three different answers mean "unreadable". Unknown models are read once. | `tst_keyboard_controller`, `tst_key_table` |
| With several keyboards, writes go to the one the user chose and never to another | `selectDevice(port)`: a chosen keyboard that is not connected makes `open()` fail; nothing falls back to another one. Selection lasts for the session. | `tst_hid_discovery`, `tst_fake_backend`, `tst_keyboard_controller` |
| The keyboard's answer to every packet must equal the packet; looser checking is the user's explicit, risky choice | strict by default (`HidrawBackend::echoMatches`); after an unexpected answer the UI offers "Loose checking", asks first, and then accepts any full report with the right command byte. Session only, one model only, visible in the footer. Key table replies are always strict. | `tst_hidraw_backend`, `tst_keyboard_controller`, `tst_ui_colours` |
| A report for an issue holds nothing personal | `KeyboardController::issueReport`: the model, status, what was tried, what went wrong, the USB lines `lsusb -d 046a:` would show (read from sysfs by `backend/UsbInfo`, no program is run, serial numbers never read), how the key table was read, the system version and the udev rule path; no report contents, no paths from the home folder, no names. A test keeps it in step with `.github/ISSUE_TEMPLATE/keyboard-report.md`. | `tst_keyboard_controller`, `tst_ui_colours` |
| The opened node is the device that was discovered | `HIDIOCGRAWINFO` check after `open()` | `tst_hid_discovery` |
| User files (model files, saved state, confirmations) are untrusted | size caps, strict parsing, no field can carry a packet or claim "verified" | `tst_model_files`, `tst_state_store`, `tst_confirmed_models` |
| The model table is not changed while the worker thread reads it | sealed after startup (`freezeModels`) | `tst_models` |

## Known simplifications
- The model table is global data (plus a custom layer loaded once at startup), not an injected object.
- The control interface is assumed to be interface 1 for every model; the udev rule says so.
- The preview is an approximation of the firmware effects, not a reproduction.
- Painting keys and moving gradient markers need a mouse; keyboard alternatives are not done yet.
