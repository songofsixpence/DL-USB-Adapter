# DL-USB Adapter

**USB adapter for the Dragon's Lair / Space Ace / Dragon's Lair II scoreboard**
by [That Old Pinball](https://thatoldpinball.com)

Plugs a Cinematronics-style 16-digit LED scoreboard (an original board, or the
That Old Pinball DLDisplay V1 replacement) into a PC or Raspberry Pi running
[Hypseus Singe](https://github.com/DirtBagXon/hypseus-singe). Hypseus sees a
standard USB serial scoreboard; the scoreboard sees the same bus writes the
original Z80 game board made. No FTDI dongle, no custom `daphne.bin`, no init
script.

```
Hypseus ──USB──► DL-USB Adapter (CH552G) ──16-pin ribbon──► scoreboard J1
```

![DL-USB Adapter V0](hardware/DL_USB_Adapter_V0_board.png)

## Status

- **V0 hardware: working** (bench-tested Dec 2026 with a DLDisplay V1 board).
- Hypseus on a Raspberry Pi: customer testing.

## Repository layout

| Path | What it is |
|---|---|
| `firmware/DL_USB_Adapter/DL_USB_Adapter.ino` | Adapter firmware (Arduino + ch55xduino) |
| `firmware/DL_USB_Adapter_V0.hex` | Pre-built firmware image |
| `tools/DL_USB_Tester.html` | Browser test page (Chrome/Edge, Web Serial) |
| `tools/dl_usb_test.py` | Same tests from the command line (Python + pyserial) |
| `tools/windows-fix/sdcc.sh` | Patched ch55xduino 0.0.26 compile wrapper for Windows |
| `hardware/DL_USB_Adapter_V0_board.png` | V0 board render |
| `hardware/DL_USB_Adapter_V0_layout.png` | Board layout concept |

## Hardware

- **MCU:** WCH CH552G (native USB, runs at 5 V, so it drives the scoreboard bus directly).
- **Power:** USB VBUS → SY6280AAC current-limited load switch (~0.57 A) → scoreboard +5 V.
  Soft-starts the scoreboard's 470 µF cap and shuts down on a short.
- **Connector:** 2x8 header, same pinout as the scoreboard's J1. Use a straight-through
  16-conductor IDC ribbon, pin 1 to pin 1.
- **LEDs:** green PWR (scoreboard 5 V present), red ACT (blinks on every digit update).
- **BOOT button:** recovery only (hold while plugging in to force the bootloader).

> **Mount J1 on the top side** (the same side as the chips). On the bottom side the
> 2x8 pattern is mirrored: one orientation shorts 5 V to ground, the other
> back-powers the scoreboard through the data lines.

### J1 pinout

| Pin | Signal | Pin | Signal |
|---|---|---|---|
| 1 | D3 | 2 | D2 |
| 3 | D1 | 4 | D0 |
| 5 | A2 | 6 | A1 |
| 7 | A0 | 8 | DEN1 (IC1: P1 score, lives) |
| 9 | DEN2 (IC2: P2 score, credits) | 10 | n/c |
| 11 | +5 V | 12 | +5 V |
| 13 | +5 V | 14 | GND |
| 15 | GND | 16 | GND |

The scoreboard uses two ICM7218C/D chips in Code B mode, so the characters it can
show are `0-9 - E H L P` and blank.

## Using it with Hypseus

```
hypseus lair vldp ... -usbscoreboard ACM 0 19200
```

- Linux / Raspberry Pi: the adapter appears as `/dev/ttyACM0` (`ACM 0`). Add your user to the
  `dialout` group.
- Windows: use `-usbscoreboard COM <n> 19200` with the COM number Device Manager shows.
- The baud rate is required by Hypseus but ignored by the USB serial port.

## Flashing the firmware

1. **Arduino IDE 2.x** → File → Preferences → *Additional boards manager URLs*:
   `https://raw.githubusercontent.com/DeqingSun/ch55xduino/ch55xduino/package_ch55xduino_mcs51_index.json`
2. Boards Manager → search **ch55** → install **CH55xDuino**.
3. Tools → Board → CH55xDuino → **CH552 Board**, then:
   USB Settings **Default CDC** · Clock **24 MHz (internal), 5V** ·
   Bootloader pin **P3.6 (D+) pull-up** · Upload method **USB**.
4. Open `firmware/DL_USB_Adapter/DL_USB_Adapter.ino`.
5. Start **Sketch → Upload**, then plug the adapter in (hold **BOOT** while plugging in
   if it isn't found). A blank chip's bootloader times out after a few seconds, so
   starting the upload first is the reliable way.

After the first flash the adapter shows up as **USB Serial Device (COMx)** on Windows,
and later uploads work by selecting that port; no BOOT button needed.

### Windows notes

- **ch55xduino 0.0.26 fails to compile on Windows** with
  `sdcc.sh: line 94: syntax error: unexpected "("`. Copy `tools/windows-fix/sdcc.sh` over
  `%LOCALAPPDATA%\Arduino15\packages\CH55xDuino\tools\MCS51Tools\2026.07.10\wrapper\sdcc.sh`.
  (Don't downgrade to 0.0.25: current Arduino IDEs then fail with a missing
  `sketch_merged.cpp`.) Reinstalling the package restores the broken file.
- If the bootloader appears in Device Manager with a warning icon, install WCH's
  [CH372DRV](https://www.wch.cn/downloads/CH372DRV_EXE.html) driver.
- Use a USB cable that carries data. Many USB-C charging cables don't.

## Testing

**Power-up:** the scoreboard shows all 8s for about a second, then blanks.

**Browser tester:** download `tools/DL_USB_Tester.html` and open it **from your disk**
in Chrome or Edge (Web Serial is blocked inside embedded previews). Click
*Connect adapter*, choose the adapter's port, then run:

1. Walk an 8: digit order
2. All 8s: worst-case current (PWR LED should stay solid)
3. Every character
4. Count 0–9: every segment
5. Fake game
6. Text demo: scrolls `HELL0  HELP 1 L05E 5LEEP`

There's also a box to send your own scores or scroll your own text.

**Command line:** `pip install pyserial`, then
`python3 tools/dl_usb_test.py /dev/ttyACM0` (or `COM5` on Windows).

## Protocol (what Hypseus sends)

Each update is 3 bytes: `{unit, digit, value}`

- `unit`: 0 = scoreboard, 1 = Space Ace annunciator (ignored by V0)
- `digit`: 0–5 P1 score (0 = leftmost), 6–11 P2 score, 12 P1 lives, 13 P2 lives,
  14–15 credits
- `value`: ASCII `0-9 - e h l p` or space, mapped to ICM7218 Code B `0-9 A-F`

The firmware maps each digit to its chip and address exactly like the original
Cinematronics wiring, then pulses DEN1/DEN2 the way the Z80 did.
