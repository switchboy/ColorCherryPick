# ColorCherryPick

A Qt6 GUI for configuring RGB lighting on Cherry keyboards under GNU/Linux. It needs the kernel's `hidraw` interface, udev
and Qt 6, and runs on any GNU/Linux desktop that has those; it does not need KDE. It follows the Breeze theme (light and dark)
when `qqc2-desktop-style` is installed and otherwise uses Qt's Fusion style. It was developed and tested on KDE Plasma
(Wayland); other desktops are expected to work but have not been tried.

Status: early development, verified on one keyboard (see [docs/HARDWARE-NOTES.md](docs/HARDWARE-NOTES.md)).
How it is built: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). Protocol findings: [docs/spike-0.md](docs/spike-0.md).
Design history: [docs/history/](docs/history/). Contributing: [CONTRIBUTING.md](CONTRIBUTING.md).

## Screenshots
<p>The window has three modes. <b>Whole keyboard</b> picks one of the keyboard's own effects, with a live preview:</p>
<img src="docs/images/whole-keyboard.png" alt="The Whole keyboard tab with the Wave effect: a colour picker, effect, rainbow switch, speed and brightness" width="720">

<p><b>Per key</b> paints single keys. Here a "game mode" picture: blue everywhere, W A S D and the arrow keys red:</p>
<img src="docs/images/per-key.png" alt="The Per key tab with a blue keyboard and W A S D and the arrow keys painted red" width="720">

<p><b>Gradient</b> spreads up to six colours across the keyboard at any angle. It follows the system theme, light as well as dark:</p>
<img src="docs/images/gradient.png" alt="The Gradient tab in the dark theme: a red to blue gradient across the keyboard" width="720">
<img src="docs/images/gradient-light.png" alt="The Gradient tab in the light theme" width="720">

<sub>The screenshots were taken with a simulated keyboard (the window is the same as with a real one).</sub>

## Build
Requires Qt 6.5+ (Core, Gui, Network, Qml, Quick, QuickControls2, Test), CMake 3.21+, a C++17 compiler.
For the native KDE look install `qqc2-desktop-style` (falls back to Fusion).

```
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
./build/app/colorcherrypick                  # real keyboard
./build/tests/ccp-ui-harness --fake-backend   # no hardware, UI only (a development tool, not installed)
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

### Arch Linux
There is a PKGBUILD in [packaging/arch](packaging/arch) (`colorcherrypick-git`, built from the latest commit):
```
git clone https://github.com/switchboy/ColorCherryPick.git
cd ColorCherryPick/packaging/arch && makepkg -si
```
Then replug your keyboard once, for the udev rule.

## Keyboard access
`make install` installs the udev rule (`<prefix>/lib/udev/rules.d/70-cherry-rgb.rules`).
Afterwards run `sudo udevadm control --reload` and replug the keyboard once.
When running from the build tree, copy the rule to `/etc/udev/rules.d/` yourself.

## Supported keyboards
The model list comes from [cherryrgb-rs](https://github.com/skraus-dev/cherryrgb-rs) (MIT, see THIRD_PARTY_NOTICES.md).
- **Verified** (the label in the app): the CHERRY MX BOARD 2.0S FL RGB, the author's keyboard, the only one this app has been
  run on. Also labelled so: the boards cherryrgb-rs lists as tested (MX BOARD 3.0S FL RGB, G80 3000 TKL RGB, G80 3000N
  TKL/FL RGB, MX BOARD 10.0N FL RGB). This app has not run on those; the label only repeats upstream's.
- **Not verified:** the other RGB boards of the list (for example MX BOARD 8.0 TKL RGB). They use the same protocol and are
  allowed, with a notice in the app and a one-time question before the first per-key picture. If yours works (or does not), please say so.
- **Not implemented yet:** the legacy MX BOARD 6.0 RGB speaks a different, streaming protocol. Nobody has implemented it here;
  contributions are welcome (see docs/ADDING-A-MODEL.md).
- **Unsupported:** boards without RGB backlight, mice, and any board in service/bootloader mode (the app never writes to those).
The udev rule is generated from the table (`make udev-rule`); the app shows which model it found and its status.

## More than one keyboard
If several supported Cherry keyboards are connected, a drop-down in the footer lets you choose which one the app controls
(two of the same model are told apart by their USB port). The choice lasts for the session. A keyboard you chose that is
unplugged is never replaced by another one: nothing is written until it is back.

## One window, no tray
Starting the app a second time brings the open window forward instead of opening another one (they would both write to the
keyboard). There is deliberately no tray icon: the keyboard keeps its lighting, so the app only needs to run while you change it.

## Privacy
The app talks to the keyboard through one hidraw node (interface 1, the vendor control interface)
and only ever looks at reports on its own channel (report id 0x04). Reports of other kinds that
arrive on that node (media keys and similar) are skipped without being inspected, stored or logged,
and error messages never contain their contents.

The udev rule (`packaging/udev/70-cherry-rgb.rules`, generated from the model table by `make udev-rule`) gives
your session access to interface 1 of the supported models only: the one this app has been verified on (046a:00c4)
and the other RGB boards of the table that are still "not verified" (13 product ids in all). It does not
open the interface that carries your keystrokes (interface 0), it grants no raw USB access, and it excludes boards
without RGB, the legacy streaming board, mice and boards in service mode. Interface 1 itself also carries a few
keyboard-related reports, so any program of your session could read them once the rule is installed. If you
only own the 00c4, you can trim the product-id list in the installed rule to `00c4`.

## Licence
MIT

## Hardware tests
`ctest` never touches your keyboard. To run the contract against the real device
(changes its lighting, ends on `CCP_RESTORE_COLOR`, default `#00ff00`):

```
CCP_HARDWARE_TESTS=1 ctest --test-dir build -R hardware --output-on-failure
```
