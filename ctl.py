#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 The BPMusicLights Authors
# SPDX-License-Identifier: MPL-2.0
# Control the BPMusicLights stage-1 firmware over serial. Keys mirror the
# firmware console: p next pattern, + / - brightness, g gamma, o color
# order, k 400/800 kHz, ? help.
#
# Usage:
#   ./ctl.py                  interactive session (q quits)
#   ./ctl.py p + + - g o k    send keys and exit
#
# Port is /dev/ttyUSB0 by default, override with BPML_PORT=/dev/ttyXXX.

import os
import select
import sys
import termios
import time

PORT = os.environ.get("BPML_PORT", "/dev/ttyUSB0")

KEYS = {
    "p": "next pattern",
    "+": "brightness up",
    "-": "brightness down",
    "g": "toggle gamma",
    "o": "cycle color order",
    "k": "toggle 400/800 kHz",
    "b": "bluetooth stack status",
    "y": "accept pending pairing",
    "x": "xmas palette on/off",
    "c": "cycle calibration channel",
    "h": "help from device",
    "?": "help from device",
}


def open_port():
    try:
        fd = os.open(PORT, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    except FileNotFoundError:
        sys.exit(f"error: {PORT} not found, set BPML_PORT=/dev/ttyXXX")
    except PermissionError:
        sys.exit(f"error: no permission on {PORT} (dialout group?)")
    try:
        attrs = termios.tcgetattr(fd)
    except termios.error:
        os.close(fd)
        sys.exit(f"error: {PORT} is not a serial port")
    attrs[0] = attrs[1] = 0  # raw in/out flags
    attrs[3] = 0             # no canonical mode, no echo
    attrs[4] = attrs[5] = termios.B115200
    attrs[6][termios.VMIN] = 0
    attrs[6][termios.VTIME] = 0
    termios.tcsetattr(fd, termios.TCSANOW, attrs)
    return fd


def drain(fd, seconds):
    end = time.monotonic() + seconds
    out = []
    while True:
        left = end - time.monotonic()
        if left <= 0:
            break
        r, _, _ = select.select([fd], [], [], min(0.1, left))
        if fd in r:
            chunk = os.read(fd, 4096)
            if not chunk:  # device vanished
                break
            out.append(chunk)
    return b"".join(out).decode(errors="replace").replace("\r", "")


def main():
    one_shot = sys.argv[1:]
    fd = open_port()
    drain(fd, 0.2)  # drop stale input
    if one_shot:
        for key in one_shot:
            if key not in KEYS:
                print(f"unknown key '{key}', known: {' '.join(sorted(KEYS))}")
                continue
            os.write(fd, key.encode())
            print(drain(fd, 0.6).rstrip() or "(no response)")
        os.close(fd)
        return
    print(f"connected to {PORT}")
    print("keys: " + ", ".join(f"{k}={v}" for k, v in KEYS.items()) + ", q=quit")
    while True:
        try:
            line = input("bpml> ").strip()
        except (EOFError, KeyboardInterrupt):
            print()
            break
        key = line[:1]
        if not key:
            continue
        if key == "q":
            break  # x is the firmware's xmas key, only q quits
        if key not in KEYS:
            print(f"unknown key '{key}'")
            continue
        os.write(fd, key.encode())
        print(drain(fd, 0.6).rstrip())
    os.close(fd)


if __name__ == "__main__":
    main()
