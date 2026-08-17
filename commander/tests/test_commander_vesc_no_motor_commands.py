#!/usr/bin/env python3
"""Safety scan: VESC UART adapter / App send paths must not contain motor commands."""

from __future__ import annotations

from pathlib import Path

CMD = Path(__file__).resolve().parents[1]
FORBIDDEN = (
    "COMM_SET_DUTY",
    "COMM_SET_CURRENT",
    "COMM_SET_RPM",
    "COMM_SET_POS",
    "COMM_SET_CURRENT_BRAKE",
    "sendMotorCommand",
    "set_duty(",
    "set_current(",
    "set_rpm(",
)

# Paths that must stay telemetry-only (allow listing forbidden tokens only as reject strings).
SCAN_FILES = [
    CMD / "src" / "vesc_telemetry_uart_link.cpp",
    CMD / "include" / "vesc_telemetry_uart_link.h",
    CMD / "include" / "vesc_types.h",
    CMD / "include" / "vesc_uart_config.h",
]


def _is_reject_context(line: str) -> bool:
    s = line.strip()
    if "reject" in s.lower() or "kReject" in s or "isRejected" in s:
        return True
    if s.startswith("//") or s.startswith("*") or s.startswith("/*"):
        return True
    # String literals used only for inbound reject matching.
    if s.startswith('"') and ("COMM_SET_" in s or "vesc_set_" in s or "set_duty" in s or "throttle" in s):
        return True
    if "rejected_motor" in s:
        return True
    return False


def test_no_motor_command_api_in_vesc_link() -> None:
    for path in SCAN_FILES:
        text = path.read_text(encoding="utf-8")
        for i, line in enumerate(text.splitlines(), 1):
            for token in FORBIDDEN:
                if token not in line:
                    continue
                if _is_reject_context(line):
                    continue
                raise AssertionError(f"{path.name}:{i} contains forbidden token {token!r}: {line.strip()}")


def test_app_vesc_send_path_is_vt_only() -> None:
    app = (CMD / "src" / "app.cpp").read_text(encoding="utf-8")
    # Locate sendVescTelemetrySnapshot and ensure it only emits vt / fillCompactVt.
    start = app.find("void App::sendVescTelemetrySnapshot")
    assert start >= 0, "sendVescTelemetrySnapshot missing"
    end = app.find("\nvoid App::", start + 1)
    block = app[start:end if end > start else start + 800]
    assert 'sendJsonLine(doc, "vt"' in block or "fillCompactVt" in block
    for token in ("COMM_SET_DUTY", "COMM_SET_CURRENT", "COMM_SET_RPM", "sendMotorCommand"):
        assert token not in block, f"send path contains {token}"


def test_web_ui_has_no_motor_buttons() -> None:
    js = (CMD / "data" / "app.js").read_text(encoding="utf-8")
    start = js.find("function renderVescTab")
    assert start >= 0
    end = js.find("\nfunction ", start + 1)
    block = js[start:end]
    for bad in ("set-duty", "set-current", "set-rpm", "throttle", "motor-cmd", "COMM_SET"):
        assert bad not in block.lower() or bad == "motor"  # allow text "motor commands"
    assert "vesc-refresh" in block
    assert "vesc-reset-stats" in block
    assert "data-action=\"vesc-set" not in block


if __name__ == "__main__":
    test_no_motor_command_api_in_vesc_link()
    test_app_vesc_send_path_is_vt_only()
    test_web_ui_has_no_motor_buttons()
    print("ok")
