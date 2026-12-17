# Thin convenience wrapper around CMake.
#   make                 configure + build
#   make test            run the test suite
#   sudo make install    install to PREFIX (default /usr/local)
#   make install DESTDIR=/tmp/stage PREFIX=/usr   stage for packaging
#   make uninstall       remove what `make install` installed
#   make clean

PREFIX     ?= /usr/local
BUILD_DIR  ?= build
BUILD_TYPE ?= Release
GENERATOR  ?= $(shell command -v ninja >/dev/null 2>&1 && echo Ninja || echo "Unix Makefiles")

.PHONY: all configure build test install uninstall clean

all: build

configure:
	cmake -S . -B $(BUILD_DIR) -G "$(GENERATOR)" \
		-DCMAKE_BUILD_TYPE=$(BUILD_TYPE) -DCMAKE_INSTALL_PREFIX=$(PREFIX)

build: configure
	cmake --build $(BUILD_DIR)

test: build
	ctest --test-dir $(BUILD_DIR) --output-on-failure

install: build
	cmake --install $(BUILD_DIR) --prefix $(PREFIX)
	@echo
	@echo "Installed. To give your user access to the keyboard, reload udev and replug it:"
	@echo "  sudo udevadm control --reload   (then unplug and replug the keyboard)"

# Removes the files recorded by the most recent `make install` (the manifest is
# overwritten by every install). Honours DESTDIR, which the manifest does not store.
uninstall:
	@test -f $(BUILD_DIR)/install_manifest.txt || { echo "No install manifest; nothing to uninstall"; exit 1; }
	sed 's|^|$(DESTDIR)|' $(BUILD_DIR)/install_manifest.txt | xargs -d '\n' rm -fv

clean:
	rm -rf $(BUILD_DIR)
