#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run the Windows station pump against RDC's loopback hostapd radio on Linux."""

import argparse
import contextlib
import os
import signal
import socket
import struct
import subprocess
import tempfile
import time
from pathlib import Path

AP = bytes.fromhex("02574b574c01")
STA = bytes.fromhex("02574b535441")
SSID = b"wkwl-wpa2"
RSN = bytes.fromhex("30140100000fac040100000fac040100000fac020000")


def command(station, line):
    station.stdin.write(line + "\n")
    station.stdin.flush()
    messages = []
    while True:
        response = station.stdout.readline().strip()
        if response.startswith("done "):
            return response.split()[1], messages
        if not response:
            raise RuntimeError("station exited during exchange")
        messages.append(response.split())


def control(kind, body):
    return AP + STA + b"\x88\xb5WKWL\x01" + bytes([kind]) + struct.pack("!H", len(body)) + body


def send(sock, frame):
    sock.sendall(struct.pack("!I", len(frame)) + frame)


def read_exact(sock, size):
    parts = bytearray()
    while len(parts) < size:
        block = sock.recv(size - len(parts))
        if not block:
            raise EOFError("radio closed during exchange")
        parts.extend(block)
    return bytes(parts)


def connect_radio(proc, port):
    deadline = time.monotonic() + 5
    while proc.poll() is None and time.monotonic() < deadline:
        try:
            sock = socket.create_connection(("127.0.0.1", port), timeout=0.25)
            sock.settimeout(8)
            return sock
        except ConnectionRefusedError:
            time.sleep(0.05)
    raise RuntimeError("authenticator failed to listen")


def run(station, auth, scenario):
    wrong = scenario == "wrong"
    assert command(station, "wrong" if wrong else "correct") == ("waiting", [])
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        port = probe.getsockname()[1]
    args = [auth, "--port", str(port), "--seconds", "22"]
    if wrong:
        args += ["--expect", "deauth"]
    else:
        args += ["--expect", "ptk", "--expect", "gtk", "--expect", "rekey", "--rekey-after", "1"]
    with tempfile.TemporaryFile(mode="w+") as log, subprocess.Popen(args, stdout=log, stderr=subprocess.STDOUT) as proc:
        try:
            installs, m2, m4 = [], 0, 0
            with connect_radio(proc, port) as sock:
                send(sock, control(2, AP + bytes([7, 6, len(SSID)]) + SSID + bytes([len(RSN)]) + RSN))
                while True:
                    n = struct.unpack("!I", read_exact(sock, 4))[0]
                    assert 14 <= n <= 1514
                    frame = read_exact(sock, n)
                    if frame[12:14] == b"\x88\xb5":
                        assert wrong and frame[19] == 0x81 and m2 and not m4 and not installs
                        break
                    assert frame[:14] == STA + AP + b"\x88\x8e"
                    phase, responses = command(station, frame.hex())
                    for event in responses:
                        if event[0] == "tx":
                            tx = bytes.fromhex(event[1])
                            assert tx[:14] == AP + STA + b"\x88\x8e"
                            flags = int.from_bytes(tx[19:21], "big")
                            if flags & 8:
                                if flags & 0x200:
                                    m4 += 1
                                    if scenario == "lost-m4" and m4 == 1:
                                        continue
                                else:
                                    m2 += 1
                            send(sock, tx)
                        else:
                            assert event[0] == "key" and not wrong and m4
                            index = int(event[1], 16)
                            key = bytes.fromhex(event[2])
                            assert len(key) == 16
                            installs.append(index)
                            send(sock, control(4, AP + struct.pack("!I", index) + bytes(9) + bytes([len(key)]) + key))
                    if wrong:
                        assert phase == "waiting"
                    elif len(installs) >= 3:
                        assert phase == "online" and m2 and m4 == (2 if scenario == "lost-m4" else 1)
                        assert len(installs) == 3 and installs[0] == 0xC0000000
                        assert not ((installs[1] | installs[2]) & 0x40000000) and installs[1] != installs[2]
                        break
            if proc.wait(timeout=5):
                raise RuntimeError("authenticator did not confirm the expected keys or disconnect")
        except BaseException:
            proc.kill()
            proc.wait()
            log.seek(0)
            print(log.read(), flush=True)
            raise
    print(scenario + " passed", flush=True)


def timed_out(signum, frame):
    raise TimeoutError("interoperability test exceeded its deadline")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--auth", type=Path, required=True)
    parser.add_argument("--station", type=Path, required=True)
    parser.add_argument("--wine", default="wine64")
    args = parser.parse_args()
    signal.signal(signal.SIGALRM, timed_out)
    signal.alarm(120)
    with subprocess.Popen(
        [args.wine, args.station],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        text=True,
        env={**os.environ, "WINEDEBUG": "-all"},
    ) as station:
        try:
            assert station.stdout.readline().strip() == "ready"
            for scenario in ("correct", "wrong", "lost-m4"):
                run(station, args.auth.resolve(), scenario)
            station.stdin.close()
            assert station.wait(timeout=5) == 0
        finally:
            if station.poll() is None:
                station.kill()
            with contextlib.suppress(BrokenPipeError):
                station.stdin.close()


if __name__ == "__main__":
    main()
