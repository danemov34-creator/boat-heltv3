#!/usr/bin/env python3
"""Check Pico 2 sensor node on COM port (mag_status)."""
import json
import sys
import threading
import time

try:
    import serial
except ImportError:
    print("FAIL: pip install pyserial")
    sys.exit(1)

PORT = sys.argv[1] if len(sys.argv) > 1 else "COM34"
result = {"err": None, "ser": None}


def open_port():
    try:
        result["ser"] = serial.Serial(PORT, 115200, timeout=0.3)
    except Exception as e:
        result["err"] = e


t = threading.Thread(target=open_port, daemon=True)
t.start()
t.join(timeout=5)
if t.is_alive():
    print(f"FAIL: open {PORT} hung >5s — переподключите USB (без BOOTSEL)")
    sys.exit(1)
if result["err"]:
    print(f"FAIL: {result['err']}")
    print("Закройте Serial Monitor на этом COM-порте и повторите.")
    sys.exit(1)

ser = result["ser"]
print(f"OPEN OK on {PORT}")
time.sleep(1)
ser.reset_input_buffer()

def read_for(sec: float) -> dict | None:
    buf = ""
    best = None
    deadline = time.time() + sec
    while time.time() < deadline:
        if ser.in_waiting:
            buf += ser.read(ser.in_waiting).decode("utf-8", errors="replace")
            while "\n" in buf:
                line, buf = buf.split("\n", 1)
                line = line.strip()
                if not line:
                    continue
                print("RX:", line[:400])
                if not line.startswith("{"):
                    continue
                o = json.loads(line)
                if o.get("src") == "nav":
                    print("WARN: старая pico2_nav — прошейте sensor node UF2")
                    ser.close()
                    sys.exit(3)
                if o.get("t") == "pico_sensor_status" or o.get("src") == "pico2":
                    best = o
                    m = o["p"]["sensors"]["magnetometer"]
                    if m.get("present"):
                        return o
        else:
            time.sleep(0.05)
    return best

ser.write(b"mag_init\n")
ser.flush()
final = read_for(3.0)
for _ in range(6):
    ser.write(b"mag_status\n")
    ser.flush()
    got = read_for(2.0)
    if got:
        final = got
        m = got["p"]["sensors"]["magnetometer"]
        if m.get("present"):
            break
        if m.get("status") not in ("scanning",):
            break
ser.close()
if not final:
    print("TIMEOUT: нет ответа — прошейте UF2, LED должен мигать")
    sys.exit(1)
m = final["p"]["sensors"]["magnetometer"]
print("=== magnetometer ===")
for k in (
    "present", "ok", "status", "address", "bus",
    "x_uT", "y_uT", "z_uT", "magnitude_uT",
    "temperature_c", "samples", "read_errors", "age_ms",
):
    print(f"  {k}: {m.get(k)}")
sys.exit(0 if m.get("present") else 2)
