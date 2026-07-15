#!/usr/bin/env python3
"""NSU USB Serial gateway test tool for Heltec TX (M.HELTec.GATEWAY.NSU.2)."""

from __future__ import annotations

import argparse
import json
import sys
import time


def require_pyserial():
    try:
        import serial  # noqa: F401
    except ImportError:
        print("pyserial is required. Install with: pip install pyserial", file=sys.stderr)
        sys.exit(1)


def open_port(port: str, baud: int, boot_drain_sec: float = 3.0, reset: bool = True):
    import serial

    ser = serial.Serial(port, baudrate=baud, timeout=0.2)
    if not reset:
        ser.dtr = False
        ser.rts = False
        return ser
    if boot_drain_sec > 0:
        deadline = time.time() + boot_drain_sec
        while time.time() < deadline:
            chunk = ser.read(4096)
            if chunk:
                for line in chunk.decode("utf-8", errors="replace").splitlines():
                    line = line.strip()
                    if not line:
                        continue
                    try:
                        obj = json.loads(line)
                        print("[boot]", json.dumps(obj, ensure_ascii=False))
                    except json.JSONDecodeError:
                        print(f"[boot raw] {line}")
            else:
                time.sleep(0.05)
    return ser


def send_line(ser, payload: dict) -> None:
    line = json.dumps(payload, separators=(",", ":")) + "\n"
    ser.write(line.encode("utf-8"))
    ser.flush()


def summarize(obj: dict) -> None:
    t = obj.get("t")
    mid = obj.get("mid")
    ack = obj.get("ack")
    if mid or ack:
        print(f"--- mid={mid} ack={ack} ---")
    if t == "links_snapshot":
        p = obj.get("p", {})
        print(
            f"--- policy={p.get('policy_mode')} active={p.get('active_link')} "
            f"links={len(p.get('links', []))} ---"
        )
        for link in p.get("links", []):
            print(
                f"  {link.get('name')}: avail={link.get('available')} health={link.get('health_score')} "
                f"rssi={link.get('rssi_last')} snr={link.get('snr_last')} loss={link.get('packet_loss_percent')}%"
            )
    elif t == "link_policy_ack":
        p = obj.get("p", {})
        print(f"--- policy ack mode={p.get('mode')} active={p.get('active_link')} ok={obj.get('ok')} ---")
    elif t == "link_config_ack":
        p = obj.get("p", {})
        print(
            f"--- config ack ok={obj.get('ok')} reason={obj.get('reason')} "
            f"link={p.get('link')} applied={p.get('applied')} ---"
        )
    elif t in ("gateway_hello", "tx_heartbeat", "gateway_status"):
        print(f"--- {t} ok ---")
    elif t == "pong":
        p = obj.get("p", {})
        print(
            f"--- pong ack={obj.get('ack')} rtt={p.get('rtt_ms')} "
            f"rssi={p.get('rssi')} snr={p.get('snr')} ---"
        )
    elif t in ("error", "command_rejected", "protocol_error"):
        print(f"--- {t}: {obj.get('reason')} rejected_type={obj.get('p', {}).get('rejected_type')} ---")
    elif t == "passport_snapshot":
        p = obj.get("p", {})
        gps = (p.get("sensor_status") or {}).get("gps") or {}
        print(
            f"--- passport vehicle_id={p.get('vehicle_id')} state={p.get('identity_state')} "
            f"hw={p.get('hardware_uid')} gps_ok={gps.get('ok')} has_fix={gps.get('has_fix')} ---"
        )
    elif t == "vehicle_identity_ack":
        print(f"--- identity ack ok={obj.get('ok')} reason={obj.get('reason')} ---")
    elif t == "device_identity_unknown":
        p = obj.get("p", {})
        print(f"--- unknown device hw={p.get('hardware_uid')} ---")


def read_lines(
    ser,
    timeout_sec: float = 3.0,
    save_path: str | None = None,
    save_types: set[str] | None = None,
    expect_type: str | None = None,
    expect_ack: str | None = None,
):
    deadline = time.time() + timeout_sec
    buf = ""
    saved = False
    matched = False
    invalid_json = False
    while time.time() < deadline:
        chunk = ser.read(4096)
        if chunk:
            buf += chunk.decode("utf-8", errors="replace")
            while "\n" in buf:
                line, buf = buf.split("\n", 1)
                line = line.strip()
                if not line:
                    continue
                try:
                    obj = json.loads(line)
                except json.JSONDecodeError:
                    print(f"[INVALID JSON] {line}", file=sys.stderr)
                    invalid_json = True
                    continue
                print(json.dumps(obj, indent=2, ensure_ascii=False))
                summarize(obj)
                t = obj.get("t")
                if expect_type and t == expect_type:
                    if expect_ack is None or obj.get("ack") == expect_ack:
                        matched = True
                if save_path and not saved:
                    if save_types is None or t in save_types:
                        with open(save_path, "w", encoding="utf-8") as f:
                            f.write(json.dumps(obj, ensure_ascii=False) + "\n")
                        print(f"--- saved -> {save_path} ---")
                        saved = True
                yield obj
        else:
            time.sleep(0.05)
    if invalid_json:
        raise RuntimeError("non-JSON line on protocol serial")
    if expect_type and not matched:
        raise RuntimeError(f"timeout waiting for t={expect_type} ack={expect_ack}")


def wait_for_vehicle_seen(ser, timeout_sec: float = 8.0) -> bool:
    deadline = time.time() + timeout_sec
    buf = ""
    while time.time() < deadline:
        chunk = ser.read(4096)
        if chunk:
            buf += chunk.decode("utf-8", errors="replace")
            while "\n" in buf:
                line, buf = buf.split("\n", 1)
                line = line.strip()
                if not line:
                    continue
                try:
                    obj = json.loads(line)
                except json.JSONDecodeError:
                    continue
                if obj.get("t") == "vehicle_seen":
                    return True
        else:
            time.sleep(0.05)
    return False


def build_message(msg_type: str, dst: str, mid: str, payload: dict | None = None, **extra) -> dict:
    msg = {
        "v": 1,
        "src": "nsu",
        "dst": dst,
        "t": msg_type,
        "mid": mid,
        "ts": int(time.time() * 1000) % 1_000_000,
        "p": payload or {},
    }
    msg.update(extra)
    return msg


def run_hello(ser, timeout: float, save_path: str | None, save_types: set[str] | None) -> int:
    mid = f"nsu-hello-{int(time.time())}"
    msg = build_message(
        "nsu_hello",
        "tx",
        mid,
        {"client": "ARGO", "client_version": "m17-readonly", "contract": "nsu_gateway_v1"},
    )
    print(">>", json.dumps(msg))
    send_line(ser, msg)
    list(
        read_lines(
            ser,
            timeout_sec=timeout,
            save_path=save_path,
            save_types=save_types or {"gateway_hello"},
            expect_type="gateway_hello",
            expect_ack=mid,
        )
    )
    return 0


def run_heartbeat(ser, timeout: float, save_path: str | None, save_types: set[str] | None) -> int:
    mid = f"nsu-hb-{int(time.time())}"
    msg = build_message("nsu_heartbeat", "tx", mid, {"client": "ARGO"})
    print(">>", json.dumps(msg))
    send_line(ser, msg)
    seen = False
    deadline = time.time() + timeout
    while time.time() < deadline and not seen:
        for obj in read_lines(ser, timeout_sec=1.0, save_path=save_path, save_types=save_types):
            if obj.get("t") == "tx_heartbeat" and (obj.get("ack") == mid or obj.get("mid")):
                seen = True
                break
    if not seen:
        raise RuntimeError("timeout waiting for tx_heartbeat")
    return 0


def run_reconnect_test(port: str, baud: int, timeout: float) -> int:
    import serial

    print("Opening port (may reset ESP32)...")
    ser = open_port(port, baud)
    time.sleep(0.5)
    ser.close()
    time.sleep(0.3)
    ser = open_port(port, baud)
    print(f"Reopened {port}")
    hello_seen = False
    deadline = time.time() + timeout
    while time.time() < deadline and not hello_seen:
        for obj in read_lines(ser, timeout_sec=1.0):
            if obj.get("t") == "gateway_hello":
                hello_seen = True
                break
    if not hello_seen:
        print("WARN: gateway_hello not seen after reopen (RTS reset may delay boot)", file=sys.stderr)
    mid = f"nsu-links-reconnect-{int(time.time())}"
    msg = build_message("get_links", "tx", mid)
    print(">>", json.dumps(msg))
    send_line(ser, msg)
    list(
        read_lines(
            ser,
            timeout_sec=timeout,
            expect_type="links_snapshot",
            expect_ack=mid,
        )
    )
    ser.close()
    return 0


def wait_for_vehicle_seen(ser, timeout_sec: float = 10.0) -> dict | None:
    deadline = time.time() + timeout_sec
    buf = ""
    while time.time() < deadline:
        chunk = ser.read(4096)
        if chunk:
            buf += chunk.decode("utf-8", errors="replace")
            while "\n" in buf:
                line, buf = buf.split("\n", 1)
                line = line.strip()
                if not line:
                    continue
                try:
                    obj = json.loads(line)
                except json.JSONDecodeError:
                    continue
                if obj.get("t") in ("vehicle_seen", "device_identity_unknown"):
                    return obj
        else:
            time.sleep(0.05)
    return None


def ensure_link_ready(ser, timeout_sec: float = 15.0) -> None:
    seen = wait_for_vehicle_seen(ser, timeout_sec=min(timeout_sec, 5.0))
    if seen is not None:
        return
    # LoRa may be up (ping/pong) before the next vehicle_seen tick after USB reset.
    time.sleep(2.0)


def wait_for_type(ser, msg_type: str, timeout_sec: float = 8.0, expect_ack: str | None = None) -> dict:
    deadline = time.time() + timeout_sec
    buf = ""
    while time.time() < deadline:
        chunk = ser.read(4096)
        if chunk:
            buf += chunk.decode("utf-8", errors="replace")
            while "\n" in buf:
                line, buf = buf.split("\n", 1)
                line = line.strip()
                if not line:
                    continue
                try:
                    obj = json.loads(line)
                except json.JSONDecodeError:
                    continue
                print(json.dumps(obj, indent=2, ensure_ascii=False))
                summarize(obj)
                if obj.get("t") != msg_type:
                    continue
                if expect_ack is not None and obj.get("ack") != expect_ack:
                    continue
                return obj
        else:
            time.sleep(0.05)
    raise RuntimeError(f"timeout waiting for t={msg_type} ack={expect_ack}")


def gps_from_message(obj: dict) -> dict | None:
    p = obj.get("p") or {}
    if obj.get("t") == "passport_snapshot":
        sensor_status = p.get("sensor_status") or {}
        return sensor_status.get("gps")
    if obj.get("t") == "vehicle_status":
        return p.get("gps")
    return None


def magnetometer_from_message(obj: dict) -> dict | None:
    p = obj.get("p") or {}
    if obj.get("t") == "passport_snapshot":
        sensor_status = p.get("sensor_status") or {}
        return sensor_status.get("magnetometer")
    if obj.get("t") == "vehicle_status":
        return p.get("magnetometer")
    return None


def print_mag_status(mag: dict | None) -> None:
    if not mag:
        print("--- Magnetometer: not present in message ---")
        return
    print("--- Magnetometer status ---")
    print(f"  present:          {mag.get('present')}")
    print(f"  ok:               {mag.get('ok')}")
    print(f"  status:           {mag.get('status')}")
    print(f"  source:           {mag.get('source')}")
    print(f"  model:            {mag.get('model')}")
    print(f"  x/y/z uT:         {mag.get('x_uT')} / {mag.get('y_uT')} / {mag.get('z_uT')}")
    print(f"  magnitude_uT:     {mag.get('magnitude_uT')}")
    print(f"  temperature_c:    {mag.get('temperature_c')}")
    print(f"  age_ms:           {mag.get('age_ms')}")
    print(f"  samples:          {mag.get('samples')}")
    print(f"  read_errors:      {mag.get('read_errors')}")
    print(f"  calibrated:       {mag.get('calibrated')}")
    print(f"  used_for_heading: {mag.get('used_for_heading')}")
    print(f"  used_for_control: {mag.get('used_for_control')}")
    node = mag.get("sensor_node")
    if node:
        print(f"  sensor_node:      {node}")


def print_sensor_status_aggregate(obj: dict) -> None:
    p = obj.get("p") or {}
    print("--- Aggregate sensor_status ---")
    if obj.get("t") == "passport_snapshot":
        sensors_summary = p.get("sensors") or {}
        print(f"  sensors.gps:          {sensors_summary.get('gps')}")
        print(f"  sensors.magnetometer: {sensors_summary.get('magnetometer')}")
        print(f"  sensors.compass:      {sensors_summary.get('compass')}")
        print_gps_status(gps_from_message(obj))
        print_mag_status(magnetometer_from_message(obj))
    elif obj.get("t") == "vehicle_status":
        print_gps_status(gps_from_message(obj))
        print_mag_status(magnetometer_from_message(obj))
    else:
        print("  (unsupported message type for aggregate view)")


def run_mag_status(ser, vehicle: str, timeout: float) -> int:
    ensure_link_ready(ser, timeout_sec=min(timeout, 10.0))
    mid = f"req-mag-{int(time.time())}"
    msg = build_message("request_passport", vehicle, mid)
    print(">>", json.dumps(msg))
    send_line(ser, msg)
    obj = wait_for_type(ser, "passport_snapshot", timeout_sec=timeout, expect_ack=mid)
    print(json.dumps(obj, indent=2, ensure_ascii=False))
    print_mag_status(magnetometer_from_message(obj))
    return 0


def run_sensor_status(ser, vehicle: str, timeout: float) -> int:
    ensure_link_ready(ser, timeout_sec=min(timeout, 10.0))
    mid = f"req-sensors-{int(time.time())}"
    msg = build_message("request_passport", vehicle, mid)
    print(">>", json.dumps(msg))
    send_line(ser, msg)
    obj = wait_for_type(ser, "passport_snapshot", timeout_sec=timeout, expect_ack=mid)
    print(json.dumps(obj, indent=2, ensure_ascii=False))
    print_sensor_status_aggregate(obj)
    return 0


def print_gps_status(gps: dict | None) -> None:
    if not gps:
        print("--- GPS: not present in message ---")
        return
    print("--- GPS status ---")
    print(f"  gps_ok:         {gps.get('ok')}")
    print(f"  has_fix:        {gps.get('has_fix')}")
    print(f"  status:         {gps.get('status')}")
    print(f"  sats:           {gps.get('sats')}")
    print(f"  hdop:           {gps.get('hdop')}")
    print(f"  lat/lon:        {gps.get('lat')} / {gps.get('lon')}")
    print(f"  age_ms:         {gps.get('age_ms')}")
    print(f"  rx_bytes:       {gps.get('rx_bytes')}")
    print(f"  sentences:      {gps.get('sentences')}")
    print(f"  checksum_fail:  {gps.get('checksum_fail')}")
    print(f"  raw_nmea_avail: {gps.get('raw_nmea_available')}")


def run_gps_status(ser, vehicle: str, timeout: float) -> int:
    ensure_link_ready(ser, timeout_sec=min(timeout, 10.0))
    mid = f"req-gps-{int(time.time())}"
    msg = build_message("request_passport", vehicle, mid)
    print(">>", json.dumps(msg))
    send_line(ser, msg)
    obj = wait_for_type(ser, "passport_snapshot", timeout_sec=timeout, expect_ack=mid)
    print(json.dumps(obj, indent=2, ensure_ascii=False))
    print_gps_status(gps_from_message(obj))
    return 0


def run_wait_gps_fix(ser, vehicle: str, timeout_sec: float) -> int:
    ensure_link_ready(ser, timeout_sec=min(timeout_sec, 15.0))
    deadline = time.time() + timeout_sec
    attempt = 0
    while time.time() < deadline:
        attempt += 1
        mid = f"req-gps-fix-{int(time.time())}"
        msg = build_message("request_passport", vehicle, mid)
        print(f">> attempt {attempt}", json.dumps(msg))
        send_line(ser, msg)
        try:
            obj = wait_for_type(ser, "passport_snapshot", timeout_sec=15.0, expect_ack=mid)
        except RuntimeError:
            continue
        gps = gps_from_message(obj)
        print_gps_status(gps)
        if gps and gps.get("has_fix"):
            print("--- GPS FIX PASS ---")
            return 0
        time.sleep(2.0)
    print(f"FAIL: no GPS fix within {timeout_sec}s", file=sys.stderr)
    return 1


def run_request_passport(ser, vehicle: str, timeout: float, save_path: str | None, save_types) -> int:
    ensure_link_ready(ser, timeout_sec=min(timeout, 10.0))
    mid = f"req-passport-{int(time.time())}"
    msg = build_message("request_passport", vehicle, mid)
    print(">>", json.dumps(msg))
    send_line(ser, msg)
    obj = wait_for_type(ser, "passport_snapshot", timeout_sec=timeout, expect_ack=mid)
    print(json.dumps(obj, indent=2, ensure_ascii=False))
    mag = magnetometer_from_message(obj)
    if mag:
        print_mag_status(mag)
    return 0


def run_request_control_inventory(ser, vehicle: str, timeout: float, save_path: str | None, save_types) -> int:
    ensure_link_ready(ser, timeout_sec=min(timeout, 10.0))
    mid = f"req-cbi-{int(time.time())}"
    msg = build_message("request_control_block_inventory", vehicle, mid)
    print(">>", json.dumps(msg))
    send_line(ser, msg)
    obj = wait_for_type(ser, "control_block_inventory", timeout_sec=timeout, expect_ack=mid)
    print(json.dumps(obj, indent=2, ensure_ascii=False))
    if save_path:
        with open(save_path, "w", encoding="utf-8") as f:
            f.write(json.dumps(obj, ensure_ascii=False) + "\n")
        print(f"--- saved -> {save_path} ---")
    p = obj.get("p") or {}
    print(
        f"--- control_enabled={p.get('control_enabled')} owner={p.get('actuator_owner')} "
        f"fc_ok={p.get('fc_ok')} channels={len(p.get('control_channels') or [])} ---"
    )
    return 0


def run_request_control_status(ser, vehicle: str, timeout: float, save_path: str | None, save_types) -> int:
    ensure_link_ready(ser, timeout_sec=min(timeout, 10.0))
    mid = f"req-cst-{int(time.time())}"
    msg = build_message("request_control_status", vehicle, mid)
    print(">>", json.dumps(msg))
    send_line(ser, msg)
    obj = wait_for_type(ser, "control_status_snapshot", timeout_sec=timeout, expect_ack=mid)
    print(json.dumps(obj, indent=2, ensure_ascii=False))
    if save_path:
        with open(save_path, "w", encoding="utf-8") as f:
            f.write(json.dumps(obj, ensure_ascii=False) + "\n")
        print(f"--- saved -> {save_path} ---")
    p = obj.get("p") or {}
    print(
        f"--- online={p.get('control_block_online')} armed={p.get('armed_state')} "
        f"owner={p.get('control_owner')} failsafe={p.get('failsafe_state')} ---"
    )
    return 0


def run_request_passport_unknown(ser, hardware_uid: str, timeout: float) -> int:
    ensure_link_ready(ser, timeout_sec=min(timeout, 10.0))
    mid = f"req-passport-unknown-{int(time.time())}"
    msg = build_message("request_passport", "unknown", mid, {"hardware_uid": hardware_uid})
    print(">>", json.dumps(msg))
    send_line(ser, msg)
    wait_for_type(ser, "passport_snapshot", timeout_sec=timeout, expect_ack=mid)
    return 0


def run_provision_id(ser, vehicle: str, hardware_uid: str, display_name: str, timeout: float) -> int:
    ensure_link_ready(ser, timeout_sec=min(timeout, 10.0))
    mid = f"provision-{int(time.time())}"
    msg = build_message(
        "provision_vehicle_identity",
        "unknown",
        mid,
        {
            "hardware_uid": hardware_uid,
            "vehicle_id": vehicle,
            "display_name": display_name,
            "vehicle_type": "boat",
            "assigned_by": "ARGO_NSU",
        },
    )
    print(">>", json.dumps(msg))
    send_line(ser, msg)
    wait_for_type(ser, "vehicle_identity_ack", timeout_sec=timeout, expect_ack=mid)
    return 0


def run_identity_status(ser, timeout: float) -> int:
    print("Listening for identity status (device_identity_unknown / vehicle_seen / passport_snapshot)...")
    deadline = time.time() + timeout
    while time.time() < deadline:
        for obj in read_lines(ser, timeout_sec=1.0):
            if obj.get("t") in ("device_identity_unknown", "vehicle_seen", "passport_snapshot"):
                return 0
    raise RuntimeError("timeout waiting for identity status message")


def run_passport_snapshot_listen(ser, timeout: float) -> int:
    wait_for_type(ser, "passport_snapshot", timeout_sec=timeout)
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Test Heltec TX NSU USB Serial gateway")
    parser.add_argument("--port", required=True, help="COM port, e.g. COM6")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--timeout", type=float, default=5.0)
    parser.add_argument("--link", default="", help="Preferred link name, e.g. lora_heltec")
    parser.add_argument("--hello", action="store_true")
    parser.add_argument("--heartbeat", action="store_true")
    parser.add_argument("--get-links", action="store_true")
    parser.add_argument("--set-policy", choices=["AUTO", "MANUAL"])
    parser.add_argument("--set-power", nargs=2, metavar=("LINK", "DBM"))
    parser.add_argument("--get-link-history", metavar="LINK")
    parser.add_argument("--ping", metavar="VEHICLE", help="Send ping to vehicle id")
    parser.add_argument("--ping-timeout-ms", type=int, default=10000, help="Ping wait timeout ms")
    parser.add_argument("--trace-ping", action="store_true", help="Show diagnostic ping_trace messages")
    parser.add_argument("--ping-verbose", action="store_true", help="Show tx_heartbeat/vehicle_seen during ping")
    parser.add_argument("--ping-no-reset", action="store_true", help="Open COM without DTR reset (keep LoRa link warm)")
    parser.add_argument("--ping-wait-link", action="store_true", help="Wait for vehicle_seen before ping")
    parser.add_argument("--request-status", metavar="VEHICLE")
    parser.add_argument("--request-passport", metavar="VEHICLE", help="Request passport_snapshot for vehicle")
    parser.add_argument(
        "--request-control-inventory",
        metavar="VEHICLE",
        help="Read-only request_control_block_inventory (no actuators)",
    )
    parser.add_argument(
        "--request-control-status",
        metavar="VEHICLE",
        help="Read-only request_control_status / control_status_snapshot (no actuators)",
    )
    parser.add_argument("--gps-status", metavar="VEHICLE", help="Request passport and print GPS UART status")
    parser.add_argument("--mag-status", metavar="VEHICLE", help="Request passport and print magnetometer status")
    parser.add_argument("--sensor-status", metavar="VEHICLE", help="Request passport and print aggregate sensors")
    parser.add_argument(
        "--wait-gps-fix",
        metavar="VEHICLE",
        help="Poll passport until GPS has_fix=true (outdoor/window test)",
    )
    parser.add_argument(
        "--gps-fix-timeout",
        type=float,
        default=300.0,
        help="Timeout seconds for --wait-gps-fix (default 300)",
    )
    parser.add_argument(
        "--request-passport-unknown",
        action="store_true",
        help="Request passport for unassigned device (requires --hardware-uid)",
    )
    parser.add_argument("--hardware-uid", metavar="UID", help="esp32-... hardware uid for unknown targeting")
    parser.add_argument("--provision-id", metavar="VEHICLE", help="Provision vehicle_id via NSU")
    parser.add_argument("--display-name", default="Лодка 1", help="Display name for --provision-id")
    parser.add_argument(
        "--identity-status",
        action="store_true",
        help="Wait for device_identity_unknown / vehicle_seen identity fields",
    )
    parser.add_argument(
        "--passport-snapshot",
        action="store_true",
        help="Wait for passport_snapshot on serial (no request sent)",
    )
    parser.add_argument(
        "--identity-reboot-check",
        action="store_true",
        help="After provision, note: power-cycle CMD and re-run --request-passport",
    )
    parser.add_argument("--raw-test", metavar="VEHICLE", nargs="?", const="BOAT-001")
    parser.add_argument("--listen", action="store_true")
    parser.add_argument("--send-raw", metavar="JSON", help="Send raw JSON line (unsafe/control tests)")
    parser.add_argument("--reconnect-test", action="store_true")
    parser.add_argument("--unsafe-reject-test", action="store_true", help="Send mc and expect command_rejected")
    parser.add_argument(
        "--save-response",
        metavar="PATH",
        help="Save first matching JSON response as single-line JSONL",
    )
    parser.add_argument(
        "--save-types",
        metavar="TYPES",
        default="",
        help="Comma-separated message types to save (default: any JSON)",
    )
    args = parser.parse_args()

    require_pyserial()
    save_types = {t.strip() for t in args.save_types.split(",") if t.strip()} or None
    ser = None

    try:
        if args.reconnect_test:
            return run_reconnect_test(args.port, args.baud, args.timeout)

        ser = open_port(args.port, args.baud, reset=not args.ping_no_reset)
        print(f"Opened {args.port} @ {args.baud}")

        if args.listen:
            print("Listening (Ctrl+C to stop)...")
            while True:
                for _ in read_lines(ser, timeout_sec=1.0, save_path=args.save_response, save_types=save_types):
                    pass
        elif args.hello:
            return run_hello(ser, args.timeout, args.save_response, save_types)
        elif args.heartbeat:
            return run_heartbeat(ser, args.timeout, args.save_response, save_types)
        elif args.send_raw:
            raw = args.send_raw.strip()
            if not raw.endswith("\n"):
                raw += "\n"
            print(">>", raw.strip())
            ser.write(raw.encode("utf-8"))
            ser.flush()
            for _ in read_lines(
                ser,
                timeout_sec=args.timeout,
                save_path=args.save_response,
                save_types=save_types or {"command_rejected", "error", "protocol_error"},
            ):
                pass
        elif args.unsafe_reject_test:
            mid = "unsafe-001"
            raw = json.dumps(
                {
                    "v": 1,
                    "src": "nsu",
                    "dst": "BOAT-001",
                    "t": "mc",
                    "mid": mid,
                    "p": {"thr": 1, "str": 0},
                },
                separators=(",", ":"),
            )
            print(">>", raw)
            ser.write((raw + "\n").encode("utf-8"))
            ser.flush()
            list(
                read_lines(
                    ser,
                    timeout_sec=args.timeout,
                    save_path=args.save_response,
                    save_types=save_types or {"command_rejected"},
                    expect_type="command_rejected",
                    expect_ack=mid,
                )
            )
        elif args.get_links:
            mid = f"nsu-links-{int(time.time())}"
            msg = build_message("get_links", "tx", mid)
            print(">>", json.dumps(msg))
            send_line(ser, msg)
            list(
                read_lines(
                    ser,
                    timeout_sec=args.timeout,
                    save_path=args.save_response,
                    save_types=save_types or {"links_snapshot"},
                    expect_type="links_snapshot",
                    expect_ack=mid,
                )
            )
        elif args.set_policy:
            p = {"mode": args.set_policy, "primary": args.link or "lora_heltec", "backup": "nrf24_stub"}
            mid = f"nsu-policy-{int(time.time())}"
            msg = build_message("set_link_policy", "tx", mid, p)
            print(">>", json.dumps(msg))
            send_line(ser, msg)
            list(
                read_lines(
                    ser,
                    timeout_sec=args.timeout,
                    save_path=args.save_response,
                    save_types=save_types or {"link_policy_ack"},
                    expect_type="link_policy_ack",
                    expect_ack=mid,
                )
            )
        elif args.set_power:
            link, dbm = args.set_power
            p = {"link": link, "tx_power_dbm": int(dbm)}
            mid = f"nsu-cfg-{int(time.time())}"
            msg = build_message("set_link_config", "tx", mid, p)
            print(">>", json.dumps(msg))
            send_line(ser, msg)
            list(
                read_lines(
                    ser,
                    timeout_sec=args.timeout,
                    save_path=args.save_response,
                    save_types=save_types or {"link_config_ack"},
                    expect_type="link_config_ack",
                    expect_ack=mid,
                )
            )
        elif args.get_link_history:
            p = {"link": args.get_link_history}
            mid = f"nsu-hist-{int(time.time())}"
            msg = build_message("get_link_history", "tx", mid, p)
            print(">>", json.dumps(msg))
            send_line(ser, msg)
            list(
                read_lines(
                    ser,
                    timeout_sec=args.timeout,
                    save_path=args.save_response,
                    save_types=save_types or {"link_history"},
                    expect_type="link_history",
                    expect_ack=mid,
                )
            )
        elif args.ping:
            p = {"link": args.link} if args.link else {}
            extra = {"link_policy": "manual", "link": args.link} if args.link else {}
            mid = f"nsu-ping-{int(time.time())}"
            msg = build_message("ping", args.ping, mid, p, **extra)
            if args.ping_wait_link:
                print("Waiting for vehicle_seen (LoRa link)...")
                if not wait_for_vehicle_seen(ser, timeout_sec=min(10.0, args.timeout)):
                    print("WARN: vehicle_seen not seen before ping", file=sys.stderr)
            print(">>", json.dumps(msg))
            send_line(ser, msg)
            ping_timeout_sec = max(1.0, (args.ping_timeout_ms + 2000) / 1000.0)
            deadline = time.time() + ping_timeout_sec
            buf = ""
            result = None
            while time.time() < deadline and result is None:
                chunk = ser.read(4096)
                if chunk:
                    buf += chunk.decode("utf-8", errors="replace")
                    while "\n" in buf:
                        line, buf = buf.split("\n", 1)
                        line = line.strip()
                        if not line:
                            continue
                        try:
                            obj = json.loads(line)
                        except json.JSONDecodeError:
                            print(f"[INVALID JSON] {line}", file=sys.stderr)
                            return 2
                        t = obj.get("t")
                        if t == "diagnostic":
                            if args.trace_ping and obj.get("p", {}).get("scope") == "ping_trace":
                                print("[trace]", json.dumps(obj, ensure_ascii=False))
                            continue
                        if not args.ping_verbose and t in ("tx_heartbeat", "vehicle_seen", "gateway_status"):
                            continue
                        print(json.dumps(obj, indent=2, ensure_ascii=False))
                        summarize(obj)
                        if obj.get("ack") != mid:
                            continue
                        if t == "pong" and obj.get("ok", True):
                            result = "pong"
                            if args.save_response:
                                with open(args.save_response, "w", encoding="utf-8") as f:
                                    f.write(json.dumps(obj, ensure_ascii=False) + "\n")
                                print(f"--- saved -> {args.save_response} ---")
                        elif t == "error" and obj.get("reason") == "ping_timeout":
                            result = "timeout"
                else:
                    time.sleep(0.05)
            if result == "pong":
                print("--- PING PASS ---")
                return 0
            if result == "timeout":
                print("--- PING TIMEOUT (CMD unavailable or no reply) ---", file=sys.stderr)
                return 3
            raise RuntimeError(f"timeout waiting for pong ack={mid}")
        elif args.request_status:
            msg = build_message("request_status", args.request_status, f"nsu-st-{int(time.time())}")
            print(">>", json.dumps(msg))
            send_line(ser, msg)
            for _ in read_lines(ser, timeout_sec=args.timeout, save_path=args.save_response, save_types=save_types):
                pass
        elif args.request_passport:
            return run_request_passport(ser, args.request_passport, args.timeout, args.save_response, save_types)
        elif args.request_control_inventory:
            return run_request_control_inventory(
                ser, args.request_control_inventory, args.timeout, args.save_response, save_types
            )
        elif args.request_control_status:
            return run_request_control_status(
                ser, args.request_control_status, args.timeout, args.save_response, save_types
            )
        elif args.gps_status:
            return run_gps_status(ser, args.gps_status, args.timeout)
        elif args.mag_status:
            return run_mag_status(ser, args.mag_status, args.timeout)
        elif args.sensor_status:
            return run_sensor_status(ser, args.sensor_status, args.timeout)
        elif args.wait_gps_fix:
            return run_wait_gps_fix(ser, args.wait_gps_fix, args.gps_fix_timeout)
        elif args.request_passport_unknown:
            if not args.hardware_uid:
                print("FAIL: --hardware-uid required", file=sys.stderr)
                return 1
            return run_request_passport_unknown(ser, args.hardware_uid, args.timeout)
        elif args.provision_id:
            if not args.hardware_uid:
                print("FAIL: --hardware-uid required for --provision-id", file=sys.stderr)
                return 1
            rc = run_provision_id(
                ser, args.provision_id, args.hardware_uid, args.display_name, args.timeout
            )
            if args.identity_reboot_check:
                print("NOTE: power-cycle CMD and run --request-passport to verify persistence.")
            return rc
        elif args.identity_status:
            return run_identity_status(ser, args.timeout)
        elif args.passport_snapshot:
            return run_passport_snapshot_listen(ser, args.timeout)
        elif args.raw_test is not None:
            msg = build_message(
                "raw_test", args.raw_test, f"nsu-raw-{int(time.time())}", {"txt": "NSU_RAW_TEST"}
            )
            print(">>", json.dumps(msg))
            send_line(ser, msg)
            for _ in read_lines(ser, timeout_sec=args.timeout, save_path=args.save_response, save_types=save_types):
                pass
        else:
            parser.print_help()
            return 1
    except KeyboardInterrupt:
        print("\nStopped.")
        return 130
    except RuntimeError as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        return 1
    finally:
        if ser is not None:
            ser.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
