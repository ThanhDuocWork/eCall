# Module: Services

Scope: `Services/` (except vendored AOSP code in `Services/servicemanager/libs/`). OTA specifics: `platformAI/.ai/modules/ota.md`.

## Layout

```
Services/<X>Srv/<X>MgrSrv/
├── CMakeLists.txt
├── inc/        <X>MgrSrv.h, helpers
├── src/        <X>MgrSrv.cpp, main.cpp
└── Scripts/    <X>MgrSrvCommandHandler.{h,cpp}   Commander plugin
```

- Services: `OtaMgrSrv`, `AudioMgrSrv` (simulated playback), `MqttMgrSrv` (simulated), `HMIMgrSrv` (keyboard keys, LED pattern).
- Every service derives from `svc::ServiceBase` (`Services/Common/ServiceBase/inc/ServiceBase.h`; commands arrive as `svc::CommandEvent`): binder thread validates (`supports_command`, `validate_command`) and posts; the service worker handles (`handle_command`, `handle_internal_event`); `respond` / `notify_all` reply. Service-specific threads start in `on_start` and stop in `on_stop`.
- `Scripts/<X>MgrSrvCommandHandler` is picked up by `Tools/Commander/src/gen.py` (it scans every service's Scripts folder). A new service needs this folder for Commander support.

## Binder contract (one shared AIDL)

- AIDL: `Services/Common/ServiceInterface/aidl/ServiceInterface/ServiceInterface.aidl` and `Services/Common/ServiceInterface/aidl/ServiceReceiver/ServiceReceiver.aidl`.
  - `int send_command(int id, String payload)`, `void register_receiver(in IBinder binder)`
  - `oneway void on_response(int id, int seq, int result, String payload)`, `oneway void on_notify(int id, String payload)`
  - The method names are snake_case in the AIDL, so the generated C++ (`BnServiceInterface`, `BpServiceReceiver`, ...) uses the same names. Transaction codes follow declaration order: keep the order when editing.
- Generated C++ in `Services/Common/ServiceInterface/inc/` and `Services/Common/ServiceInterface/src/` — never hand-edit; change the AIDL.
- Payloads are JSON strings (`utils::JsonPayload` in `Utils/JsonParser`).

## Command ids — `Services/Common/inc/ServiceDef.h` is the source of truth

| Range | Meaning | `send_command` returns |
|---|---|---|
| 1xx | ECallApp internal events (`Apps/EcallApp/inc/ParameterDef.h`) | — |
| 3xx | Request, expects `on_response` | seq > 0, or negative result |
| 5xx | One-way | 0, or negative result |
| 7xx | Notification via `on_notify` | — |
| ≥ 900 | Service-internal events (`svc::kServiceInternalBase`) | — |

- Tens digit = service: 0 OTA, 1 Audio, 2 MQTT, 3 HMI (e.g. 311 `svc::cmd::kAudioPlay`, logged as `AUDIO_PLAY`). Helpers: `svc::is_request`, `svc::is_one_way`, `svc::is_notify`, `svc::is_app_internal`, `svc::service_group`.
- Service names: `svc::name::kOta`, `kAudio`, `kMqtt`, `kHmi`.
- Results: `svc::result` (`kOk`, `kInvalidId`, `kBadPayload`, `kBusy`, `kTimeout`, `kNack`, `kIoError`, `kNotReady`); `svc::result_to_string` gives the log names (`OK`, `INVALID_ID`, ...).
- Timing: `svc::kResponseTimeoutMs` = 500 ms, `svc::kMaxRetries` = 3; the app derives its response deadline from them (`Apps/EcallApp/inc/ParameterDef.h`). `OtaMgrSrv` has its own UART copies in `Services/OtaSrv/OtaMgrSrv/inc/OtaDef.h`.
- Adding an id: add it to `Services/Common/inc/ServiceDef.h` (a `svc::cmd::k...` constant + its entry in `command_to_string`), the service's `supports_command`, its Commander handler (`add_alias`; the alias string users type stays camelCase, e.g. `otaTrigger`), and the app adapter. Keep the range/tens-digit scheme.

## Threading

- Binder threads only validate and post to the service worker; all state changes run on the worker.
- Never hold a mutex while calling a handler or making a Binder call.

## Run (on the Pi, as root)

`servicemanager` first, then the services, then `ECallApp`. See `DOC/Build.md` §4 and `README.md`.
