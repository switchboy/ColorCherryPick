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

.PHONY: all configure build test install uninstall clean udev-rule

all: build

configure:
	cmake -S . -B $(BUILD_DIR) -G "$(GENERATOR)" \
		-DCMAKE_BUILD_TYPE=$(BUILD_TYPE) -DCMAKE_INSTALL_PREFIX=$(PREFIX)

build: configure
	cmake --build $(BUILD_DIR)

test: build
	ctest --test-dir $(BUILD_DIR) --output-on-failure

# Installing never builds: `sudo make install` would otherwise compile as root and leave
# root-owned files in the build tree. Run `make` first, then `sudo make install`.
# The destination is recorded so `make uninstall` removes from the same place.
install:
	@test -f $(BUILD_DIR)/CMakeCache.txt || { echo "Nothing built yet. Run 'make' first, then 'sudo make install'."; exit 1; }
	cmake --install $(BUILD_DIR) --prefix $(PREFIX)
	@printf '%s\n' '$(DESTDIR)' > $(BUILD_DIR)/install_destdir.txt
	@echo
	@echo "Installed. To give your user access to the keyboard, reload udev and replug it:"
	@echo "  sudo udevadm control --reload   (then unplug and replug the keyboard)"

# Removes the files of the most recent `make install` (the manifest is overwritten by every
# install), from the DESTDIR that install used. Passing a different DESTDIR is refused: the
# manifest lists plain paths, so guessing wrong could delete files of a real installation.
uninstall:
	@test -f $(BUILD_DIR)/install_manifest.txt -a -f $(BUILD_DIR)/install_destdir.txt || { echo "No record of an install in $(BUILD_DIR); nothing to uninstall"; exit 1; }
	@dest="$$(cat $(BUILD_DIR)/install_destdir.txt)"; \
	if [ -n "$(DESTDIR)" ] && [ "$(DESTDIR)" != "$$dest" ]; then \
		echo "The last install used DESTDIR='$$dest', not '$(DESTDIR)'. Refusing."; exit 1; fi; \
	echo "Removing from '$${dest:-/}':"; \
	while IFS= read -r f || [ -n "$$f" ]; do rm -fv -- "$$dest$$f"; done < $(BUILD_DIR)/install_manifest.txt

# Regenerates the udev rule from the model table (core/Models.cpp). A test fails if the file is out of date.
udev-rule: build
	$(BUILD_DIR)/tools/ccp-gen-udev-rule > packaging/udev/70-cherry-rgb.rules

clean:
	rm -rf $(BUILD_DIR)
