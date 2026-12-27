# Module: Utils

Scope: `Utils/`. Shared libraries used by services and the app. Changes here affect every binary — keep APIs stable.

Everything in `Utils/` (except the vendored `Utils/JsonParser/Libs/`) is in `namespace utils`: use `utils::MessageHandler`, `utils::EventData`, `utils::JsonPayload`, ... or a narrow `using utils::X;` inside a source file. Never `using namespace` in a header. The `printLog_*` macros stay global and expand to `::utils::print_log`, so they work from any namespace. They pass the file-level (or in-class) `kLogTag`, so each logging file must declare one.

| Library | Path | Notes |
|---|---|---|
| Logger | `Utils/Logger/inc/Logger.h` | `printLog_*` macros → syslog tag `eCall`; stdout with `_STD_LOG_`. Rules: `platformAI/.ai/skills/diagnostic-logging/SKILL.md` |
| MessageHandler | `Utils/MessageHandler/inc/MessageHandler.h` | Single worker thread + event queue; handlers run outside the lock; `is_worker_thread()` |
| TimerHandler | `Utils/TimerHandler/` | Timer with a timeout callback; the callback should only post to the worker. `active`/`duration` are atomic, behind `is_active`/`set_active`/`duration`/`set_duration` |
| ApplicationBase | `Utils/ApplicationBase/inc/ApplicationBase.h` | Process lifecycle: `on_create`, `on_boot_completed`, wait for SIGINT/SIGTERM (`SignalWaiter`), `on_destroy` |
| ReceiverRegistry | `Utils/ReceiverRegistry/inc/ReceiverRegistry.h` | Registered Binder receivers per caller pid |
| ServiceDeathRecipient | `Utils/ServiceDeathRecipient/inc/ServiceDeathRecipient.h` | Binder death notifications (`utils::ServiceDeathRecipient`) |
| JsonPayload | `Utils/JsonParser/inc/JsonPayload.h` | JSON payloads over json-c (the old `JsonParser` class was removed) |
| GpioRaspberryPi, LedHandle, Button | `Utils/GpioRaspberryPi/`, `Utils/LedHandle/`, `Utils/Button/` | Pi GPIO; pins in `DOC/pin_IO.md`. `set_direction`/`set_value` return false on a sysfs failure; `get_value` returns the last value read on failure |
| Utils | `Utils/Utils/inc/Utils.h` | `utils::to_std_string` (String16 to UTF-8) |
| SignalWaiter | `Utils/ApplicationBase/inc/SignalWaiter.h` | `utils::block_termination_signals`, `utils::wait_termination_signal` |

- `*/Example/*` programs are demos; `printf`/`cout` are allowed there only.
- Thread rules: never hold a mutex while calling a handler or a Binder method; I/O threads only post.
- Singletons are allowed here only for infrastructure (logger, message handler, registries).
