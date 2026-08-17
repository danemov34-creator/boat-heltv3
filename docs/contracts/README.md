# Shared ARGO ↔ boat-brain-helt contracts (M18.BIND.PASSPORT.FLOW.R5)

Single source of truth for JSON message schemas. Keep identical copies in:

- `ugcs-x-v2/docs/contracts/`
- `boat-brain-helt/docs/contracts/`

| File | Direction | Notes |
|------|-----------|--------|
| `passport_snapshot.schema.json` | CMD→TX→ARGO | Auto-send on first contact / after ID / after Web UI save |
| `provision_vehicle_identity.schema.json` | ARGO→TX→CMD | `operator_confirmed=true` required; identity-only |
| `vehicle_identity_ack.schema.json` | CMD→TX→ARGO | Persist ack |
| `device_identity_unknown.schema.json` | CMD→TX→ARGO | Unassigned identity |
| `gateway_hello.schema.json` | TX→ARGO | Safe for auto-open |
| `get_links.schema.json` | ARGO↔TX | Read-only; auto-open allowed |

See also: `docs/protocols/m19_loopback.md` (M19.0 SAFE echo loopback; physical output disabled).

**Forbidden on M18:** auto `set_policy`, auto `set_config`, actuator commands, SYSID rewrite, `force` overwrite.
