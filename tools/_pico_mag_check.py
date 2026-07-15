import json
import sys
import threading
import time

import serial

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
    print(f"FAIL: open {PORT} hung >5s (driver/port stuck)")
    sys.exit(1)
if result["err"]:
    print(f"FAIL: {result['err']}")
    sys.exit(1)

ser = result["ser"]
print(f"OPEN OK on {PORT}")
time.sleep(2)
ser.reset_input_buffer()
ser.write(b"mag_status\n")
ser.flush()
buf = ""
deadline = time.time() + 12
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
            if o.get("t") == "pico_sensor_status" or o.get("src") == "pico2":
                m = o["p"]["sensors"]["magnetometer"]
                print("=== CJMCU-90393 ===")
                for k in (
                    "present", "ok", "status", "address", "bus",
                    "x_uT", "y_uT", "z_uT", "magnitude_uT",
                    "temperature_c", "samples", "read_errors", "age_ms",
                ):
                    print(f"  {k}: {m.get(k)}")
                ser.close()
                sys.exit(0 if m.get("present") else 2)
            if o.get("src") == "nav":
                print("WARN: pico2_nav firmware, need sensor node UF2")
                ser.close()
                sys.exit(3)
    else:
        time.sleep(0.05)
ser.close()
print("TIMEOUT: no pico_sensor_status")
sys.exit(1)
