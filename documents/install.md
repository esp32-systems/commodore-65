# Installing

How to set up the board, and build the emulator and put it on the board. `gettingstarted.md` is how to use it once it is there.

These instructions are for Linux. (The PC emulator can be built on Windows too, with MSYS2.)

## What you need

**Hardware**

- An **Olimex ESP32-P4-PC**. This was written for revision D, with a v1.3 chip.
- An **HDMI monitor** (it is sent 1280 x 720), and its cable.
- A **USB keyboard**. A USB gamepad or two, and a USB mouse, can be added.
- A **microSD card**, formatted FAT32 (most cards come that way). Any size works; the emulator uses very little.
- A **USB-C data cable**, from the PC to the board. It powers the board, carries the program to it, and is the link `control.py` uses. A charge only cable (some that come with phones and power banks are) powers the board, but the PC won't see it.
- Headphones or a speaker, for the 3.5mm jack, if you want sound. It is mono.

**Software**

- **PlatformIO**, which must already be installed (`pio --version` should work). It downloads the ESP32-P4 tools (ESP-IDF 5.5, through pioarduino's espressif32 platform) itself the first time the board version is built. That takes a while, and a few GB of disk (about 3.4GB here).
- **make**, **Python 3**, **git**.
- For the emulator on the PC : **CMake**, a C compiler (gcc), and **SDL3** (its development files).
- For the demos : **64tass**, the 6502 family assembler.
- For `control.py` with the board : **pyserial** (`pip install pyserial`).
- **picocom**, for `make serial`, which shows the board's log.

On Debian or Ubuntu, most of these are :

```
sudo apt install build-essential cmake git python3 python3-serial picocom 64tass libsdl3-dev
```

(If your distribution has no SDL3 package yet, build SDL3 from https://github.com/libsdl-org/SDL and install it.)

## Linux : permission for the board's USB port

The board's USB-C socket is the ESP32-P4's own USB Serial/JTAG (USB ID 303a:1001). It appears as `/dev/ttyACM0` (or ACM1, ... if there are others). Two things are needed so that you can use it without being root.

**1. A udev rule.** It lets anyone use the port. It also tells ModemManager, which some distributions run, to leave the port alone : otherwise it probes it for a modem when the board is plugged in, which can get in the way of uploading. Create `/etc/udev/rules.d/99-esp32p4.rules` containing :

```
# Espressif ESP32-P4 USB Serial/JTAG (the Olimex ESP32-P4-PC's USB-C socket)
SUBSYSTEM=="tty", ATTRS{idVendor}=="303a", ATTRS{idProduct}=="1001", MODE="0666", ENV{ID_MM_DEVICE_IGNORE}="1"
SUBSYSTEM=="usb", ATTRS{idVendor}=="303a", ATTRS{idProduct}=="1001", MODE="0666"
```

The first line is the serial port, for uploading, the log and `control.py`. The second is the USB device itself, which the JTAG debugger (OpenOCD) needs; it isn't needed otherwise, but does no harm.

Then make udev read it, and unplug and plug the board in again :

```
sudo udevadm control --reload-rules
sudo udevadm trigger
```

**2. The dialout group.** Serial ports belong to it. Add yourself, then log out and in again :

```
sudo usermod -aG dialout $USER
```

To check : with the board plugged in, `lsusb` shows `303a:1001 Espressif USB JTAG/serial debug unit`, and `ls -l /dev/ttyACM0` shows `crw-rw-rw-`.

PlatformIO's own udev rules (`99-platformio-udev.rules`, from its documentation) also cover Espressif's boards, if you have installed them already.

## Getting the source

```
git clone <the repository> c65-emulator
cd c65-emulator/source
```

The C65's ROM is in `documents/c65-system.rom`. It is built into the emulator, so nothing else is needed.

## Setting up the board

1. **The SD card.** Copy `source/runtime/storage/default.d81` (the demo disk) to the top directory of the card, on the PC, and put the card in the board's microSD socket. Without it, the C65 starts with no disk.
2. **The monitor**, to the HDMI socket.
3. **The keyboard** (and gamepads, mouse) to the USB-A sockets.
4. **Sound**, to the 3.5mm jack.
5. **The USB-C data cable**, to the PC, last : this powers the board.

## Building and installing

In `source/apps/c65` :

```
make upload
```

This builds the emulator for the board (the first time, PlatformIO fetches its tools first), writes it to the board's flash over the USB-C data cable, and restarts the board. The board resets itself into its boot loader, so no buttons need pressing. After a second or two, the C65 starts on the monitor.

Other things `make` does there :

| Command | Does |
| --- | --- |
| `make compile` | Build it for the board, without writing it |
| `make upload` | Build it, and write it to the board |
| `make serial` | Show the board's log (Ctrl+A Ctrl+X leaves). Every 5 seconds it says how busy the emulator is. |
| `make all` | Upload, then show the log |
| `make run` | Build and run it on the PC instead |
| `make clean` | Remove the build |

If the board is not on `/dev/ttyACM0`, change `SERIAL_PORT` in `source/environment/common.linux.make`.

The emulator stays in the board's flash : from then on, the board starts the C65 whenever it is powered, from any USB-C supply.

## The PC version

In `source/apps/c65` :

```
make run
```

builds it and runs it in a window. Its "SD card" is the directory `source/runtime/storage`. `gettingstarted.md` has its options.

## The demos

Each demo has its own directory in `source/demos`, with its own Makefile. In `source/demos` :

```
make            # build them all, and build/default.d81 (them, and the START menu)
make runtime    # put it in source/runtime/storage, for the PC version
make board      # copy it to the board's SD card, over the USB-C cable (control.py)
```

In a demo's directory (`source/demos/keyboard`, say) :

```
make            # build just that one, into build/keyboard.prg
make runtime    # load it into the PC version (started with -control) and run it
make board      # load it into the board and run it
```

`helloworld` is the simplest : a program that prints with the Kernal and goes back to BASIC, as a base for your own. `make board` needs the emulator running on the board. Alternatively, copy `build/default.d81` to the SD card on the PC.

## If something goes wrong

- **`make upload` can't find or open the port** : check that the cable carries data (`lsusb` shows the board), then the udev rule and the dialout group (above), and that nothing else has the port open (`make serial`, `control.py`, or a terminal program).
- **Nothing on the monitor** : the log (`make serial`) says what happened at start up. The monitor must take 1280 x 720 at 60Hz.
- **"Can't open disk default.d81"** in the log : the SD card isn't in, isn't FAT formatted, or hasn't `default.d81` in its top directory.
- **The keyboard does nothing** : it must be on one of the USB-A sockets, not the USB-C.
