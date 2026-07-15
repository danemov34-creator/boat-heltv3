#!/usr/bin/env python3
"""Package docs/export_for_argo into export_for_argo_m17.zip and sync canonical samples."""

from __future__ import annotations

import json
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EXPORT = ROOT / "docs" / "export_for_argo"
SAMPLES = EXPORT / "samples"
ZIP_PATH = ROOT / "export_for_argo_m17.zip"

# hardware -> canonical (strip _meta)
SYNC = {
    "gateway_hello.hardware.jsonl": "gateway_hello.jsonl",
    "gateway_status.hardware.jsonl": "gateway_status.jsonl",
    "tx_heartbeat.hardware.jsonl": "tx_heartbeat.jsonl",
    "links_snapshot_auto.hardware.jsonl": "links_snapshot_auto.jsonl",
    "link_policy_ack_manual_lora.hardware.jsonl": "link_policy_ack_manual_lora.jsonl",
    "link_config_ack_power_17.hardware.jsonl": "link_config_ack_power_17.jsonl",
    "link_history_lora.hardware.jsonl": "link_history_lora.jsonl",
    "command_rejected_manual_control.hardware.jsonl": "command_rejected_manual_control.jsonl",
    "unsupported_capability_stub.hardware.jsonl": "unsupported_capability_stub.jsonl",
    "reconnect_get_links.hardware.jsonl": "reconnect_get_links.jsonl",
    "ping_pong_lora.hardware.jsonl": "ping_pong_lora.jsonl",
}


def strip_meta(obj: dict) -> dict:
    return {k: v for k, v in obj.items() if k != "_meta"}


def sync_canonical() -> None:
    for hw_name, canon_name in SYNC.items():
        hw = SAMPLES / hw_name
        if not hw.exists():
            print(f"  skip (missing): {hw_name}")
            continue
        line = hw.read_text(encoding="utf-8").strip().splitlines()[0]
        obj = strip_meta(json.loads(line))
        (SAMPLES / canon_name).write_text(json.dumps(obj, ensure_ascii=False) + "\n", encoding="utf-8")
        print(f"  synced {canon_name} <- {hw_name}")


def package() -> None:
    with zipfile.ZipFile(ZIP_PATH, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        for path in sorted(EXPORT.rglob("*")):
            if path.is_file():
                arc = path.relative_to(ROOT).as_posix()
                zf.write(path, arc)
    print(f"Created {ZIP_PATH} ({ZIP_PATH.stat().st_size} bytes)")


def main() -> int:
    print("Syncing canonical samples...")
    sync_canonical()
    print("Packaging zip...")
    package()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
