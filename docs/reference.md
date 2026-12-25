# Reference

How ch573-link works, for those who change it or write their own host. To use it, read the [user guide](guide.md).

## Commands of the module

Over USB, for the module that `minichlink` finds first:

    minichlink -X COMMAND -- -C funprog

`-X` must be the first argument, otherwise `minichlink` looks for a target. It skips the argument after the command, hence the `--`.

| Command | Role | |
|---|---|---|
| `role:programmer`, `role:dongle` | both | change the role; the module restarts |
| `pair` | both | open pairing for 30 s, like the button |
| `boot` | both | go to the USB bootloader. The firmware stays; a power cycle returns to it |
| `boot-erase` | both | the same for an unknown bootloader version; **erases the start of the firmware**. Not tested |
| `list` | both | version, name; a dongle lists its programmers, the chosen one with its state |
| `key` | both | name and key in use |
| `set:NAME:KEY`, `clear` | programmer | store or delete its name and key |
| `add:NAME:KEY`, `del:NAME`, `use:NAME` | dongle | store, delete or choose one of up to 8 programmers |

- NAME: a-z, 0-9 and -, up to 16 characters. KEY: 32 lower case hex digits; make it at random (`openssl rand -hex 16`).
- The `minichlink` of ch32fun sends all of them but does not show the reply. `list` and `key` need the patch below, which also
  adds the commands `ota:FILE` and `ota-dongle:FILE`.
- USB serial number: `573-a1b2c3` for a programmer, `573D-a1b2c3` for a dongle, with the end of the factory address of the module. Up to
  version 1.3 it was 573 and 573D for all. VID:PID is 1209:570F.
- These commands work only over USB: who holds the module may change it. Over Bluetooth the programmer ignores them.

## Patch for minichlink

Optional. The unmodified `minichlink` is enough to write, read and pair. `patches/minichlink.patch` is for the ch32fun commit of the
submodule and corrects this:

- a read of a running chip with a watchdog can return garbage without an error;
- a read up to the end of a memory breaks the next one;
- GDB shows wrong registers;
- the terminal fails over `ble_bridge.py`.

It adds the reply to `-X`, the update over Bluetooth, the choice of a module by its USB serial number and
`-X console`, the terminal over stdin and stdout without a reset of the target.

With several modules on USB put `-l` and the serial number after `-C funprog`: `-l 573-a1b2c3`. `-l 573` is the programmer and `-l 573D`
the dongle when there is only one of the kind; with two `minichlink` stops and shows their names.

    git -C ch32fun apply --ignore-whitespace ../patches/minichlink.patch
    make -C ch32fun/minichlink minichlink.exe

## Bootloader

`-X boot` jumps to the ROM bootloader with the state of the BOOT pin patched to "pressed". It does so only when it knows the
bootloader version (tested with 2.90); otherwise nothing happens: use the BOOT button.

If `minichlink -C isp -i` shows `Debug - enabled`, the bootloader cannot write the flash. Turn debug off once with
`minichlink -C isp -n`; this also turns on the read protection. `-N` reverts both.

`minichlink -C isp -D` sets the reset pin (PB23) as GPIO, `-d` as reset. `minichlink -C isp -i` shows `Reset - disabled` when it is GPIO.

## Bluetooth protocol

Service `51790001-6e25-4c0e-9d5f-573c5b7a0573`. The host writes to `51790002-...`, replies are notified on `51790003-...`. Both
directions carry frames: a 16-bit little-endian length and the data, cut into packets of at most MTU - 3 bytes. The name of the
programmer is in the scan response. It accepts one connection.

| From | Data of the frame |
|---|---|
| host | `ff`, nonce (16) |
| programmer | `ff`, nonce (16), proof (16); only `ff` when it has no key |
| host | tag (8), command |
| programmer | tag (8), reply |

- proof: HMAC-SHA256 of the key over `P` and both nonces, that of the host first; the first 16 bytes.
- session key: the same over `S`, all 32 bytes.
- tag: HMAC-SHA256 of the session key over the direction (`C` command, `R` reply), a 32-bit little-endian counter of the commands
  and the data; the first 8 bytes.
- command and reply: the funprog protocol, what a HID report holds over USB.

A wrong tag, or no valid command within 5 s of connecting, ends the connection.

### Pairing

The button or `-X pair` opens a programmer for 30 s, for one host. Its advertisement then has the manufacturer data `ff ff fd`, and it
does not accept `ff` frames.

| From | Data of the frame |
|---|---|
| host | `fd`, X25519 public key (32), random bytes (16) that the programmer mixes into its own |
| programmer | `fd`, X25519 public key (32); only `fd` when it is not open |
| host | tag, `fd` |
| programmer | tag, name (16, filled up with 0), key (16) XOR mask |

With the common secret as the key, HMAC-SHA256 over `S` and both public keys, that of the host first, is the session key for the
tags. The first 16 bytes of the same over `K` are the mask. Then the host connects again with the key it got. All of it has to be done
within 5 s of connecting; one X25519 takes 0.7 s on the CH573.

A programmer without a key makes one and takes the name `ch573-` and the end of its address. One that has a key hands over the same one,
so its other hosts keep working. A dongle that sees two open programmers waits until there is only one.

### Security

- Without the key nobody can send commands or change data on the way.
- The traffic is **not encrypted**: who listens can see the program that is written.
- Pairing is safe against somebody who only listens. Somebody who sends in these 30 s, before the right host does, gets the key; the
  right one then stays without it. In that case delete the key (`-X clear`) and pair again.
- All hosts of a programmer share one key. To shut one out, `clear` the key and pair the others again.

## Update

The image is stored next to the running firmware, and its SHA-256 and kind are checked. Then the stub, which an update over Bluetooth never
rewrites, copies it over. After a power failure the copy starts again.

| Command | Data |
|---|---|
| `fe f0` | length (4), SHA-256 (32) of the image without its first 4 kB |
| `fe f1` | offset (4), count (1), up to 252 bytes, a multiple of 4 |
| `fe f2` | five bytes 0: check the image and start it |

The reply is one byte, 0 when it worked. The dongle takes `f4` to `f6` for itself and passes the others on.

| Flash | |
|---|---|
| `0x00000` | stub |
| `0x01000` | firmware, up to 220 kB |
| `0x38000` | received update |
| `0x6e000` | update mark |
| `0x6f000` | role, names and keys |

Firmware 1.0 was separate for each role. It takes the common one in this way too and keeps role, names and keys; back to 1.0 only over USB
with BOOT.

## Writing the flash

On a CH32V003 and a CH32V002 to V007 a small program in the RAM of the target (`firmware/target_write.S`) erases, writes and reads back
each page, while the next block is already on its way. `minichlink` stays as it is.

| Whole flash | Version 1.3, USB / dongle | Since 1.4, USB / dongle |
|---|---|---|
| CH32V003, 16 kB | 4.9 s / 8.4 s | 2.5 s / 4.4 s |
| CH32V006, 62 kB | 9.5 s / 23.6 s | 6.3 s / 16.0 s |

- The first page of every write, and all other chips, go step by step without the RAM: a debugger writes single pages for its breakpoints.
- On the SWIO wire about one word in a million arrived with a wrong bit. Every page is therefore checked against sums over the RAM and the
  flash of the target, the first one by reading it back, and written again when it is wrong. If that does not help, the next block reports
  an error; for the **very last page** there is none, so read the flash back where that matters.
- Data that is read comes with a parity bit, which ch32fun ignores. Here a block with a wrong one is read again.
- An empty page is erased and written like any other. Written again and again without the erase, single bits of it became 0.
- The programmer code of ch32fun starts the programming after every 64 bytes. The pages of a CH32V002 to V007 have 256 bytes, so their
  first bytes were programmed up to four times: 11 of 15 writes of a whole CH32V006 left 1 to 3 wrong bits, without an error. Since
  version 1.3 the page is loaded whole and started once.
- After `-E` `minichlink` uses another block write, whose fields ch32fun reads in the wrong order. This firmware accepts it.

Tested with 1.4: 24 writes of a whole CH32V003 and 24 of a CH32V006, half of them through the dongle, with random, sparse and empty
contents: no wrong byte. With bits flipped on purpose on the wire, 4 to 17 words in every write, all 10 writes were right too.

## Dongle

It connects at the first command and leaves the programmer after a minute without commands. A programmer out of range shows as `Could not
communicate with chip` after 4 s.

## Porting

Pins are in `firmware/funprog_port.h` and `firmware/pair.c`; SWIO and SWCLK must stay on port A. The headers of ch32fun describe newer
chips too: the CH573 has no `PA_SET` register, other oscillator calibration registers and a SysTick that counts down.
