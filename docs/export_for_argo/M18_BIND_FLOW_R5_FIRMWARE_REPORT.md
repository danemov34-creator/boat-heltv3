# boat-brain-helt — M18.BIND.PASSPORT.FLOW.R5 export note

## Changed in this stage

- Commander Web UI: tab «Паспорт аппарата»
- NVS passport config (`passport_config.h/.cpp`)
- Auto `passport_snapshot` on first contact / config save / after identity provision
- Identity provision: `operator_confirmed` required; force forbidden; no SYSID rewrite
- Shared contracts: `docs/contracts/*.schema.json` (synced with ARGO)
- Samples: `passport_snapshot.boat.jsonl`, `peripherals_snapshot.jsonl`
- `passport_schema.json` (schema v2)

## Build

```text
cd commander && python -m platformio run -e heltec_cmd
cd ../transmitter && python -m platformio run -e heltec_tx
```

PlatformIO was not available in the ARGO agent environment — run on operator machine.
