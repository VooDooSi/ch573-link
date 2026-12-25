# User guide

Slovenian: [navodila.md](navodila.md)

First do steps 1 to 4 with one module over USB. Then choose how to go wireless, if you want to:

| | [USB](#4-use-it-over-usb) | [Dongle](#5-wireless-with-a-dongle) | [Browser](#6-wireless-from-the-browser) | [Bluetooth of the computer](#7-wireless-with-the-bluetooth-of-the-computer) |
|---|---|---|---|---|
| You need | 1 module | 2 modules | 1 module, Chrome or Edge | 1 module, Python |
| Write and read the target, GDB | yes | yes | no | yes |
| Output of the target, reset | yes | yes | yes | yes |
| Update of the programmer | yes | yes, with the [patch](reference.md#patch-for-minichlink) | yes | no |
| Write / read 16 kB | 2.5 s / 1 s | 4.4 s / 3 s | | about 8 s / 4 s |

The **programmer** is the module that is wired to the target. The **dongle** is a second module on the USB of the computer.

The commands are for PowerShell on Windows, in the folder of this repository. On Linux and macOS use the same `minichlink` commands;
that is not tested, and the scripts `.ps1` are for Windows only.

## 1. Wiring

Developed and tested on a small **CH573F board with USB-C and two built-in buttons**, marked **BOOT/B22** and **RST/B23**. Its pins are marked
without the P: A12 is PA12. USB, the crystal and both buttons are already on the board, so a dongle needs no wiring at all.

![Front: BOOT/B22 at the top, RST/B23 below it, A12 and 3V3 in the upper row](board-front.jpg)

<details>
<summary>Back of the board</summary>

![Back of the board with the same pin names](board-back.jpg)

</details>

The programmer needs three connections and **one resistor that you add yourself**:

| Board | Connect to |
|---|---|
| **A12** | SWIO of the target (PD1 on the CH32V003) |
| **A12** | a **10 kΩ pull-up resistor to 3V3** of the board |
| **G** | GND of the target |
| **A13** | SWCLK, only for 2-wire targets |

- **Do not leave out the pull-up resistor** on A12, and do not replace it with a wire: the target then does not answer.
- The target needs its own 3.3 V supply.

The built-in buttons control the module:

| Button | While it runs | |
|---|---|---|
| **BOOT/B22** | hold it for 5 s | changes the role, programmer ↔ dongle |
| **RST/B23** | hold it for 2 s | pairing |

RST does not restart the module here: its pin is used as an ordinary input, see the end of [step 3](#3-flash-the-module).

<details>
<summary>Another board or your own</summary>

It needs a CH573F with its 32 MHz crystal and:

| Pin | No. (QFN28) | |
|---|---|---|
| PB11, PB10 | 12, 13 | USB D+, D- |
| PB22 | 17 | BOOT button to GND |
| PB23 | | RST button to GND |
| PA8 | 6 | LED, lit when low |
| PA12, PA13 | 28, 27 | SWIO with the pull-up, SWCLK |

The LED and the RST button may be left out; everything can also be set [over USB](#without-the-buttons).

</details>

## 2. Get the firmware

Install [Git](https://git-scm.com) and get this repository with its submodule:

```powershell
git clone --recurse-submodules https://github.com/VooDooSi/ch573-link.git
cd ch573-link
```

The finished firmware is [`dist/ch573-link.bin`](../dist/ch573-link.bin), for the programmer and for the dongle. Continue with step 3.

<details>
<summary>Build it yourself</summary>

1. Install Python, make and a RISC-V GCC, see the [installation of ch32fun](https://github.com/cnlohr/ch32fun/wiki/Installation).
2. Get the Bluetooth library of WCH. It is closed, so it is not part of this repository:

   ```powershell
   python get_wch_ble.py
   ```

   The script takes version 2.4 of the CH573EVT package from a copy on GitHub and checks it. If that copy is gone, download the package
   from [wch-ic.com](https://www.wch-ic.com) and run `python get_wch_ble.py CH573EVT.ZIP`.
3. Run `make`. The result is `firmware/main.bin`; `flash.ps1` then takes it instead of the finished one.
   `make dist` also replaces the finished one.

</details>

## 3. Flash the module

Have only one module on USB. The first time:

1. Hold **BOOT** and plug in USB, then release it.
2. Install the WinUSB driver for the bootloader with [Zadig](https://zadig.akeo.ie): choose the device `4348:55E0` or `1A86:55E0`, then WinUSB.
   It is needed once for each USB port, and only for flashing.
3. Run:

   ```powershell
   .\flash.ps1
   ```

It ends with `Done, the module answers. Role: programmer.` If it does not find the
bootloader, unplug USB and repeat with BOOT held.

Then press **RST** briefly. If the module does **not** restart (its LED does not blink), it is ready for pairing. If it restarts, turn the
reset function of this pin off once: hold BOOT, plug in USB and run `.\ch32fun\minichlink\minichlink.exe -C isp -D`.

Later `.\flash.ps1` alone is enough, without BOOT. Role, name and key stay.

## 4. Use it over USB

Set the path once in every new window:

```powershell
$m = ".\ch32fun\minichlink\minichlink.exe"
```

| To do this | Command |
|---|---|
| Check the wiring; prints `Detected CH32V003` | `& $m -C funprog -i` |
| Save the flash of the target | `& $m -C funprog -r backup.bin flash 16384` |
| Write `main.bin` and run it | `& $m -C funprog -w main.bin flash -b` |
| Show the output of the target (`printf`) | `& $m -C funprog -T` |
| Start a GDB server | `& $m -C funprog -G` |

`minichlink` takes the first module it finds, so have only one on USB. With several you need the
[patch](reference.md#patch-for-minichlink), which chooses one by its name.

## 5. Wireless with a dongle

1. Flash the second module as in [step 3](#3-flash-the-module).
2. Make it a dongle: hold its **BOOT** button for 5 s until the LED stays on, then release it. It restarts and the LED blinks **twice**.
3. Unplug the programmer from the computer and give it power. Leave the dongle on USB.
4. Hold **RST** for 2 s on both. Both LEDs blink.
5. When the LED of the dongle stays on, they are paired. This takes a few seconds and is needed only once.

Now all commands of [step 4](#4-use-it-over-usb) go through the dongle, unchanged.

The dongle connects at the first command and leaves the programmer after a minute without commands. Its LED is on while it is connected.

### Without the buttons

The role and the key can also be set over USB:

1. Only the second module on USB: `& $m -X role:dongle -- -C funprog`. The role `programmer` turns it back.
2. Only the dongle on USB: `.\pair.ps1 bench`
3. Only the programmer on USB: `.\pair.ps1 bench`, the same name.
4. Give the programmer power and put the dongle on USB. The LED of the dongle goes on.

`bench` is a name of your choice: a-z, 0-9 and -, up to 16 characters. The script keeps the keys in `ch573-keys.conf`; save a copy, and do
not publish it. It replaces the name and key that the programmer had, so pair its other hosts again.

### More programmers or dongles

- A dongle stores up to 8 programmers and uses the last one paired. To choose or remove one:

  ```powershell
  & $m -X use:bench -- -C funprog
  & $m -X del:bench -- -C funprog
  ```

- A programmer can be paired with any number of dongles and browsers, one after the other. It serves one at a time.
- Open only one programmer for pairing at a time.

## 6. Wireless from the browser

The page **[voodoosi.github.io/ch573-link](https://voodoosi.github.io/ch573-link/)** updates the programmer, shows the output of the target and resets it. It does **not** write
programs to the target; for that use `minichlink`.

You need Chrome or Edge on a computer, or Chrome on Android. It does not work on an iPhone. Without the internet
open the same page from the disk, [`index.html`](../index.html). The programmer needs firmware 1.2 or newer.

1. Give the programmer power and open the page.
2. Click **Connect** and choose the programmer in the list.
3. The page asks for the button: hold **RST** on the programmer for 2 s. You have a minute.
   Without the button: leave the programmer on USB and run `& $m -X pair -- -C funprog`.
4. The page shows **Connected**. The key stays in this browser, so the next time steps 1 and 2 are enough.

| Button on the page | |
|---|---|
| **Update programmer** | first drop `dist/ch573-link.bin` on the page. Role, name and key stay |
| **Start console** | shows the output of the target without a reset; type text for it in the line below |
| **Reset**, **Halt**, **Resume** | the target |
| **Chip info** | kind, ID and read protection of the target |

Click **Disconnect** when you are done: as long as the page is connected, a dongle or another browser does not find the programmer.

The page finds only programmers. Update a dongle [over USB](#8-update).

## 7. Wireless with the Bluetooth of the computer

Without a dongle, with Python and the script `ble_bridge.py`:

1. Install the library: `pip install bleak`
2. With only the programmer on USB give it a name and key: `.\pair.ps1 bench`
3. Unplug it, give it power and start the bridge. Leave it running:

   ```powershell
   python ble_bridge.py bench
   ```

4. When it prints `Ready`, use the commands of [step 4](#4-use-it-over-usb) in another window with `-c ws://127.0.0.1` in front:

   ```powershell
   & $m -c ws://127.0.0.1 -C funprog -i
   ```

The bridge uses port 80 of this computer. The terminal over the bridge needs the [patch](reference.md#patch-for-minichlink).

## 8. Update

First build the new firmware with `make`. Role, name and key stay every time.

| Way | For | |
|---|---|---|
| USB | both | only this module on USB, then `.\flash.ps1` |
| Browser | programmer | [step 6](#6-wireless-from-the-browser), **Update programmer** |
| Dongle, needs the [patch](reference.md#patch-for-minichlink) | programmer | `& $m -X ota:dist/ch573-link.bin -- -C funprog` |
| the same | the dongle itself | `& $m -X ota-dongle:dist/ch573-link.bin -- -C funprog` |

Over Bluetooth it takes about half a minute. If the transfer is interrupted, the old firmware goes on. There is no way back from new
firmware that does not work: then flash it over USB with BOOT held.

## 9. Debugging with GDB

Start the server with `& $m -C funprog -G`, then in another window:

```powershell
riscv64-unknown-elf-gdb main.elf -ex "set osabi none" -ex "target remote :3333"
```

- Finish with `delete` and `detach`. Breakpoints are written to the flash of the target; if you just close GDB, they stay there.
- On the CH32V003 the flash starts at address 0 in GDB; it refuses `0x08000000`.
- The unmodified `minichlink` shows wrong registers; the [patch](reference.md#patch-for-minichlink) corrects that.

## Buttons and LED

| Button | Hold it | |
|---|---|---|
| RST/B23 | 2 s | opens pairing for 30 s, for one host |
| BOOT/B22 | 5 s while it runs, release when the LED stays on | changes the role programmer ↔ dongle; names and keys stay |
| BOOT/B22 | while you plug in USB | starts the bootloader, for flashing |

| LED | |
|---|---|
| blinks once / twice after the start | the module is a programmer / a dongle |
| blinks fast | open for pairing |
| on for 2 s after that | pairing worked |
| on, dongle | connected to the programmer |
| on while you hold BOOT | release it now: the role changes |

## If it does not work

**Flashing and USB**

| Problem | Do this |
|---|---|
| `flash.ps1`: `No bootloader on USB` | Hold BOOT before you plug in USB. |
| `flash.ps1`: `The bootloader is there but does not answer` | Install WinUSB with Zadig for this USB port, or use the port you have flashed from before. |
| `flash.ps1`: `Debug is enabled` | Hold BOOT, plug in USB and run `& $m -C isp -n` once. It also turns on the read protection of the module. |
| `Could not initialize funprog programmer` | The module is not on USB, or another `minichlink` uses it (an open terminal or GDB). |

**Target**

| Problem | Do this |
|---|---|
| The module is found, the target is not | Check the supply of the target, the common GND, SWIO on A12 and the 10 kΩ pull-up resistor from A12 to 3V3. |
| `Could not communicate with chip` after 4 s, with a dongle | The programmer has no power, is too far away, or is used by another host: click **Disconnect** on an open web page, also on a phone. |

**Pairing**

| Problem | Do this |
|---|---|
| RST restarts the module | Turn the reset function of its pin off, see the end of [step 3](#3-flash-the-module). |
| The LEDs blink for 30 s and nothing happens | Both must be open at the same time, one must be a programmer and the other a dongle, and no second programmer may be open. A dongle with 8 programmers is full. |
| It worked before, now the LED of the dongle stays off | Somebody gave the programmer another key. Pair them again. |

**Browser**

| Message | Do this |
|---|---|
| The programmer is not in the list | Another host uses it: click **Disconnect** on the other page, or wait a minute without commands for a dongle. |
| `This browser has no Web Bluetooth` | Use Chrome or Edge. |
| `Nobody held the button` | Click **Connect** again and hold RST for the full 2 s, until the LED blinks. |
| `The programmer does not hand over its key` | Its firmware is older than 1.2. Update it once over USB. |

**Bridge**

| Message | Do this |
|---|---|
| `programmer … not found` | Check the name, the power of the programmer and that Bluetooth is on; close the other bridge or wait until the dongle lets it go. |
| `no key for …`, `has another key` | Repeat [step 7](#7-wireless-with-the-bluetooth-of-the-computer) from 2. |
| It fails at the start | Another program uses port 80. |
