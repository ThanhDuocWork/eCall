# AGENTS.md — entry point for AI assistants (Tier 0)

eCall for Raspberry Pi 4 (ARM64): Android-style Binder services + an event-driven app + OTA over UART to an ESP32 MCU.

All AI instructions live in `platformAI/.ai/`. Read them in this order before acting:

1. `platformAI/.ai/README.md` — tiers and index of every instruction file
2. `platformAI/.ai/Constitution.md` — what the project is and how we work
3. `platformAI/.ai/skills/security-requirement/SKILL.md`
4. `platformAI/.ai/skills/diagnostic-logging/SKILL.md`
5. `platformAI/.ai/skills/clean-code-cpp/SKILL.md`
6. `platformAI/.ai/rules/coding.md`, `platformAI/.ai/rules/git.md`, `platformAI/.ai/rules/build.md`
7. The module file for the area you touch:

| Area | Module file |
|---|---|
| `Services/OtaSrv/`, UART protocol, `Tools/esp32_sim.py` | `platformAI/.ai/modules/ota.md` |
| `Services/` (all services, Binder, ids, Commander plugins) | `platformAI/.ai/modules/services.md` |
| `Apps/EcallApp/` | `platformAI/.ai/modules/app.md` |
| `Utils/` | `platformAI/.ai/modules/utils.md` |
| `build.sh`, `docker/`, `Tools/`, Pi deployment | `platformAI/.ai/modules/tools-build.md` |

Claude Code also loads `platformAI/.ai/CLAUDE.md` (orchestrator role and subagent workflow) through the root `CLAUDE.md`.

Language: reply to the user in Vietnamese; write repo docs and code in English.
