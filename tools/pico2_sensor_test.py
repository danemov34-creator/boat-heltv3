#!/usr/bin/env python3
"""Local Pico 2 sensor node USB monitor helper (M.PICO2.SENSORS.MLX90393.1)."""

from __future__ import annotations

import argparse
import json
import sys
import time

try:
    import serial
except ImportError:
    print("FAIL: pip install pyserial", file=sys.stderr)
    raise SystemExit(1)


def open_port(port: str, baud: int) -> serial.Serial:
    ser = serial.Serial(port, baudrate=baud, timeout=0.5)
    time.sleep(0.3)
    ser.reset_input_buffer()
    return ser


def send_cmd(ser: serial.Serial, cmd: str) -> None:
    ser.write((cmd.strip() + "\n").encode("utf-8"))
    ser.flush()


def read_lines(ser: serial.Serial, timeout_sec: float) -> list[str]:
    deadline = time.time() + timeout_sec
    buf = ""
    lines: list[str] = []
    while time.time() < deadline:
        chunk = ser.read(ser.in_waiting or 1)
        if chunk:
            buf += chunk.decode("utf-8", errors="replace")
            while "\n" in buf:
                line, buf = buf.split("\n", 1)
                line = line.strip()
                if line:
                    lines.append(line)
        else:
            time.sleep(0.05)
    return lines


def run_scan_i2c(ser: serial.Serial, timeout: float) -> int:
    send_cmd(ser, "mag_status")
    for line in read_lines(ser, timeout):
        print(line)
        if "address" in line.lower() or "not_detected" in line.lower():
            return 0
    return 1


def run_mag_status(ser: serial.Serial, timeout: float) -> int:
    send_cmd(ser, "mag_status")
    for line in read_lines(ser, timeout):
        print(line)
    return 0


def run_sensor_status_once(ser: serial.Serial, timeout: float) -> int:
    send_cmd(ser, "sensor_status_once")
    for line in read_lines(ser, timeout):
        print(line)
        if line.startswith("{"):
            try:
                obj = json.loads(line)
                if obj.get("t") == "pico_sensor_status":
                    print(json.dumps(obj, indent=2, ensure_ascii=False))
                    return 0
            except json.JSONDecodeError:
                pass
    print("FAIL: no pico_sensor_status JSON received", file=sys.stderr)
    return 1


def main() -> int:
    parser = argparse.ArgumentParser(description="Pico 2 sensor node USB test helper")
    parser.add_argument("--port", required=True, help="COM port for Pico 2 USB")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--timeout", type=float, default=5.0)
    parser.add_argument("--scan-i2c", action="store_true", help="Run mag_status (shows I2C detect)")
    parser.add_argument("--mag-status", action="store_true", help="Print mag_status output")
    parser.add_argument("--sensor-status-once", action="store_true", help="Emit one pico_sensor_status JSON")
    args = parser.parse_args()

    if not (args.scan_i2c or args.mag_status or args.sensor_status_once):
        parser.print_help()
        return 1

    ser = open_port(args.port, args.baud)
    try:
        if args.sensor_status_once:
            return run_sensor_status_once(ser, args.timeout)
        if args.scan_i2c:
            return run_scan_i2c(ser, args.timeout)
        if args.mag_status:
            return run_mag_status(ser, args.timeout)
    finally:
        ser.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
