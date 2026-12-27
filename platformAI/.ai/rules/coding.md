# Coding rules

These rules apply to **all** project code, old and new. Code that does not match yet is converted layer by layer; when you touch such code, follow these rules and the `clean-code-cpp` skill, not the surrounding style.

## Language level

- Code must compile as **C++11**. The debug build uses `-std=c++0x -Werror` (`build.sh`); release uses `-std=c++17 -Werror`.
- No C++14+ features: no `std::make_unique`, generic lambdas, `auto` return type deduction, `std::optional`, structured bindings, `if constexpr`, binary literals, digit separators, `[[nodiscard]]`, etc.
- Code must be warning-free (`-Werror`).

## Naming, formatting, comments, Clean Code

The naming convention, the Allman/`.clang-format` formatting, the comment rule and the Clean Code checklist are in `platformAI/.ai/skills/clean-code-cpp/SKILL.md`. Read it before writing, reviewing or refactoring C/C++ code. In short: snake_case functions and variables, PascalCase types, `kPascalCase` constants, `snake_case_` private members, Allman braces, no comments in `.cpp`, one line above each function declaration in headers, functions of about 40 lines or fewer.

## Dependencies

- No new libraries, packages, frameworks or tools without user approval (stop block `CẦN XIN PHÉP THÊM DEPENDENCY`, see `platformAI/.ai/CLAUDE.md`).
- Use what is already in the repo: `Utils/*`, `utils::JsonPayload` in `Utils/JsonParser` (json-c), the vendored Binder libs.

## Generated files — never hand-edit

| Output | Generator / source |
|---|---|
| `Services/Common/ServiceInterface/inc/`, `Services/Common/ServiceInterface/src/` | AIDL in `Services/Common/ServiceInterface/aidl/` + its `Makefile` |
| `Tools/Commander/inc/CommandService.h`, `Tools/Commander/src/CMakeLists.txt` | `Tools/Commander/src/gen.py` (scans each service's `Scripts/`) |

If a generated file needs a renamed name, change its generator or its AIDL source. Do not modify the vendored AOSP code in `Services/servicemanager/libs/` or the vendored json-c in `Utils/JsonParser/Libs/` unless the task is explicitly about it.

## Error handling and design

- Handle errors and edge cases explicitly; never swallow errors. Log failures with `printLog_E` (every logging file declares `kLogTag`) (see `platformAI/.ai/skills/diagnostic-logging/SKILL.md`).
- Never hard-code secrets, tokens, passwords or host addresses.
- Keep changes small and inside the requested scope; no drive-by refactoring.
