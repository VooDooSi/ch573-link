# ch573-link

A programmer and debugger for WCH microcontrollers (CH32V003 and others) on a CH573F, **over USB or wireless** over Bluetooth LE.
It works with the unmodified `minichlink` of [ch32fun](https://github.com/cnlohr/ch32fun).

    computer --USB--> programmer --SWIO--> target
    computer --USB--> dongle --Bluetooth--> programmer --SWIO--> target
    browser  ---------Bluetooth--> programmer --SWIO--> target

- **One firmware for both modules.** The built-in BOOT button makes a module a programmer or a USB dongle.
- **Wireless looks like USB.** `minichlink` sees the dongle as a USB programmer: the same commands, no driver, no Python.
- **Pairing with the built-in RST button.** Hold it on both modules for 2 s. Commands over Bluetooth are authenticated with a 128-bit key.
- **Terminal and GDB** work over USB and through the dongle.
- **[A web page](https://voodoosi.github.io/ch573-link/)** updates the programmer, shows the output of the target and resets it, without any installation.

| 16 kB, CH32V003 | USB | through the dongle | Bluetooth of the computer |
|---|---|---|---|
| write | 2.5 s | 4.4 s | about 8 s |
| read | 1.2 s | 3 s | 4 s |

## Start

![The CH573F board with the buttons BOOT/B22 and RST/B23](docs/board-front.jpg)

You need:

- a **CH573F board** with USB-C and the two buttons BOOT/B22 and RST/B23; two of them for wireless with a dongle. This project was
  developed on such a board;
- a **10 kΩ pull-up resistor** from pin A12 (SWIO) to 3V3 of the programmer. It is not on the board;
- a target with its own 3.3 V supply.

1. Connect A12 and G to SWIO and GND of the target, and add the resistor: [wiring](docs/guide.md#1-wiring).
2. Get this repository with the finished firmware, [`dist/ch573-link.bin`](docs/guide.md#2-get-the-firmware).
3. Hold BOOT, plug in USB and run [`.\flash.ps1`](docs/guide.md#3-flash-the-module).
4. Program the target: [`minichlink -C funprog -w main.bin flash -b`](docs/guide.md#4-use-it-over-usb).
5. Go wireless: hold BOOT of the second module for 5 s, then hold RST on both for 2 s: [pairing](docs/guide.md#5-wireless-with-a-dongle).

| Document | |
|---|---|
| [User guide](docs/guide.md) | every step, commands, troubleshooting |
| [Navodila](docs/navodila.md) | the same in Slovenian |
| [Reference](docs/reference.md) | commands of the module, protocol, security, flash layout |

## State

| | |
|---|---|
| Tested | CH32V003 as target: write, read, terminal and GDB over USB and through the dongle; CH32V006: the same; the Bluetooth of a computer with the CH32V006; pairing by command; update over USB and Bluetooth. On Windows 10, CH573F with bootloader 2.90. |
| Not tested yet | the buttons and the web page on real hardware (the page passes its tests with a simulated programmer), 2-wire targets (CH32X035, V10x, V20x, V30x, CH5xx), Linux and macOS |
| Known problems | A read of a running chip with a watchdog can return wrong data; the [optional patch](docs/reference.md#patch-for-minichlink) corrects that. Over the Bluetooth of a Windows computer a reply is lost now and then: `ble_bridge.py` connects again after 10 s, a read then ends with an error and has to be repeated. The dongle does not have this. |

The traffic over Bluetooth is authenticated but not encrypted, see [Security](docs/reference.md#security).

## Files

| | |
|---|---|
| `firmware/` | the firmware: `main.c`, `ble.c` programmer; `dongle.c`, `ble_central.c` dongle; `pair.c` buttons and pairing |
| `dist/` | the finished firmware for both modules |
| `common/` | USB, Bluetooth start, keys, settings, update |
| `stub/` | the first 4 kB of the flash: starts the firmware and finishes an update |
| `flash.ps1`, `pair.ps1` | flash a module; give it a name and key over USB |
| `get_wch_ble.py` | gets the closed Bluetooth library of WCH for the build |
| `index.html` | the web page, one file without a server |
| `ble_bridge.py` | for the Bluetooth of the computer instead of a dongle |
| `patches/` | optional corrections for `minichlink` |
| `tests/` | run on the computer with `make test`; needs gcc and Node.js |
| `ch32fun/` | submodule: SDK and `minichlink` |

## License and sources

[MIT](LICENSE). `firmware/bitbang_rvswdio_ch573.h`, `common/usb_config.h` and `common/usb_link.c` come from
[ch570funprog](https://github.com/cnlohr/ch570funprog) (MIT, Copyright (c) 2026 cnlohr). The bootloader addresses in
`common/isp_jump.h` were found by DeqingSun (`SimpleUsbCdc.c` in
[arduino_core_ch32](https://github.com/DeqingSun/arduino_core_ch32)). The Bluetooth library of WCH is closed and not part of this
repository; `get_wch_ble.py` [downloads it](docs/guide.md#2-get-the-firmware) for your own build.
`dist/ch573-link.bin` contains it; WCH allows its use only on WCH chips.
