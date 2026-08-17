#!/usr/bin/env python3
"""Host helpers: build compact LoRa `vt` packets (mirrors VescTelemetryUartLink::fillCompactVt)."""

from __future__ import annotations

import json
from typing import Any


def build_compact_vt(
    *,
    gateway_id: str | None = "VG-001",
    vehicle_id: str | None = "BOAT-001",
    seq: int = 1,
    vin: float = 48.2,
    ib: float = 12.5,
    im: float = 40.0,
    pin: float = 600.0,
    duty: float = 0.35,
    erpm: int = 12000,
    temp_mos: float = 42.0,
    temp_motor: float = 38.0,
    fault: int = 0,
    ble: bool | None = None,
    cfg: bool | None = None,
    mid: str | None = "vt1",
    hid: str | None = None,
    ts: int | None = None,
    include_zeros: bool = False,
) -> dict[str, Any]:
    """Build a compact vt object matching Commander LoRa fields."""
    obj: dict[str, Any] = {"v": 1, "t": "vt"}
    if gateway_id:
        obj["id"] = gateway_id
    if vehicle_id:
        obj["vid"] = vehicle_id
    if seq:
        obj["seq"] = seq
    if include_zeros or vin:
        obj["vin"] = vin
    obj["ib"] = ib
    obj["im"] = im
    if include_zeros or pin:
        obj["p"] = pin
    obj["du"] = int(round(duty * 1000.0))
    obj["erpm"] = erpm
    if include_zeros or temp_mos:
        obj["tf"] = temp_mos
    if include_zeros or temp_motor:
        obj["tm"] = temp_motor
    obj["f"] = fault
    if mid:
        obj["mid"] = mid
    if hid:
        obj["hid"] = hid
    if ts is not None:
        obj["ts"] = ts
    if ble:
        obj["ble"] = 1
    if cfg:
        obj["cfg"] = 1
    return obj


def compact_vt_json_bytes(obj: dict[str, Any] | None = None, **kwargs: Any) -> bytes:
    packet = obj if obj is not None else build_compact_vt(**kwargs)
    return json.dumps(packet, separators=(",", ":"), ensure_ascii=True).encode("utf-8")


def expand_vt_for_argo(lora_msg: dict[str, Any]) -> dict[str, Any]:
    """Mirror transmitter gateway_router compact vt → vesc_telemetry mapping."""
    p: dict[str, Any] = {
        "schema_version": 1,
        "partial": True,
        "safety": {"control_allowed": False, "motor_control_allowed": False},
    }
    if "id" in lora_msg:
        p["gateway_id"] = lora_msg["id"]
    if "vid" in lora_msg:
        p["vehicle_id"] = lora_msg["vid"]
    if "seq" in lora_msg:
        p["seq"] = lora_msg["seq"]
    if "vin" in lora_msg:
        p["vin"] = lora_msg["vin"]
    if "ib" in lora_msg:
        p["iin"] = lora_msg["ib"]
        p["battery_current"] = lora_msg["ib"]
    if "im" in lora_msg:
        p["imotor"] = lora_msg["im"]
        p["motor_current"] = lora_msg["im"]
    if "p" in lora_msg and not isinstance(lora_msg["p"], dict):
        p["pin"] = lora_msg["p"]
        p["input_power"] = lora_msg["p"]
    if "du" in lora_msg:
        p["duty"] = float(lora_msg["du"]) / 1000.0
    if "erpm" in lora_msg:
        p["erpm"] = lora_msg["erpm"]
    if "tf" in lora_msg:
        p["temp_mos"] = lora_msg["tf"]
    if "tm" in lora_msg:
        p["temp_motor"] = lora_msg["tm"]
    if "f" in lora_msg:
        p["fault"] = lora_msg["f"]
        p["fault_code"] = lora_msg["f"]
    if "ble" in lora_msg:
        p["ble"] = lora_msg["ble"]
    if "cfg" in lora_msg:
        p["cfg"] = lora_msg["cfg"]
    return {"v": 1, "t": "vesc_telemetry", "p": p}
