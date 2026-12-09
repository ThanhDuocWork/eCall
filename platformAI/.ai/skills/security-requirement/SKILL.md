---
name: security-requirement
description: Use when a task touches privileges (sudo, root, sudoers), credentials or config files, the OTA download/verification path, the UART protocol, MQTT, or anything that runs on the Pi — states the project's real security posture so nothing is overstated or weakened.
---

# Security requirements

State the facts below as they are. Do not claim protection the code does not have.

## Privileges

- Binder and `servicemanager` need root: every program (`servicemanager`, services, `ECallApp`, `commander`) is started with `sudo` (see `DOC/Build.md`).
- Do not run `sudo` yourself unless the user orders it (see `platformAI/.ai/rules/build.md`).

## Temporary sudoers rule (for test automation)

Only when the user asks for it:

- Put it in its own file under `/etc/sudoers.d/` (e.g. `/etc/sudoers.d/ecall-test`). Never edit `/etc/sudoers`.
- `NOPASSWD` only for the exact binaries needed, by absolute path. No wildcards, no shells, no editors.
- Validate before use: `sudo visudo -cf /etc/sudoers.d/<file>`.
- Delete the file immediately after testing, and tell the user.
- Warning to give the user: if the binaries' directory (e.g. `output-arm64/`, a home directory) is user-writable, anyone with that user can replace a binary — the rule is then effectively full root access.

## Secrets

- No secrets, passwords, tokens, keys or private host data in the repo, docs or logs.
- `Tools/pi.conf` (Pi host settings) and `Logs/` (copied Pi logs) are gitignored; keep it that way and never commit them.
- Pass hosts/credentials through config files or environment variables, not source code.

## Current security posture (facts)

| Area | Fact |
|---|---|
| UART (Pi ↔ ESP32) | CRC16-CCITT detects transmission errors only; it does **not** authenticate. Any device on the line can send valid frames. |
| OTA manifest | Image integrity is checked with SHA-256 from the manifest; the manifest has **no signature** yet, so its origin is not authenticated. |
| OTA download | HTTP is plain (no TLS). |
| MQTT | Simulated (`MqttMgrSrv`); no TLS and no authentication. |
| Binder | Runs as root. `svc::ServiceBase` uses the calling pid only to route responses; there is no permission check on callers. |

## When changing these areas

- Validate all external input (UART frames, JSON payloads, Commander arguments): lengths, ranges, UTF-8, ids.
- Do not weaken existing checks (CRC, SHA-256, length limits, queue limits).
- Adding TLS, signatures or auth is a design change: propose it to the user first; new crypto libraries need approval (`CẦN XIN PHÉP THÊM DEPENDENCY`).
- Changing the UART contract follows `platformAI/.ai/modules/ota.md` (version bump + change log agreed with the MCU side).
