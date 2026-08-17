#!/usr/bin/env python3
"""Focused source guards for compact Commander -> TX navigation telemetry."""

import json
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
CMD_APP = (ROOT / "commander/src/app.cpp").read_text(encoding="utf-8")
CMD_HEADER = (ROOT / "commander/include/app.h").read_text(encoding="utf-8")
CMD_UI = (ROOT / "commander/data/app.js").read_text(encoding="utf-8")
TX_APP = (ROOT / "transmitter/src/app.cpp").read_text(encoding="utf-8")
TX_ROUTER = (ROOT / "transmitter/src/gateway_router.cpp").read_text(encoding="utf-8")
TX_HEADER = (ROOT / "transmitter/include/gateway_router.h").read_text(encoding="utf-8")
TX_UI = (ROOT / "transmitter/data/app.js").read_text(encoding="utf-8")


def _function(source: str, name: str) -> str:
    start = source.index(name)
    end = source.index("\nvoid App::", start + len(name))
    return source[start:end]


def test_compact_packets_are_mtu_checked_and_worst_case_fits() -> None:
    gps = _function(CMD_APP, "void App::sendNavigationGpsCompact()")
    imu = _function(CMD_APP, "void App::sendNavigationImuCompact()")
    for body, kind in ((gps, "ng"), (imu, "ni")):
        assert "measureJson(doc)" in body
        assert "kMaxLoraPacketBytes" in body
        assert f'sendJsonLine(doc, "{kind}", false)' in body
        assert "noteNavOutSuccess" in body or "noteNavOutDrop" in body
        assert "packet_too_large" in body

    # Mirrors maximum-length unassigned hardware identity and wide numeric values.
    ng = {
        "v": 1,
        "t": "ng",
        "hid": "H" * 39,
        "src": "navbus",
        "f": True,
        "fix": 3,
        "sats": 255,
        "q": 4294967295,
        "u": 4294967295,
        "a": 4294967295,
        "lat": -89.123456789,
        "lon": -179.123456789,
    }
    ni = {
        "v": 1,
        "t": "ni",
        "hid": "H" * 39,
        "ok": True,
        "a": 4294967295,
        "r": -180.12345,
        "p": -180.12345,
        "y": 359.12345,
    }
    assert len(json.dumps(ng, separators=(",", ":"))) <= 220
    assert len(json.dumps(ni, separators=(",", ":"))) <= 220


def test_gps_packet_never_emits_zero_zero_or_coordinates_without_fix() -> None:
    gps = _function(CMD_APP, "void App::sendNavigationGpsCompact()")
    assert "(nav.lat != 0.0 || nav.lon != 0.0)" in gps
    assert "(gps.lat != 0.0 || gps.lon != 0.0)" in gps
    assert gps.index('doc["f"] = true') < gps.index('doc["lat"] = nav.lat')
    assert 'doc["lat"] = 0' not in gps
    assert 'doc["lon"] = 0' not in gps


def test_imu_packet_and_cadence_do_not_depend_on_gps() -> None:
    imu = _function(CMD_APP, "void App::sendNavigationImuCompact()")
    cadence = _function(CMD_APP, "void App::maybeSendRuntimeSnapshots()")
    assert "GpsUartStatus" not in imu
    assert "gps_uart_" not in imu
    assert 'doc["ok"] = nav.imu_ok' in imu
    assert "kNavFullFallbackIntervalMs = 30000" in CMD_HEADER
    assert "consumeTelemetrySlot" in cadence
    assert "next_nav_compact_is_imu_ = !next_nav_compact_is_imu_" in cadence
    # Compact TLM is offered before connected/quiet gates (control replies stay separate).
    assert cadence.index("consumeTelemetrySlot") < cadence.index(
        "if (!isTransmitterConnected()) return;"
    )
    assert "tlm_ratio" in CMD_HEADER or "TlmRatioId" in CMD_HEADER


def test_tx_allows_maps_and_counts_all_nav_air_kinds() -> None:
    assert 'typeIs(type, "ng", nullptr) || typeIs(type, "ni", nullptr)' in TX_ROUTER
    for kind in ("gps_compact", "imu_compact", "full_fallback"):
        assert f'p["packet_kind"] = "{kind}"' in TX_ROUTER
    for counter in (
        "nav_gps_forwarded_count",
        "nav_imu_forwarded_count",
        "nav_full_forwarded_count",
    ):
        assert counter in TX_HEADER
        assert counter in TX_APP
        assert counter in TX_UI


def test_new_nav_paths_remain_telemetry_only() -> None:
    start = CMD_APP.index("void App::sendNavigationGpsCompact()")
    end = CMD_APP.index("\nvoid App::sendFlightControllerSnapshot", start)
    new_paths = CMD_APP[start:end]
    for forbidden in (
        "sendManualControl",
        "sendDoSetServo",
        "sendDoMotorTest",
        "PARAM_SET",
        "throttle",
        "servo",
        "motor",
    ):
        assert forbidden not in new_paths
    assert "outgoing_lora" in CMD_UI
    assert "physical_output" not in new_paths
