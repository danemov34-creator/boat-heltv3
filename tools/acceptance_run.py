#!/usr/bin/env python3
"""One-session hardware acceptance runner for LinkManager."""

from __future__ import annotations

import json
import sys
import time
from pathlib import Path

import serial

PORT = sys.argv[1] if len(sys.argv) > 1 else "COM6"
ROOT = Path(__file__).resolve().parents[1]
SAMPLES = ROOT / "docs" / "testing" / "samples"


def send(ser: serial.Serial, obj: dict) -> None:
    line = json.dumps(obj, separators=(",", ":")) + "\n"
    print(">>", line.strip())
    ser.write(line.encode("utf-8"))
    ser.flush()


def read_until(
    ser: serial.Serial,
    timeout: float = 8.0,
    want_types: set[str] | None = None,
    save_path: Path | None = None,
) -> list[dict]:
    deadline = time.time() + timeout
    buf = ""
    got: list[dict] = []
    while time.time() < deadline:
        chunk = ser.read(4096)
        if chunk:
            buf += chunk.decode("utf-8", errors="replace")
            while "\n" in buf:
                line, buf = buf.split("\n", 1)
                line = line.strip()
                if not line:
                    continue
                if not line.startswith("{"):
                    print("[raw]", line)
                    continue
                try:
                    obj = json.loads(line)
                except json.JSONDecodeError:
                    print("[badjson]", line)
                    continue
                print(json.dumps(obj, indent=2, ensure_ascii=False))
                got.append(obj)
                t = obj.get("t")
                if save_path and (want_types is None or t in want_types):
                    save_path.parent.mkdir(parents=True, exist_ok=True)
                    save_path.write_text(json.dumps(obj, ensure_ascii=False) + "\n", encoding="utf-8")
                    print(f"--- saved {save_path} ---")
                    if want_types:
                        return got
        else:
            time.sleep(0.05)
    return got


def main() -> int:
    SAMPLES.mkdir(parents=True, exist_ok=True)
    ser = serial.Serial(PORT, 115200, timeout=0.2)
    print(f"Opened {PORT}")
    time.sleep(0.5)
    try:
        send(ser, {"v": 1, "src": "nsu", "dst": "tx", "t": "get_links", "mid": "acc-links-1", "p": {}})
        read_until(ser, 8, {"links_snapshot"}, SAMPLES / "links_snapshot_real.jsonl")

        send(
            ser,
            {
                "v": 1,
                "src": "nsu",
                "dst": "tx",
                "t": "set_link_policy",
                "mid": "acc-pol-1",
                "p": {"mode": "MANUAL", "primary": "lora_heltec", "backup": "nrf24_stub"},
            },
        )
        read_until(ser, 8, {"link_policy_ack"}, SAMPLES / "link_policy_ack_manual_lora.jsonl")
        time.sleep(0.3)
        send(ser, {"v": 1, "src": "nsu", "dst": "tx", "t": "get_links", "mid": "acc-links-2", "p": {}})
        read_until(ser, 8, {"links_snapshot"})

        send(
            ser,
            {
                "v": 1,
                "src": "nsu",
                "dst": "BOAT-001",
                "t": "ping",
                "mid": "acc-ping-1",
                "p": {"link": "lora_heltec"},
                "link_policy": "manual",
                "link": "lora_heltec",
            },
        )
        ping = read_until(ser, 15)
        pong = next((o for o in ping if o.get("t") == "pong"), None)
        if pong:
            (SAMPLES / "ping_pong_lora_real.jsonl").write_text(
                json.dumps(pong, ensure_ascii=False) + "\n", encoding="utf-8"
            )
            print("--- saved ping_pong ---")
        else:
            note = {"note": "no_pong_within_timeout", "responses": ping}
            (SAMPLES / "ping_pong_lora_real.jsonl").write_text(
                json.dumps(note, ensure_ascii=False) + "\n", encoding="utf-8"
            )
            print("--- saved ping timeout note ---")

        send(
            ser,
            {
                "v": 1,
                "src": "nsu",
                "dst": "tx",
                "t": "set_link_config",
                "mid": "acc-pwr-1",
                "p": {"link": "lora_heltec", "tx_power_dbm": 17},
            },
        )
        read_until(ser, 8, {"link_config_ack"}, SAMPLES / "link_config_ack_power_17.jsonl")

        send(
            ser,
            {
                "v": 1,
                "src": "nsu",
                "dst": "tx",
                "t": "get_link_history",
                "mid": "acc-hist-1",
                "p": {"link": "lora_heltec"},
            },
        )
        read_until(ser, 8, {"link_history"}, SAMPLES / "link_history_lora_real.jsonl")

        send(
            ser,
            {
                "v": 1,
                "src": "nsu",
                "dst": "tx",
                "t": "set_link_config",
                "mid": "acc-stub-1",
                "p": {"link": "nrf24_stub", "tx_power_dbm": 17},
            },
        )
        read_until(ser, 8, {"link_config_ack"}, SAMPLES / "stub_config_rejected.jsonl")

        send(
            ser,
            {"v": 1, "src": "nsu", "dst": "BOAT-001", "t": "mc", "mid": "unsafe-001", "p": {"thr": 1, "str": 0}},
        )
        read_until(ser, 8, {"command_rejected", "error"}, SAMPLES / "unsafe_control_rejected.jsonl")

        ser.close()
        time.sleep(1)
        ser = serial.Serial(PORT, 115200, timeout=0.2)
        send(ser, {"v": 1, "src": "nsu", "dst": "tx", "t": "get_links", "mid": "acc-links-3", "p": {}})
        read_until(ser, 8, {"links_snapshot"})
    finally:
        ser.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
