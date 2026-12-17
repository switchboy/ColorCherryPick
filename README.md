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

## Install
```
make                      # configure + build (Release)
make test
sudo make install         # PREFIX=/usr/local by default; PREFIX=/usr for a system install
sudo make uninstall
make install DESTDIR=/tmp/stage PREFIX=/usr   # staged install for packaging
```
`make install` does not build (so `sudo` never compiles anything): run `make` first.
It records where it installed, and `make uninstall` removes from that same place; a different
`DESTDIR` is refused.

This installs the binary, desktop entry, icon, licence and the udev rule.

## Keyboard access
`make install` installs the udev rule (`<prefix>/lib/udev/rules.d/70-cherry-rgb.rules`).
Afterwards run `sudo udevadm control --reload` and replug the keyboard once.
When running from the build tree, copy the rule to `/etc/udev/rules.d/` yourself.

## Privacy
The app talks to the keyboard through one hidraw node (interface 1, the vendor control interface)
and only ever looks at reports on its own channel (report id 0x04). Reports of other kinds that
arrive on that node (media keys and similar) are skipped without being inspected, stored or logged,
and error messages never contain their contents.

The udev rule gives your session access to that one interface of one model (046a:00c4). It does not
open the interface that carries your keystrokes (interface 0) and it grants no raw USB access.
Interface 1 itself also carries a few keyboard-related reports, so any program of your session
could read them once the rule is installed. Add further models to the rule only after verifying them.

## Licence
MIT

## Hardware tests
`ctest` never touches your keyboard. To run the contract against the real device
(changes its lighting, ends on `CCP_RESTORE_COLOR`, default `#00ff00`):

```
CCP_HARDWARE_TESTS=1 ctest --test-dir build -R hardware --output-on-failure
```
