# Digital Passport Contract — Export Copy

Canonical: [`../../protocols/digital_passport_contract.md`](../../protocols/digital_passport_contract.md)

Samples: `samples/passport_snapshot_*.jsonl`, `samples/passport_snapshot_gps_*.jsonl`, `samples/passport_snapshot_mlx90393_pico2_*.synthetic.jsonl`, `samples/device_identity_unknown.*.jsonl`

**M.HELTec.PASSPORT.GPS.1:** GPS UART status in `p.sensor_status.gps` and `p.sensors.gps`; runtime subset in `vehicle_status.p.gps`.

**M.PICO2.SENSORS.MLX90393.1:** Magnetometer via Pico 2 in `p.sensor_status.magnetometer`; `p.sensors.compass=not_integrated`; runtime in `vehicle_status.p.magnetometer`.
