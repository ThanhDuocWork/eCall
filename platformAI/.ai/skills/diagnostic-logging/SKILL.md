---
name: diagnostic-logging
description: Use when writing or reviewing C++ code that logs, prints, or reports errors in eCall (Apps, Services, Utils) — which Logger macro to use, where printf/cout/cerr are allowed, and how to log state checks inside loops without flooding syslog.
---

# Diagnostic logging

Applies to all project code. Existing code is converted layer by layer (see `platformAI/.ai/rules/coding.md`).

## Logger

- Header: `Utils/Logger/inc/Logger.h`. Implementation: `Utils/Logger/src/Logger.cpp`.
- Macros: `printLog_EM`, `printLog_A`, `printLog_C`, `printLog_E`, `printLog_W`, `printLog_N`, `printLog_I`, `printLog_D` (syslog levels EMERG … DEBUG).
- Line format: `[I][OtaMgrSrv 5304 , 5310] [OtaMgrSrv][send_attempt:375] message` = `[level letter][process pid , tid] [tag][function:line] message`. Level letters: M A C E W N I D (EMERG … DEBUG).
- Tag: every `.cpp` that logs declares, right after its includes, `namespace { const char* const kLogTag = "StateMachine"; }` (file name without extension; `main.cpp` uses `"Main"`). A header that logs gives its class `static constexpr const char* kLogTag = "ClassName";`. A file without `kLogTag` fails to compile.
- Output: always syslog with tag `eCall` (`LOG_LOCAL0`); also stdout in the debug build (`-D_STD_LOG_`).
- printf-style format: pass `std::string` as `.c_str()`. One message is truncated at ~1000 bytes.
- Read logs on the Pi: `journalctl -t eCall`; copy to the PC with `Tools/pi-logs.sh`.

## Which macro

| Situation | Macro |
|---|---|
| A failure: call failed, bad input, timeout, I/O error | `printLog_E` |
| Details for debugging: payloads, ids, intermediate state | `printLog_D` |
| Recoverable oddity worth attention | `printLog_W` |
| Normal milestone (service started, state changed) | `printLog_I` |

Include the context needed to diagnose: command id (`svc::command_to_string`), result (`svc::result_to_string`), device/path, errno text.

## Forbidden output

- `printf`, `std::cout`, `std::cerr`, `puts`, `fprintf(stderr, ...)` are forbidden in project code.
- Exceptions:
  - `Tools/Commander` — CLI output meant for the user;
  - `*/Example/*` programs;
  - the Logger implementation itself (`Utils/Logger/src/Logger.cpp`).

## Logging in loops

Never log on every iteration of a polling/retry/read loop. Keep a flag and log on **state change** only:

| Event | Log |
|---|---|
| First failure | `printLog_E` once |
| Repeated identical failure | nothing, or `printLog_D` |
| Recovery | `printLog_I` once |

```cpp
bool link_down = false;
while (running_)
{
    bool ok = probe_link();
    if (!ok && !link_down)
    {
        printLog_E("UART link lost on %s", device_.c_str());
        link_down = true;
    }
    else if (ok && link_down)
    {
        printLog_I("UART link recovered on %s", device_.c_str());
        link_down = false;
    }
}
```

The same applies to retries: log the final outcome (e.g. TIMEOUT after `svc::kMaxRetries`), not every attempt (use `printLog_D` for attempts if needed).
