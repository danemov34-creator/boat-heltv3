#!/usr/bin/env python3
"""Regression guards for ELRS-style TLM ratio NAV scheduling."""

from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
APP_CPP = (ROOT / "commander/src/app.cpp").read_text(encoding="utf-8")
APP_H = (ROOT / "commander/include/app.h").read_text(encoding="utf-8")
TLM_H = (ROOT / "common/argo_common/include/tlm_ratio.h").read_text(encoding="utf-8")
WEB = (ROOT / "commander/src/web_server.cpp").read_text(encoding="utf-8")
UI = (ROOT / "commander/data/app.js").read_text(encoding="utf-8")


def test_tlm_ratio_header_defines_elrs_denoms() -> None:
    for token in ("Off", "OneTo2", "OneTo4", "OneTo8", "OneTo16", "OneTo32", "OneTo64", "Std"):
        assert token in TLM_H
    assert "kTlmLinkSlotMs = 250" in TLM_H
    assert 'return "1:8"' in TLM_H
    assert "m19_loopback ? 8 : 4" in TLM_H


def test_scheduler_uses_tlm_slots_not_fixed_compact_interval() -> None:
    start = APP_CPP.index("void App::maybeSendRuntimeSnapshots()")
    end = APP_CPP.index("\nbool App::m19ShouldDeferUnsolicitedTx()", start)
    body = APP_CPP[start:end]
    assert "consumeTelemetrySlot" in body
    assert "sendNavigationGpsCompact" in body
    assert "sendNavigationImuCompact" in body
    assert "kNavCompactIntervalMs" not in body
    assert "kM19NavCompactIntervalMs" not in body
    assert "elrs_tlm_ratio" in APP_CPP or "elrs_tlm_ratio_ng_ni" in APP_CPP


def test_api_and_ui_expose_ratio_setting() -> None:
    assert "/api/nav/tlm-ratio" in WEB
    assert "setTlmRatioFromJson" in APP_H
    assert "tlm-ratio-apply" in UI
    assert "tlmRatioSelect" in UI
    assert "NO_TLM" in UI
