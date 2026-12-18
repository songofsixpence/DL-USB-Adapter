#!/usr/bin/env python3
"""
DL-USB Adapter bench test - ThatOldPinball.com

Sends the same 3-byte packets Hypseus sends, so you can test the adapter and a
scoreboard without running the emulator.

Needs pyserial:   pip install pyserial
Run (Pi/Linux):   python3 dl_usb_test.py /dev/ttyACM0
Run (Windows):    python dl_usb_test.py COM5
"""
import sys
import time
import serial

DIGIT_NAMES = (["P1 score %d" % i for i in range(6)] +
               ["P2 score %d" % i for i in range(6)] +
               ["P1 lives", "P2 lives", "Credits 1", "Credits 2"])


def send(port, digit, ch):
    port.write(bytes([0, digit, ord(ch)]))


def fill(port, ch):
    for d in range(16):
        send(port, d, ch)


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)

    port = serial.Serial(sys.argv[1], 19200, timeout=1)
    time.sleep(0.5)

    print("1) Walking a '8' across all 16 digits (check digit order)")
    for d in range(16):
        fill(port, " ")
        send(port, d, "8")
        print("   digit %2d  %s" % (d, DIGIT_NAMES[d]))
        time.sleep(0.6)

    print("2) Every character Hypseus can send, on all digits")
    for ch in "0123456789-ehlp ":
        fill(port, ch)
        print("   '%s'" % ch)
        time.sleep(0.6)

    print("3) Fake game: scores counting, 3 lives, 2 credits")
    send(port, 12, "3")
    send(port, 13, "3")
    send(port, 14, "0")
    send(port, 15, "2")
    for score in range(0, 100001, 2500):
        s1 = "%6d" % score
        s2 = "%6d" % (score // 2)
        for i in range(6):
            send(port, i, s1[i])
            send(port, 6 + i, s2[i])
        time.sleep(0.05)

    print("4) Blank")
    fill(port, " ")
    port.close()
    print("Done.")


if __name__ == "__main__":
    main()
