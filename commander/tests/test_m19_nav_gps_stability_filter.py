#!/usr/bin/env python3
"""Source guards for M19.NAV_GPS_IMU_STABILITY_FILTER.1."""

from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
APP = (ROOT / "commander/src/app.cpp").read_text(encoding="utf-8")
NAVBUS = (ROOT / "commander/src/navbus_link.cpp").read_text(encoding="utf-8")
NAVBUS_TYPES = (ROOT / "commander/include/navbus_types.h").read_text(encoding="utf-8")
ROUTER = (ROOT / "transmitter/src/gateway_router.cpp").read_text(encoding="utf-8")
NAV_SOURCE = (
    ROOT / "navigation/esp32_troyka_imu/src/navbus_out.cpp"
).read_text(encoding="utf-8")


def _navigation_snapshot_body() -> str:
    start = APP.index("void App::sendNavigationSnapshot")
    end = APP.index("\nvoid App::sendFlightControllerSnapshot", start)
    return APP[start:end]


def test_navbus_valid_fix_has_priority_and_fallbacks_remain() -> None:
    body = _navigation_snapshot_body()
    nav = body.index("if (nav_fix_valid)")
    uart = body.index("else if (uart_fix_valid)")
    fc = body.index("else if (fc_fix_valid)")
    assert nav < uart < fc
    assert 'doc["src"] = "navbus"' in body
    assert 'doc["src"] = "uart"' in body
    assert 'doc["src"] = "fc_mavlink"' in body


def test_navbus_preserves_explicit_fix_and_source_freshness() -> None:
    for field in (
        "gps_has_fix",
        "gps_location_valid",
        "gps_seq",
        "gps_source_uptime_ms",
        "gps_age_ms",
    ):
        assert field in NAVBUS_TYPES
        assert field in NAVBUS
    for compact_field in ('dest["f"]', 'dest["q"]', 'dest["u"]', 'dest["a"]'):
        assert compact_field in NAVBUS


def test_invalid_fix_never_serializes_coordinates() -> None:
    body = _navigation_snapshot_body()
    assert "nav.gps_has_fix && nav.gps_location_valid" in body
    assert "gps.has_fix && gps.valid_location" in body
    assert 'doc["lat"] = nav.lat' in body
    assert 'doc["lat"] = gps.lat' in body
    serialize_tail = body[body.index("} else if (nav.connected)") : body.index("measureJson(doc)")]
    assert 'doc["lat"] =' not in serialize_tail
    assert 'doc["lon"] =' not in serialize_tail
    assert 'p["lat"] = gps.valid_location ? gps.lat : 0.0' not in NAV_SOURCE
    assert "if (valid_fix)" in NAV_SOURCE


def test_transmitter_forwards_metadata_and_rechecks_fix() -> None:
    for mapping in (
        'p["sequence"] = lora_msg["q"]',
        'p["source_uptime_ms"] = lora_msg["u"]',
        'p["age_ms"] = lora_msg["a"]',
        'p["has_fix"] = has_fix',
    ):
        assert mapping in ROUTER
    assert "coordinates_valid" in ROUTER
    assert "(latitude != 0.0 || longitude != 0.0)" in ROUTER


def test_compact_ng_ni_streams_are_split_by_sensor() -> None:
    lora_sources = APP + ROUTER
    assert 'doc["t"] = "ng"' in APP
    assert 'doc["t"] = "ni"' in APP
    gps_start = APP.index("void App::sendNavigationGpsCompact")
    imu_start = APP.index("void App::sendNavigationImuCompact")
    full_start = APP.index("void App::sendNavigationSnapshot", imu_start)
    gps_body = APP[gps_start:imu_start]
    imu_body = APP[imu_start:full_start]
    assert 'doc["lat"]' in gps_body
    assert 'doc["lon"]' in gps_body
    assert 'doc["r"]' not in gps_body
    assert 'doc["p"]' not in gps_body
    assert 'doc["y"]' not in gps_body
    assert 'doc["r"]' in imu_body
    assert 'doc["p"]' in imu_body
    assert 'doc["y"]' in imu_body
    assert "GpsUartStatus" not in imu_body
    assert 'typeIs(type, "ng", nullptr)' in ROUTER
    assert 'typeIs(type, "ni", nullptr)' in ROUTER


def test_heartbeat_metadata_stays_compact() -> None:
    start = APP.index("void App::sendVehicleHeartbeat")
    end = APP.index("\nvoid App::sendPong", start)
    heartbeat = APP[start:end]
    assert 'doc["mid"]' not in heartbeat
    assert 'if (!isIdentityAssigned()) doc["hid"]' in heartbeat
    assert 'dest["yaw"]' not in NAVBUS


def test_navigation_snapshot_avoids_redundant_mtu_cost() -> None:
    body = _navigation_snapshot_body()
    for redundant in (
        'doc["mid"]',
        'doc["ts"]',
        'doc["bus"]',
        'doc["hdop"]',
        'doc["alt"]',
        'doc["spd"]',
        'doc["hdg"]',
    ):
        assert redundant not in body

