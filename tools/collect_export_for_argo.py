#!/usr/bin/env python3
"""Collect hardware JSON Lines samples for docs/export_for_argo/samples/."""

from __future__ import annotations

import json
import sys
import time
from pathlib import Path

import serial

ROOT = Path(__file__).resolve().parents[1]
EXPORT = ROOT / "docs" / "export_for_argo" / "samples"


def send(ser: serial.Serial, obj: dict) -> None:
    line = json.dumps(obj, separators=(",", ":")) + "\n"
    ser.write(line.encode("utf-8"))
    ser.flush()


def read_messages(ser: serial.Serial, timeout: float, want: set[str] | None = None) -> list[dict]:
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
                if not line or not line.startswith("{"):
                    continue
                try:
                    obj = json.loads(line)
                except json.JSONDecodeError:
                    continue
                got.append(obj)
                if want and obj.get("t") in want:
                    return got
        else:
            time.sleep(0.05)
    return got


def save_one(path: Path, obj: dict, meta: dict | None = None) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    if meta:
        obj = {**obj, "_meta": meta}
    path.write_text(json.dumps(obj, ensure_ascii=False) + "\n", encoding="utf-8")


def save_lines(path: Path, objs: list[dict], meta: dict | None = None) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    lines = []
    for obj in objs:
        if meta:
            obj = {**obj, "_meta": meta}
        lines.append(json.dumps(obj, ensure_ascii=False))
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main() -> int:
    port = sys.argv[1] if len(sys.argv) > 1 else "COM6"
    meta = {"sample_type": "hardware", "collected_at": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())}

    ser = serial.Serial(port, 115200, timeout=0.2)
    print(f"Collecting from {port} -> {EXPORT}")
    time.sleep(0.5)
    # Drain boot traffic (gateway_hello, gateway_status, tx_heartbeat)
    boot_msgs = read_messages(ser, 2.5)
    ghello = next((m for m in boot_msgs if m.get("t") == "gateway_hello"), None)
    if ghello:
        save_one(EXPORT / "gateway_hello.hardware.jsonl", ghello, meta)
        print("  gateway_hello.hardware.jsonl (boot)")
    gstatus = next((m for m in boot_msgs if m.get("t") == "gateway_status"), None)
    if gstatus:
        save_one(EXPORT / "gateway_status.hardware.jsonl", gstatus, meta)
        print("  gateway_status.hardware.jsonl (boot)")
    try:
        send(
            ser,
            {
                "v": 1,
                "src": "nsu",
                "dst": "tx",
                "t": "nsu_hello",
                "mid": "exp-hello-1",
                "p": {"client": "ARGO", "client_version": "m17.1", "contract": "nsu_gateway_v1"},
            },
        )
        msgs = read_messages(ser, 8, {"gateway_hello"})
        hello = next((m for m in msgs if m.get("t") == "gateway_hello" and m.get("ack") == "exp-hello-1"), None)
        if hello:
            save_one(EXPORT / "gateway_hello.hardware.jsonl", hello, meta)
            print("  gateway_hello.hardware.jsonl (handshake)")

        send(
            ser,
            {
                "v": 1,
                "src": "nsu",
                "dst": "tx",
                "t": "nsu_heartbeat",
                "mid": "exp-hb-1",
                "p": {"client": "ARGO"},
            },
        )
        msgs = read_messages(ser, 8, {"tx_heartbeat"})
        hb = next((m for m in msgs if m.get("t") == "tx_heartbeat" and m.get("ack") == "exp-hb-1"), None)
        if hb:
            save_one(EXPORT / "tx_heartbeat.hardware.jsonl", hb, meta)
            print("  tx_heartbeat.hardware.jsonl")

        send(ser, {"v": 1, "src": "nsu", "dst": "tx", "t": "get_links", "mid": "exp-links-1", "p": {}})
        msgs = read_messages(ser, 8, {"links_snapshot"})
        snap = next((m for m in msgs if m.get("t") == "links_snapshot"), None)
        if snap:
            save_one(EXPORT / "links_snapshot_auto.hardware.jsonl", snap, meta)
            print("  links_snapshot_auto.hardware.jsonl")

        send(
            ser,
            {
                "v": 1,
                "src": "nsu",
                "dst": "tx",
                "t": "set_link_policy",
                "mid": "exp-pol-1",
                "p": {"mode": "MANUAL", "primary": "lora_heltec", "backup": "nrf24_stub"},
            },
        )
        msgs = read_messages(ser, 8, {"link_policy_ack"})
        ack = next((m for m in msgs if m.get("t") == "link_policy_ack"), None)
        if ack:
            save_one(EXPORT / "link_policy_ack_manual_lora.hardware.jsonl", ack, meta)
            print("  link_policy_ack_manual_lora.hardware.jsonl")

        send(
            ser,
            {
                "v": 1,
                "src": "nsu",
                "dst": "BOAT-001",
                "t": "ping",
                "mid": "exp-ping-1",
                "p": {"link": "lora_heltec"},
                "link_policy": "manual",
                "link": "lora_heltec",
            },
        )
        msgs = read_messages(ser, 15)
        pong = next((m for m in msgs if m.get("t") == "pong"), None)
        timeout = next((m for m in msgs if m.get("t") == "error" and m.get("reason") == "ping_timeout"), None)
        veh = [m for m in msgs if m.get("t") == "vehicle_seen"][:3]
        if pong:
            save_one(EXPORT / "ping_pong_lora.hardware.jsonl", pong, meta)
            print("  ping_pong_lora.hardware.jsonl")
        elif timeout:
            save_one(EXPORT / "ping_pong_lora.hardware.jsonl", timeout, {**meta, "note": "ping_timeout"})
            print("  ping_pong_lora.hardware.jsonl (ping_timeout)")
        elif veh:
            save_lines(EXPORT / "ping_pong_lora.hardware.jsonl", veh[:1], {**meta, "note": "no_pong; vehicle_seen during ping wait"})
            print("  ping_pong_lora.hardware.jsonl (vehicle_seen only)")

        send(
            ser,
            {
                "v": 1,
                "src": "nsu",
                "dst": "tx",
                "t": "set_link_config",
                "mid": "exp-pwr-1",
                "p": {"link": "lora_heltec", "tx_power_dbm": 17},
            },
        )
        msgs = read_messages(ser, 8, {"link_config_ack"})
        cfg = next((m for m in msgs if m.get("t") == "link_config_ack"), None)
        if cfg:
            save_one(EXPORT / "link_config_ack_power_17.hardware.jsonl", cfg, meta)
            print("  link_config_ack_power_17.hardware.jsonl")

        send(
            ser,
            {
                "v": 1,
                "src": "nsu",
                "dst": "tx",
                "t": "get_link_history",
                "mid": "exp-hist-1",
                "p": {"link": "lora_heltec"},
            },
        )
        msgs = read_messages(ser, 8, {"link_history"})
        hist = next((m for m in msgs if m.get("t") == "link_history"), None)
        if hist:
            save_one(EXPORT / "link_history_lora.hardware.jsonl", hist, meta)
            print("  link_history_lora.hardware.jsonl")

        send(
            ser,
            {
                "v": 1,
                "src": "nsu",
                "dst": "tx",
                "t": "set_link_config",
                "mid": "exp-stub-1",
                "p": {"link": "nrf24_stub", "tx_power_dbm": 17},
            },
        )
        msgs = read_messages(ser, 8, {"link_config_ack"})
        stub = next((m for m in msgs if m.get("t") == "link_config_ack"), None)
        if stub:
            save_one(EXPORT / "unsupported_capability_stub.hardware.jsonl", stub, meta)
            print("  unsupported_capability_stub.hardware.jsonl")

        send(ser, {"v": 1, "src": "nsu", "dst": "BOAT-001", "t": "mc", "mid": "unsafe-001", "p": {"thr": 1, "str": 0}})
        msgs = read_messages(ser, 8, {"command_rejected"})
        rej = next((m for m in msgs if m.get("t") == "command_rejected"), None)
        if rej:
            save_one(EXPORT / "command_rejected_manual_control.hardware.jsonl", rej, meta)
            print("  command_rejected_manual_control.hardware.jsonl")

        ser.close()
        time.sleep(1)
        ser = serial.Serial(port, 115200, timeout=0.2)
        send(ser, {"v": 1, "src": "nsu", "dst": "tx", "t": "get_links", "mid": "exp-reconnect-1", "p": {}})
        msgs = read_messages(ser, 8, {"links_snapshot"})
        recon = next((m for m in msgs if m.get("t") == "links_snapshot"), None)
        if recon:
            save_one(EXPORT / "reconnect_get_links.hardware.jsonl", recon, meta)
            print("  reconnect_get_links.hardware.jsonl")

        # Listen for unsolicited vehicle_seen
        send(ser, {"v": 1, "src": "nsu", "dst": "tx", "t": "get_links", "mid": "exp-veh-1", "p": {}})
        msgs = read_messages(ser, 5)
        seen = [m for m in msgs if m.get("t") == "vehicle_seen"][:3]
        if seen:
            save_lines(EXPORT / "vehicle_heartbeat.hardware.jsonl", seen, meta)
            print("  vehicle_heartbeat.hardware.jsonl")
    finally:
        ser.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
