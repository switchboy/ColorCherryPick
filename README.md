# ColorCherryPick

A Qt6 GUI for configuring RGB lighting on Cherry keyboards under Linux, built to
look at home on KDE Plasma (Wayland). Follows your Breeze theme, light and dark.

Status: early development. Planning in [docs/PROPOSAL.md](docs/PROPOSAL.md),
protocol notes in [docs/spike-0.md](docs/spike-0.md).

## Build
Requires Qt 6.5+ (Core, Quick, QuickControls2, Test), CMake 3.21+, a C++17 compiler.
For the native KDE look install `qqc2-desktop-style` (falls back to Fusion).

```
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
./build/app/colorcherrypick                  # real keyboard
./build/app/colorcherrypick --fake-backend   # no hardware, UI only
```

## Keyboard access
Install `packaging/udev/70-cherry-rgb.rules` into `/etc/udev/rules.d/`, reload udev
and replug the keyboard.

## Licence
MIT

## Hardware tests
`ctest` never touches your keyboard. To run the contract against the real device
(changes its lighting, ends on `CCP_RESTORE_COLOR`, default `#00ff00`):

```
CCP_HARDWARE_TESTS=1 ctest --test-dir build -R hardware --output-on-failure
```
