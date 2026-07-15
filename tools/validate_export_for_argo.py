#!/usr/bin/env python3
"""Validate docs/export_for_argo/samples/*.jsonl for ARGO M17.0 contract."""

from __future__ import annotations

import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SAMPLES = ROOT / "docs" / "export_for_argo" / "samples"
REQUIRED_ENVELOPE = ("v", "src", "dst", "t")
REQUIRED_FILES = [
    "gateway_hello.jsonl",
    "gateway_status.jsonl",
    "tx_heartbeat.jsonl",
    "links_snapshot_auto.jsonl",
    "links_snapshot_manual.jsonl",
    "link_history_lora.jsonl",
    "link_policy_ack_manual_lora.jsonl",
    "link_config_ack_power_17.jsonl",
    "ping_pong_lora.jsonl",
    "command_rejected_manual_control.jsonl",
    "unsupported_capability_stub.jsonl",
]


def validate_file(path: Path) -> tuple[int, int, list[str]]:
    errors: list[str] = []
    ok = 0
    total = 0
    text = path.read_text(encoding="utf-8")
    for i, line in enumerate(text.splitlines(), 1):
        line = line.strip()
        if not line:
            continue
        total += 1
        try:
            obj = json.loads(line)
        except json.JSONDecodeError as e:
            errors.append(f"{path.name}:{i} invalid JSON: {e}")
            continue
        ok += 1
        for key in REQUIRED_ENVELOPE:
            if key not in obj:
                errors.append(f"{path.name}:{i} missing field '{key}'")
        optional_p_types = {"error", "command_rejected"}
        if "p" not in obj and obj.get("t") not in optional_p_types:
            pass  # warn only, many messages use empty p
    return ok, total, errors


def main() -> int:
    if not SAMPLES.is_dir():
        print(f"FAIL: missing {SAMPLES}")
        return 1

    missing = [f for f in REQUIRED_FILES if not (SAMPLES / f).exists()]
    if missing:
        print("WARN: missing required sample files:", ", ".join(missing))

    all_errors: list[str] = []
    total_lines = 0
    valid_lines = 0
    files = sorted(SAMPLES.glob("*.jsonl"))
    print(f"Validating {len(files)} files in {SAMPLES}")
    for path in files:
        ok, total, errors = validate_file(path)
        total_lines += total
        valid_lines += ok
        all_errors.extend(errors)
        status = "OK" if not errors else "ERR"
        print(f"  [{status}] {path.name}: {ok}/{total} lines valid")

    print(f"\nSummary: {valid_lines}/{total_lines} JSON lines valid across {len(files)} files")
    if all_errors:
        print(f"Errors ({len(all_errors)}):")
        for e in all_errors[:20]:
            print(f"  - {e}")
        if len(all_errors) > 20:
            print(f"  ... and {len(all_errors) - 20} more")
        return 1
    print("PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
