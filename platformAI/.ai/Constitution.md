# Constitution

## What the project is

- eCall (emergency call) system on a Raspberry Pi 4 (ARM64 Linux), cross-built on a PC (Docker).
- Android-style Binder IPC on Linux: a vendored `servicemanager` + binder/ashmem drivers in `Services/servicemanager/`.
- Services (`OtaMgrSrv`, `AudioMgrSrv`, `MqttMgrSrv`, `HMIMgrSrv`) expose one shared AIDL interface; `ECallApp` drives them.
- OTA: `OtaMgrSrv` talks to an ESP32 MCU over UART using the contract in `platformAI/.ai/Tracking/OTA_UART_Protocol.md`.
- Audio and MQTT are simulated; HMI uses keyboard input and GPIO LEDs.

## Design philosophy

- Event-driven: I/O threads only post events; one worker thread runs the logic (`Utils/MessageHandler`).
- Explicit state machines with explicit transition tables; no hidden state changes.
- One command contract for all services: numeric ids in `Services/Common/inc/ServiceDef.h`, JSON payloads.
- Generated code comes from generators (AIDL, `Tools/Commander/src/gen.py`); fix the generator or its input, never the output.
- Singletons only for infrastructure (logger, message handler, registries), not for business logic.
- Small, readable C++11 that builds with `-Werror`.

## Working principles

1. **Understand before acting.** Read the relevant code, docs and module file until the flow is clear. Do not guess.
2. **Design first, then code.** Agree on the approach with the owner before writing code.
3. **Stay in scope.** No refactoring and no scope expansion beyond the request without owner confirmation.
4. **No doc clutter.** Do not create documents on your own initiative. Allowed: documents the user explicitly requests (e.g. `platformAI/.ai/Tracking/BugReport_OTA.md`, `platformAI/.ai/Tracking/OTA_Pi_TestPlan.md`). Found bugs are recorded in a `DOC/*.md` bug file for user review.
5. **Language.** Reply to the user in Vietnamese; repo docs, code and identifiers in English.
6. **Ask, do not assume approval.** Builds, dependencies, clones, commits and destructive commands need the user's explicit order (see `rules/`).
