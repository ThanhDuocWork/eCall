# Module: OTA

Scope: `Services/OtaSrv/OtaMgrSrv/`, the app OTA region (`Apps/EcallApp/inc/StateMachine/OtaStates.h`, `Apps/EcallApp/inc/StateMachine/McuStatus.h`, `Apps/EcallApp/inc/Adapters/OtaAdapter.h`), `Tools/esp32_sim.py`.

## Contract

- `platformAI/.ai/Tracking/OTA_UART_Protocol.md` (v1.4) is the Pi ↔ ESP32 contract: frame `0xAA 0x55 | CMD | LEN(2, LE) | PAYLOAD | CRC16(2, LE)`, CRC16-CCITT-FALSE over CMD+LEN+PAYLOAD.
- Any change to the contract: bump the version and add an entry to §11 Change log, **agreed with the MCU side**. Do not change frame layout, ids or semantics on the Pi side alone.
- Pin/UART wiring: `DOC/pin_IO.md`. Default device `/dev/serial0`, 115200 8N1.

## Service (`OtaMgrSrv`)

| File | Role |
|---|---|
| `Services/OtaSrv/OtaMgrSrv/inc/OtaDef.h` | UART command ids, states, error codes, UART timeout (`ota::kResponseTimeoutMs` 500 ms, `ota::kMaxRetries` 3); names via `ota::state_to_string`, `ota::err_to_string`, `ota::trigger_result_to_string`, `ota::confirm_result_to_string`; `ota::cmd_from_binder_id` maps 30N/50N/70N to 0x3N/0x5N/0x7N |
| `Services/OtaSrv/OtaMgrSrv/inc/OtaCodec.h` | Frame encode/decode (`ota::encode_frame`, `ota::crc16_ccitt_false`, `ota::parse_mcu_status`), `ota::FrameParser` (`push`/`next`/`reset`) |
| `Services/OtaSrv/OtaMgrSrv/inc/UartPort.h` | `ota::UartPort`: UART open/read/write (115200 8N1 raw) |
| `Services/OtaSrv/OtaMgrSrv/inc/OtaMgrSrv.h` | Binder ids 301/302/303/501/701 ↔ UART frames, request queue (max 8), retries |

- Receive thread (`rx_loop`: `ensure_uart_open`, `read_uart`, `post_parser_events`) reads UART and posts decoded frames to the worker; the worker owns the pending request and the queue (`pump_queue`, `start_request`) and answers responses through a table of per-command handlers (`handle_response_frame`).
- The C++ names are not part of the wire contract: wire values (`ota::kCmd*`, `ota::kState*`, `ota::kErr*`, `ota::kTrigger*`, `ota::kConfirm*`, `ota::kNackReason*`) must match `platformAI/.ai/Tracking/OTA_UART_Protocol.md`.
- `OTA_ABORT` (501) finishes the pending and queued `OTA_TRIGGER` with NACK before sending.
- The 701/302 status JSON carries `state` (name) and `stateCode` (wire value). The app (`emergency_call::parse_mcu_status`) reads `stateCode` first; its `McuState` values mirror `ota::kState*`, so keep both in step when the protocol adds a state.

## Testing without hardware

- `Tools/esp32_sim.py` — ESP32 simulator (Python 3 stdlib), PTY or real serial, scenarios, `--selftest`.
- `platformAI/.ai/Tracking/OTA_Pi_TestPlan.md` — manual Pi-side test plan (socat, no ESP32).
- `platformAI/.ai/Tracking/BugReport_OTA.md` — known OTA bugs. Record newly found bugs in a `platformAI/.ai/Tracking/*.md` bug file for user review. `platformAI/.ai/Tracking/` is a local, gitignored working area for Pi ↔ ESP32 tracking (not yet stable): its files exist on the developer machine only.

## Security

See `platformAI/.ai/skills/security-requirement/SKILL.md`: CRC is not authentication; manifest has SHA-256 but no signature; HTTP is plain.
