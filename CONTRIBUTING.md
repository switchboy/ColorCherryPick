# Contributing

## Build and test
```
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```
Qt 6.5+ with Core, Gui, Network, Qml, Quick, QuickControls2 and Test; CMake 3.21+; a C++17 compiler. `qqc2-desktop-style`
gives the native KDE look. `ctest` never touches a keyboard. To try the UI without one, or to take screenshots, use the test harness
(`build/tests/ccp-ui-harness --fake-backend --no-state`, see its `--help`); the shipped program has no test flags.

## Ground rules (they exist to keep a keyboard safe)
- Tests first. A fix comes with a test that fails without it.
- Only send packets that `core/Protocol` builds and that have been recorded from the vendor tool or verified on hardware.
  No firmware, bootloader or "let's see what this byte does" packets in the repository. Probe unknown bytes on your own
  keyboard, outside the project, and report what you saw.
- Lighting is written once per Apply, never at animation rate (the keyboard stores what it is sent).
- Never log or display the contents of reports you did not ask for: the hidraw node also carries key events.
- No new runtime dependency beyond Qt6. `core/` and `backend/` stay free of Qt.
- Only data that is yours or MIT compatible: no vendor installer files, no tables copied from GPL projects, no product
  photos as layout sources.

## Reporting a keyboard
Open an issue with the "Keyboard report" template. Include the model name, `lsusb -d 046a:`, what the app's footer says
about it, and what you saw. To add a model yourself see [docs/ADDING-A-MODEL.md](docs/ADDING-A-MODEL.md).

## Reviews
Past review rounds and what was done about each finding are in [docs/reviews/](docs/reviews/). Critical readers are welcome.
