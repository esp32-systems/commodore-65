# The Hardware, and How the Library Uses It

The emulator runs on an Olimex ESP32-P4-PC (Rev D). This document describes the parts of the board the library uses, how each is set up, and why. The board's manual is https://github.com/OLIMEX/ESP32-P4-PC/blob/main/DOCUMENTS/ESP32-P4-PC-user-manual.pdf ; the schematic, BOM and Olimex's demo code are on GitHub (https://github.com/OLIMEX/ESP32-P4-PC), where the pin assignments below come from (SOFTWARE/ESP-IDF/p4_board_demo).

## The Board

| | |
| --- | --- |
| Processor | Espressif ESP32-P4NRW32 : two RISC-V cores, and a low power core. |
| Revision | v1.3. Chips before revision 3 run at up to 360MHz (esptool reports 400MHz, the later chips' speed). |
| Memory | 768K of on chip SRAM (about 570K free to the application), 32MB of PSRAM (hex mode, 200MHz), 16MB of flash. |
| Display | HDMI, through a Lontium LT8912B MIPI DSI to HDMI bridge. Video only. |
| USB | Four USB-A sockets, on an FE1.1s hub. The USB-C socket is the chip's USB Serial/JTAG, for uploading and the log. |
| Storage | A microSD socket, 4 bit SDMMC (or a USB key on the hub). |
| Audio | An ES8311 codec (mono), to a 3.5mm jack. |
| UEXT | A 10 pin connector : 3.3V, ground, UART0, I2C, SPI. Its UART is the C65's. |
| Other | 100Mb Ethernet (IP101 PHY), MIPI CSI and DSI connectors, GPIO header. Not used. |

## Building and Uploading

The board is programmed with ESP-IDF, through PlatformIO (source/environment/board, see board.make).

- The platform is pioarduino's espressif32 release 55.03.313, the last on ESP-IDF 5.5 (5.5.6). That is the ESP-IDF Olimex's demos are tested with ; 6.x changed several of the APIs used.
- The board is PlatformIO's generic esp32-p4 (before revision 3) at 360MHz. sdkconfig.defaults sets CONFIG_ESP32P4_SELECTS_REV_LESS_V3 ; a build for revision 3 does not start on this chip.
- Uploading is over the USB-C socket (/dev/ttyACM0), which resets the board into its boot loader itself : no buttons are needed. The user needs to be in the dialout group to open it.
- The application runs in ESP-IDF's main task, on core 0. It never gives the idle tasks time, so the task watchdog does not watch them.

## The Log and the Serial Link

The log (LOG(), printf) and COMSerialRead() / COMSerialWrite() use the USB Serial/JTAG on the USB-C socket. It is USB, so the baud rate a terminal sets (make serial uses 115200) does not matter. Its driver is installed at start, so that bytes can be read without waiting, with a 16K receive buffer and an 8K send buffer (for control.py's commands). COMSerialWriteBlock() sends in pieces of 1K : the driver won't take more than its buffer holds in one go. COMSetLogging(false) stops the log, ESP-IDF's own included (esp_log_set_vprintf()), while control.py uses the link.

## I2C

The LT8912B and the ES8311 are on one I2C bus : SDA GPIO7, SCL GPIO8, with the chip's pull ups. The common part makes it (I2C port 1) the first time anything wants it (COMGetI2CBus()), so that the display and the sound can share it.

## The Display

| | |
| --- | --- |
| Output | 1280 x 720, 60Hz, RGB888 : the timing in Olimex's demo (an exact 80MHz pixel clock, 1800 x 741 total). |
| DSI | 2 lanes at 1500Mbps. The DSI PHY is powered from the chip's LDO channel 3, at 2.5V. |
| Bridge | The LT8912B, set up over I2C at its three addresses (main, CEC/DSI and AVI). |
| Frame buffer | One, in PSRAM : 720 lines of 3840 bytes, blue green red. |

- The LT8912B driver (display/src/lt8912b.c, display/include/esp_lcd_lt8912b.h) is Espressif's, from esp-bsp, as Olimex's demo has it (with their 1280 x 720 timing). It is Apache 2.0 licensed (display/LICENSE.lt8912b).
- The DSI's DPI controller reads the frame buffer by DMA, continually, so there is no tearing control. The CPU writes it through the data cache, so whatever is drawn must be written back (DSPFlush()) before it shows.
- The frame buffer is read 60 times a second : about 166MB/s of the PSRAM's bandwidth, which the CPU shares.

## USB

| | |
| --- | --- |
| Port | The P4's high speed (480Mbps) USB OTG controller and its UTMI PHY, as a host. |
| Hub | FE1.1s, a high speed hub with one transaction translator, on the high speed port. Its reset is GPIO21, active low. |
| Stack | TinyUSB (downloaded when building, at a fixed commit, into build/tinyusb-<commit>). |

Keyboards, mice and gamepads are low or full speed devices. Behind a high speed hub, the host talks to them with split transactions through the hub's transaction translator.

- ESP-IDF's own USB host cannot do this. ESP-IDF 5.5's hub driver turns away any low or full speed device behind a high speed hub ("transaction translator (TT) is not supported"). Espressif's newer esp-usb component can run the high speed port at full speed only (fsls_only), but it does not get as far as reading a low speed device's descriptor through the hub then, and its own documentation says a low speed device will not work through a full speed hub.
- TinyUSB's DWC2 host driver does split transactions, so it is used instead. It is also what the RP2350 version uses, so the HID code (usb/src/hid_handler.c) is the same.
- ESP-IDF still sets up the PHY (usb_new_phy(), in its usb component).
- TinyUSB runs in its own task, on core 1, with its interrupt there too. Its callbacks queue the reports, and COMUpdate() dispatches them in the application's task, so the keyboard and hid parts are not called from two tasks at once.

## Audio

| | |
| --- | --- |
| Codec | Everest ES8311, set up over the shared I2C bus (esp_codec_dev, the version Olimex's demo uses). |
| Output | The 3.5mm jack, driven by the codec directly : there is no amplifier. Mono : the ES8311 has one DAC. |
| Samples | 48kHz, 16 bit, over I2S 0, the P4 the master, with MCLK at 256 times the sample rate. |

| Signal | GPIO |
| --- | --- |
| I2C | 7 (SDA), 8 (SCL) : the shared bus |
| I2S MCLK | 13 |
| I2S BCLK (SCLK) | 12 |
| I2S WS (LRCK) | 10 |
| I2S data to the codec (its DSDIN) | 9 |
| I2S data from the codec (its ASDOUT) | 11 : not used |
| Codec power (CODEC_PWR_DIS#) | 6 : high to power it |

- A task on core 1 asks the sound source (SNDSetSource()) for 256 samples at a time, adds the beep and any sample playing, mixes left and right (the codec is mono), and writes them to the I2S DMA, which waits while its buffers are full : so the source is called at the sample rate.
- The data pins are named from the codec's side in the schematic. Olimex's demo configuration names them from the P4's side, the other way round, but its code uses Espressif's (correct) pins.

## Storage

Files are on the microSD card, or on a USB key on the hub if USESDCARD (common_module.h) is 0. Either is FatFs drive 0, the default drive, and the storage part's file layer (from the RP2350 version) uses FatFs directly. ESP-IDF's FatFs has no current directory of its own (FF_FS_RPATH is 0), so the file layer keeps it (changedir.c). Long file names are on (CONFIG_FATFS_LFN_HEAP).

### MicroSD (the default)

Native 4 bit SDMMC (slot 0, which has its own pins), at 20MHz. The card's power is switched by GPIO45 (on when low), and its I/O is powered by the chip's LDO channel 4. ESP-IDF mounts it (esp_vfs_fat_sdmmc_mount), trying three times as Olimex's demo does ; it is also at /sd for the C library's file functions, which are not used. About 3MB/s writing, 7MB/s reading.

| Signal | GPIO |
| --- | --- |
| CLK | 43 |
| CMD | 44 |
| D0 - D3 | 39 - 42 |

### USB Key (USESDCARD 0)

TinyUSB's mass storage host (only built when USESDCARD is 0), with a FatFs driver registered for drive 0 (ff_diskio_register). One key is supported. As TinyUSB runs in its own task, a read or write starts the transfer and waits for it to finish ; the key is mounted from STGInitialise(), which waits up to 10 seconds for it, not from TinyUSB's callback, as mounting reads the key. Reading is about as fast as the SD card ; writing is slow (100K in about 1.4s).

## Internal RAM

The application's large arrays must not be static (in .bss) : they go on the heap. A 100K static array moves .bss into the second internal RAM region (from $4FF40000), and the board then fails while starting, before app_main(), with a cache access error ; the same array from malloc() is fine. Memory the emulator wants fast (the C65's RAM, for one) is allocated from the internal heap (heap_caps_malloc(..., MALLOC_CAP_INTERNAL)). The C65's 1MB of expansion RAM is in PSRAM (MALLOC_CAP_SPIRAM) : it is only reached by the slower paths. With the C65 running, about 323K of internal RAM is free ; the log says how much every 5 seconds.

## The UART (UEXT)

The C65's UART is UART0, on the UEXT connector : pin 3 TXD (GPIO37), pin 4 RXD (GPIO38), pin 1 3.3V, pin 2 ground. 3.3V levels : RS-232 needs a level converter. UART0 is free because the console is the USB Serial/JTAG (the chip's ROM boot loader does print to it at reset, at 115200 baud). The driver is installed the first time the C65 sets the UART up (COMUartSetup()), with 4K buffers each way ; the speed, data bits and parity follow the C65's registers, with one stop bit. COMUartWrite() doesn't wait : the C65 sees its transmitter busy while the buffer is full.

## Not Yet Used

The BOOT button is GPIO35 (low when pressed), which is shared with the Ethernet.

## Revision

Written by Paul Robson, 11 December 2026.
