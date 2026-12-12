# Repo instructions

Treat `RM` as the game engine repository; Android applications and demonstrations are samples that live apart from the reusable engine core.

- Keep platform-independent engine code under `app/src/main/cpp/Engine/`.
- Keep Android NativeActivity integration under `app/src/main/cpp/Platform/Android/`.
- Keep renderer-specific code under `app/src/main/cpp/Graphics/Vulkan/`.
- Place new standalone apps or demos in a dedicated `samples/<sample-name>/` area.
- Prefer narrow interfaces and dependency injection; do not add sample-specific knowledge to engine classes.
- Avoid circular dependencies and third-party runtime dependencies unless isolated behind an engine interface.
- When changing native sources, update CMake and the Android APK build.
- For host-testable changes, add focused coverage in `tests/EngineCoreTests.cpp`.
- Run the smallest relevant build/test first, then the full engine test command or debug APK build when applicable.
- Update `README.md` when changing architecture or public entry points.

## Multi-agent task claiming

Before changing any file, read `docs/ARCHITECTURE.md`,
`docs/knowledge/COLLABORATION.md`, and run `python3 tools/kb.py onboard`.
Task ownership and state live in `docs/knowledge/tasks/`; never edit a task
claimed by another agent. Claim with
`python3 tools/kb.py task next --agent <id> --claim` and push the claim before
implementation. Renew the lease for long work, and use `task release` or
`task block` instead of leaving a silent claim. Complete the result file and
run `python3 tools/kb.py check` before closing a task. A claim does not
authorize merging: merge only after successful CI and owner authorization.

`docs/CURRENT_TASK.md` is a compatibility pointer to the active task, not a
second ownership registry. `docs/PROGRESS.md` is generated from task files.
