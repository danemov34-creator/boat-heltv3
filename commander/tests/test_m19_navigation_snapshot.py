#!/usr/bin/env python3
"""Regression guards for compact NAV cadence under ELRS-style TLM ratio."""

from pathlib import Path


APP_CPP = Path(__file__).resolve().parents[1] / "src" / "app.cpp"


def test_m19_loopback_alternates_compact_nav_and_keeps_rare_full_fallback() -> None:
    source = APP_CPP.read_text(encoding="utf-8")
    function_start = source.index("void App::maybeSendRuntimeSnapshots()")
    function_end = source.index("\nbool App::m19ShouldDeferUnsolicitedTx()", function_start)
    function = source[function_start:function_end]

    assert "consumeTelemetrySlot" in function
    assert "sendNavigationGpsCompact();" in function
    assert "sendNavigationImuCompact();" in function
    assert "next_nav_compact_is_imu_ = !next_nav_compact_is_imu_;" in function
    assert "kNavFullFallbackIntervalMs" in function
    assert "sendNavigationSnapshot(nullptr);" in function
