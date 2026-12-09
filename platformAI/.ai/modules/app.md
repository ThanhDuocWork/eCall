# Module: ECallApp

Scope: `Apps/EcallApp/`.

## Structure

| Path | Role |
|---|---|
| `Apps/EcallApp/inc/ECallApp.h` | App: owns both regions and the adapters, routes worker events (`handle_event`, `request_ota`) |
| `Apps/EcallApp/inc/ParameterDef.h` | 1xx internal event ids (`message::InternalMessage`, `message::id_to_string`), timer ids (`message::TimerId`), timeouts (`ecall::kXxxMs`, `ecall::response_guard_ms`) |
| `Apps/EcallApp/inc/StateMachine/IState.h` | State interface (`on_enter`, `on_exit`, `on_event`, `completion_target`) |
| `Apps/EcallApp/inc/StateMachine/StateMachine.h` | Generic machine with an explicit transition table (`add_transitions` with a `Transition` table, `transition_to`) |
| `Apps/EcallApp/inc/StateMachine/EventHelper.h` | Event predicates and app timers (`is_key`, `is_timer`, `is_response`, `event_field`, `start_timer`, `cancel_timer`) |
| `Apps/EcallApp/inc/StateMachine/ECallStates.h` | eCall region (`emergency_call::ECallRegion`) |
| `Apps/EcallApp/inc/StateMachine/OtaStates.h` | OTA region (`emergency_call::OtaRegion`); `OtaTrialState` is implemented in `Apps/EcallApp/src/StateMachine/OtaTrialState.cpp` |
| `Apps/EcallApp/inc/StateMachine/McuStatus.h` | `emergency_call::McuState` and `parse_mcu_status`: reads the 701/302 status JSON from `stateCode`, falls back to the `state` name, unknown or missing values map to `McuState::UNKNOWN` |
| `Apps/EcallApp/inc/Adapters/BinderAdapter.h` | `BinderAdapter<IService, BnReceiver>`: `connect`, reconnect with backoff, death watch (`on_binder_died`), send 3xx (`request`) and 5xx (`send_one_way`) |
| `Apps/EcallApp/inc/Adapters/` | `AudioAdapter`, `MqttAdapter`, `HMIAdapter`, `OtaAdapter` on top of `BinderAdapter` (`get_instance`, `play_audio`, `publish_msd`, `get_status`, `confirm`, ...) |

## Event-driven rules

- One worker thread (`Utils/MessageHandler`) runs all app logic. Binder callbacks, timers and other I/O threads only **post** events.
- Handlers run outside the MessageHandler lock. Never hold a mutex while calling a handler or making a Binder call.
- Adapter methods marked "worker only" must be called on the worker.
- Two regions run side by side: eCall and OTA. An OTA may start only while the eCall region is IDLE.
- Every state change goes through the transition table; add the transition explicitly when adding a state.
- OTA states compare MCU states as `McuState` values, never as strings; the MCU state to region state mapping used by reconciliation is one table in `Apps/EcallApp/src/StateMachine/OtaStates.cpp`.
- Singletons only for infrastructure; app state lives in `ECallApp` and the regions.

## Ids and timeouts

- Service ids and results: `Services/Common/inc/ServiceDef.h` (see `platformAI/.ai/modules/services.md`).
- Internal 1xx events and timers: `Apps/EcallApp/inc/ParameterDef.h`.

## Style

Naming and formatting follow `platformAI/.ai/rules/coding.md` and the root `.clang-format`. The app is converted: namespace `emergency_call`, snake_case functions, `snake_case_` members, `kPascalCase` constants, PascalCase enum types with UPPER_SNAKE values.
