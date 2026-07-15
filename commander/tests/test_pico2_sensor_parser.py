#!/usr/bin/env python3
"""CMD-side pico_sensor_status parser tests (mirrors Pico2SensorLink logic)."""

from __future__ import annotations

import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SAMPLES = ROOT / "docs" / "export_for_argo" / "samples"


def parse_pico_sensor_status(line: str) -> dict | None:
    if not line or line[0] != "{":
        return None
    obj = json.loads(line)
    if obj.get("t") != "pico_sensor_status":
        return None
    p = obj.get("p") or {}
    sensors = p.get("sensors") or {}
    mag = sensors.get("magnetometer")
    if mag is None:
        return None
    return {
        "node_id": p.get("node_id", ""),
        "magnetometer": {
            "present": bool(mag.get("present", False)),
            "ok": bool(mag.get("ok", False)),
            "status": mag.get("status", "pico2_not_seen"),
            "used_for_heading": False,
            "used_for_control": False,
            "x_uT": mag.get("x_uT"),
            "y_uT": mag.get("y_uT"),
            "z_uT": mag.get("z_uT"),
            "magnitude_uT": mag.get("magnitude_uT"),
            "read_errors": mag.get("read_errors", 0),
        },
    }


def magnetometer_from_passport(obj: dict) -> dict | None:
    if obj.get("t") != "passport_snapshot":
        return None
    p = obj.get("p") or {}
    sensor_status = p.get("sensor_status") or {}
    return sensor_status.get("magnetometer")


def magnetometer_from_vehicle_status(obj: dict) -> dict | None:
    if obj.get("t") != "vehicle_status":
        return None
    p = obj.get("p") or {}
    return p.get("magnetometer")


def test_parse_detected() -> None:
    line = (SAMPLES / "pico_sensor_status_mlx90393_detected.synthetic.jsonl").read_text(encoding="utf-8").strip()
    parsed = parse_pico_sensor_status(line)
    assert parsed is not None
    mag = parsed["magnetometer"]
    assert mag["present"] is True
    assert mag["status"] == "ok"
    assert mag["used_for_heading"] is False
    assert mag["used_for_control"] is False


def test_parse_not_detected() -> None:
    line = (SAMPLES / "pico_sensor_status_mlx90393_not_detected.synthetic.jsonl").read_text(encoding="utf-8").strip()
    parsed = parse_pico_sensor_status(line)
    assert parsed is not None
    assert parsed["magnetometer"]["status"] == "not_detected"


def test_missing_fields_no_crash() -> None:
    minimal = json.dumps({"v": 1, "t": "pico_sensor_status", "p": {"sensors": {"magnetometer": {}}}})
    parsed = parse_pico_sensor_status(minimal)
    assert parsed is not None
    assert parsed["magnetometer"]["present"] is False
    assert parsed["magnetometer"]["status"] == "pico2_not_seen"


def test_pico2_not_seen_vehicle_status() -> None:
    line = (SAMPLES / "vehicle_status_mlx90393_pico2_not_seen.synthetic.jsonl").read_text(encoding="utf-8").strip()
    obj = json.loads(line)
    mag = magnetometer_from_vehicle_status(obj)
    assert mag is not None
    assert mag["status"] == "pico2_not_seen"
    assert mag["present"] is False


def test_passport_includes_magnetometer() -> None:
    line = (SAMPLES / "passport_snapshot_mlx90393_pico2_detected.synthetic.jsonl").read_text(encoding="utf-8").strip()
    obj = json.loads(line)
    mag = magnetometer_from_passport(obj)
    assert mag is not None
    assert mag["sensor_node"]["type"] == "pico2"
    assert mag["used_for_heading"] is False
    sensors = obj["p"].get("sensors") or {}
    assert sensors.get("compass") == "not_integrated"


def test_no_heading_control_integration() -> None:
    for name in (
        "passport_snapshot_mlx90393_pico2_detected.synthetic.jsonl",
        "vehicle_status_mlx90393_pico2_detected.synthetic.jsonl",
    ):
        obj = json.loads((SAMPLES / name).read_text(encoding="utf-8").strip())
        blob = json.dumps(obj)
        assert "heading_ready" not in blob
        assert '"used_for_heading": true' not in blob
        assert '"used_for_control": true' not in blob


def main() -> int:
    tests = [
        test_parse_detected,
        test_parse_not_detected,
        test_missing_fields_no_crash,
        test_pico2_not_seen_vehicle_status,
        test_passport_includes_magnetometer,
        test_no_heading_control_integration,
    ]
    for fn in tests:
        fn()
        print(f"PASS {fn.__name__}")
    print(f"\n{len(tests)}/{len(tests)} tests passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
