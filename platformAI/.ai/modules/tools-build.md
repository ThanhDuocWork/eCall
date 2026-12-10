# Module: Tools and build

Scope: `build.sh`, `CMakeLists.txt`, `docker/`, `Tools/`. Do not run any of these unless the user orders it (`platformAI/.ai/rules/build.md`).

## Build

| Item | Path / fact |
|---|---|
| Build script | `build.sh` (code generation, then CMake). Debug: `-std=c++0x -Werror -g -D_STD_LOG_`; release: `-std=c++17 -Werror` |
| Cross build for the Pi 4 (ARM64) | `docker/Dockerfile`, `docker/toolchain-arm64.cmake`, guide `DOC/Docker.md` |
| Build, deploy, run, test | `DOC/Build.md` |
| Outputs | `output/`, `output-arm64/` (gitignored) |

Commands to suggest to the user: see `DOC/Build.md` §1 and `DOC/Docker.md`; do not invent flags — read `build.sh` usage first.

## Tools

| Tool | Path | Purpose |
|---|---|---|
| Commander | `Tools/Commander/` | CLI client: `sudo ./commander <Service> <id\|alias> ['<json>']`. `printf`/`cout` allowed (user output) |
| Commander codegen | `Tools/Commander/src/gen.py` | Generates `Tools/Commander/inc/CommandService.h` and `Tools/Commander/src/CMakeLists.txt` from every service's Scripts folder (never hand-edit the outputs) |
| ESP32 simulator | `Tools/esp32_sim.py` | MCU side of the OTA UART protocol |
| Pi logs | `Tools/pi-logs.sh` | Copies Pi syslog (`eCall` tag) into `Logs/` (gitignored); host from `Tools/pi.conf` (gitignored) |
| Pi commands | `DOC/toolPi4.md` | tmux test session, log copy, stop |

## Pi runtime

- Binder driver modules and `servicemanager`: `Services/servicemanager/` (`project.sh insmod`), all programs run with `sudo`.
- Privilege and sudoers rules: `platformAI/.ai/skills/security-requirement/SKILL.md`.
