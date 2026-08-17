#!/usr/bin/env python3
"""Static safety/MTU guards for the M19 Commander heartbeat."""

from pathlib import Path


CMD = Path(__file__).resolve().parents[1]
APP = (CMD / "src" / "app.cpp").read_text(encoding="utf-8")
TX_ROUTER = (
    CMD.parents[0] / "transmitter" / "src" / "gateway_router.cpp"
).read_text(encoding="utf-8")


def _function(name: str) -> str:
    start = APP.index(name)
    end = APP.index("\nvoid App::", start + len(name))
    return APP[start:end]


def test_m19_heartbeat_uses_one_hz_normal_interval() -> None:
    update = _function("void App::update()")
    heartbeat_gate = update[update.index("static unsigned long last_hb") : update.index("protocol_.setConnected")]
    assert "kVehicleHeartbeatIntervalMs" in heartbeat_gate
    assert "kM19SnapshotIntervalMs" not in heartbeat_gate


def test_heartbeat_is_compact_read_only_and_has_nav_summary() -> None:
    heartbeat = _function("void App::sendVehicleHeartbeat()")
    for token in ('doc["vid"]', 'doc["cid"]', 'doc["seq"]', 'doc["up"]', 'doc["fc"]', 'doc["po"] = false'):
        assert token in heartbeat
    assert "fillHeartbeatCompact" in heartbeat
    for forbidden in ("throttle", "PARAM_SET", "armVehicle", "setMotor"):
        assert forbidden not in heartbeat


def test_tx_forwards_compact_nav_and_physical_output_state() -> None:
    start = TX_ROUTER.index('if (typeIs(type, "veh_hb"')
    end = TX_ROUTER.index("\n  if (typeIs(type, \"pong\"", start)
    block = TX_ROUTER[start:end]
    assert 'p["compact_nav"].set(lora_msg["n"])' in block
    assert 'p["physical_output"]' in block
    assert 'p["commander_id"]' in block
