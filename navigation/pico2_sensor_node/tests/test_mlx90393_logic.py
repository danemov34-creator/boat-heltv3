#!/usr/bin/env python3
"""Offline tests for MLX90393 Pico2 sensor logic (M.PICO2.SENSORS.MLX90393.1)."""

from __future__ import annotations

import json
import math
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
SAMPLES = ROOT / "docs" / "export_for_argo" / "samples"


def compute_magnitude_ut(x: float, y: float, z: float) -> float:
    return math.sqrt(x * x + y * y + z * z)


def test_magnitude_calculation() -> None:
    mag = compute_magnitude_ut(12.3, -4.5, 38.1)
    assert abs(mag - 40.3) < 0.2, f"expected ~40.3, got {mag}"


def test_detected_sample_schema() -> None:
    path = SAMPLES / "pico_sensor_status_mlx90393_detected.synthetic.jsonl"
    obj = json.loads(path.read_text(encoding="utf-8").strip())
    assert obj["t"] == "pico_sensor_status"
    assert obj["src"] == "pico2"
    mag = obj["p"]["sensors"]["magnetometer"]
    assert mag["present"] is True
    assert mag["ok"] is True
    assert mag["status"] == "ok"
    assert mag["used_for_heading"] is False
    assert mag["used_for_control"] is False
    assert "magnitude_uT" in mag


def test_not_detected_sample_schema() -> None:
    path = SAMPLES / "pico_sensor_status_mlx90393_not_detected.synthetic.jsonl"
    obj = json.loads(path.read_text(encoding="utf-8").strip())
    mag = obj["p"]["sensors"]["magnetometer"]
    assert mag["present"] is False
    assert mag["status"] == "not_detected"
    assert mag["used_for_heading"] is False


def test_raw_stream_disabled_by_default() -> None:
    """sensor_app default: mag_raw_enabled false — verified via sample types only."""
    detected = SAMPLES / "pico_sensor_status_mlx90393_detected.synthetic.jsonl"
    for line in detected.read_text(encoding="utf-8").splitlines():
        if not line.strip():
            continue
        obj = json.loads(line)
        assert obj.get("t") != "pico_mag_raw"


def main() -> int:
    tests = [
        test_magnitude_calculation,
        test_detected_sample_schema,
        test_not_detected_sample_schema,
        test_raw_stream_disabled_by_default,
    ]
    for fn in tests:
        fn()
        print(f"PASS {fn.__name__}")
    print(f"\n{len(tests)}/{len(tests)} tests passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
