---
name: clean-code-cpp
description: Use when writing, reviewing or refactoring C/C++ code in eCall (Apps, Services, Utils, Tools) — naming convention, Allman/.clang-format formatting, the comment rule, function size, design rules and code smells.
---

# Clean Code for C/C++ in eCall

Applies to **all** project code, old and new. Existing code is converted layer by layer; when you touch code that does not match yet, use this convention, not the surrounding style.

## 1. Naming

| Item | Convention | Example |
|---|---|---|
| Local variable, parameter | snake_case | `retry_count` |
| Function, method (free and member) | snake_case | `read_uart_data()` |
| C struct type | snake_case_t | `uart_config_t` |
| C++ class, struct | PascalCase | `UartManager` |
| Enum type | PascalCase | `OtaState` |
| Enum value | UPPER_SNAKE_CASE | `OTA_IDLE` |
| C++ constant (`constexpr`/`const` at namespace or class scope) | kPascalCase | `kMaxRetryCount` |
| Macro | UPPER_SNAKE_CASE | `UART_BUFFER_SIZE` |
| Private/protected data member | snake_case_ | `retry_count_` |
| Public data member of a plain struct | snake_case | `delay_time` |
| Namespace | lowercase snake_case | `ota`, `svc`, `emergency_call` |

- **Module naming:** C free functions take a module prefix (`uart_read`). C++ code uses a per-module namespace.
- **Exceptions** (keep their spelling):
  - the Logger macros `printLog_A/C/E/EM/W/N/I/D`;
  - names imposed by external APIs: overrides and calls of libbinder/Android (`onTransact`, `binderDied`, `addService`, `getService`, `checkService`, `joinThreadPool`, `startThreadPool`, `interface_cast`, `asBinder`, `linkToDeath`, ...), the fixed parts of aidl-cpp output (`onTransact`, `Bn`/`Bp`/`I` class prefixes, `_aidl_return`; the AIDL method names themselves are snake_case: `send_command`, `register_receiver`, `on_response`, `on_notify`), json-c, POSIX, termios, the C++ standard library, ESP-IDF names in docs;
  - **file names** are not renamed (keeps CMake stable); a new file is named after its main class.

## 2. Formatting

- Reference: the repo root `.clang-format` (based on `Microsoft`): **Allman braces**, 4 spaces, no tabs, 120 columns, no space before `(` in calls and declarations, pointer/reference attached to the type (`int* p`, `const std::string& s`), `SortIncludes: false` (include order is never changed).
- `clang-format` is a developer tool, not a build dependency. Run it from the repo root so it picks up `.clang-format`:

```sh
clang-format -i --style=file path/to/File.cpp path/to/File.h
clang-format --dry-run --Werror --style=file path/to/File.cpp
```

- Format only the files of the layer being converted or the code you write. Do not reformat other layers in the same change; keep diffs reviewable.
- Never format generated or vendored code (`Services/Common/ServiceInterface/inc|src`, `Tools/Commander/inc/CommandService.h`, `Services/servicemanager/libs/`, `Utils/JsonParser/Libs/`).

## 3. Comments

- No comments in `.cpp` files or scripts.
- Headers (`.h`/`.hpp`): only one short line directly above each function declaration, saying what it does.
- Every other comment is removed: trailing comments, block comments, commented-out code. Say it in code instead (names, small functions, named constants).

## 4. Clean Code checklist

Based on https://gist.github.com/wojteklu/73c6914cc446146b8b533c0988cf8d29.

**Names**
- Descriptive, unambiguous, pronounceable, searchable; meaningful distinctions; no encodings or type prefixes.
- No magic numbers: use a named `kConstant`.

**Functions**
- Small: target about **40 lines or fewer**.
- Do one thing; one level of abstraction.
- Few arguments; no flag arguments (split the function instead).
- No hidden side effects; the name says everything it does.

**Design**
- Prefer a table or polymorphism over a long `if/else` or `switch`.
- Keep threading code separate from logic (threads only post events; logic runs on the worker).
- Law of Demeter: a class talks only to its direct dependencies.
- DRY: no duplicated logic.
- Keep configurable data at high levels; use dependency injection; prevent over-configurability.
- Small classes that do one thing; few instance variables; a base class knows nothing about its derivatives.

**Understandability**
- Be consistent; use explanatory variables; encapsulate boundary conditions.
- Prefer value objects to primitive types; avoid negative conditionals.
- Avoid logical dependency between methods of a class.
- Declare variables close to their use; caller above callee; related code close together.

**Code smells**
- Rigidity: a small change causes a cascade of changes.
- Fragility: the code breaks in many places after one change.
- Immobility: parts cannot be reused elsewhere.
- Needless complexity, needless repetition, opacity (hard to understand).

## 5. Before / after

Before:

```cpp
class LedHandle {
public:
    bool ConfigBlink(uint64_t timeLow, uint64_t timeHigh);  // blink LED
private:
    uint64_t timeLow;   // Port time is low
};

void LedHandle::playLedPattern(ENUM_LED_PATTERN ledPattern) {
    std::cout << "play" << std::endl;
    if (ledPattern == LED_PATTERN_UI_00_01) { ConfigBlink(500, 500); }
    else if (ledPattern == LED_PATTERN_UI_00_02) { ConfigBlink(1000, 1000); }
}
```

After:

```cpp
class LedHandle
{
public:
    // Configure the blink low and high times of an output pin
    bool config_blink(uint64_t time_low, uint64_t time_high);

private:
    uint64_t time_low_;
};

static const LedPattern kLedPatterns[] = {
    LedPattern(LED_PATTERN_UI_00_01, 500, 500),
    LedPattern(LED_PATTERN_UI_00_02, 1000, 1000),
};

void LedHandle::play_led_pattern(LedPatternId pattern_id)
{
    printLog_D("Play LED pattern %d", static_cast<int>(pattern_id));
    for (size_t i = 0; i < sizeof(kLedPatterns) / sizeof(kLedPatterns[0]); ++i)
    {
        if (kLedPatterns[i].id == pattern_id)
        {
            config_blink(kLedPatterns[i].time_low_ms, kLedPatterns[i].time_high_ms);
        }
    }
}
```
