# The rest

From `commodore-128`, unchanged or nearly : `cpu6502`, `via`, `display`, `keyboard`, `hid`, `usb`, `storage`, `sound`, `network`, `roms` and `common`. `source/runtime` is what stands in for the board on the PC, with SDL3.

- What all the emulators share (the display, USB, storage, network and so on) is a submodule, `source/shared`, from https://github.com/esp32-systems/components. Clone with `--recurse-submodules`, or the build fetches it. A part in `source/components` is used before one that is there.
- `source/c65/main.c` has the options and the main loop, `input.c` the special keys, joysticks and mouse, `menu.c` the menu, and `settings.c` what is kept.
- `control` answers `scripts/control.py`, by USB or by TCP. Its commands are in the heading of `control.c`.
- `cpu65c02` is only here for its tests.
- A new library file goes in both `source/components/CMakeLists.txt` and `source/runtime/CMakeLists.txt`.
