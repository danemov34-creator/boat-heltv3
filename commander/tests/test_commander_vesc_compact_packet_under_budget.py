#!/usr/bin/env python3
"""Validate compact LoRa vt JSON stays under budget (~180 soft core / 220 hard MTU)."""

from __future__ import annotations

import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))

from vesc_compact_packet import build_compact_vt, expand_vt_for_argo

BUDGET_SOFT = 180
BUDGET_MTU = 220


def test_core_fill_compact_under_soft_budget() -> None:
    """Core fillCompactVt fields (no mid/hid/ts) should stay under ~180B."""
    obj = build_compact_vt(mid=None, hid=None)
    raw = json.dumps(obj, separators=(",", ":")).encode("utf-8")
    assert len(raw) < BUDGET_SOFT, f"core vt is {len(raw)}B, want < {BUDGET_SOFT}: {raw!r}"


def test_commander_like_packet_under_mtu() -> None:
    """Mirrors App::sendVescTelemetrySnapshot after size-conscious mid/hid."""
    obj = build_compact_vt(
        gateway_id="VG-001",
        vehicle_id="BOAT-001",
        mid="v12345",
        hid="E5F60718",  # last 8 of hardware uid
        ble=True,
        cfg=True,
        fault=15,
    )
    raw = json.dumps(obj, separators=(",", ":")).encode("utf-8")
    assert len(raw) <= BUDGET_MTU, f"full vt is {len(raw)}B, want <= {BUDGET_MTU}: {raw!r}"
    assert len(raw) < BUDGET_SOFT + 40, f"full vt unexpectedly large: {len(raw)}B"


def test_expand_maps_compact_keys() -> None:
    obj = build_compact_vt(duty=0.5, ib=1.25, im=2.5, pin=100.0, fault=3, mid=None, hid=None)
    expanded = expand_vt_for_argo(obj)
    assert expanded["t"] == "vesc_telemetry"
    p = expanded["p"]
    assert abs(p["duty"] - 0.5) < 1e-6
    assert p["battery_current"] == 1.25
    assert p["iin"] == 1.25
    assert p["imotor"] == 2.5
    assert p["pin"] == 100.0
    assert p["fault_code"] == 3
    assert p["safety"]["motor_control_allowed"] is False


if __name__ == "__main__":
    test_core_fill_compact_under_soft_budget()
    test_commander_like_packet_under_mtu()
    test_expand_maps_compact_keys()
    print("ok")
