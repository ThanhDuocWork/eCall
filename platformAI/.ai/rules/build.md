# Build, test and run rules

- **Do not build, compile, lint, run tests or run the app** unless the user explicitly orders it. The user builds and verifies.
- When the user orders it, the orchestrator writes in the subagent prompt: `User ordered: <exact command or scope>`. Run only what was ordered.
- Without an order: suggest the exact commands the user can run (see `platformAI/.ai/modules/tools-build.md` and `DOC/Build.md`).
- Never touch real hardware, the Pi, or real services unless ordered (no `ssh`, no `insmod`, no `sudo` runs).
- Report the commands run and their results plainly, including failures.
