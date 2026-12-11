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

Before changing any file, read `docs/AGENT_CONSTITUTION.md` (especially section
10), `docs/CURRENT_TASK.md`, `docs/PROGRESS.md`, and the latest reports/logs.
Never edit a task already claimed `IN_PROGRESS` by another agent. Publish the
claim (`IN_PROGRESS`, agent id, UTC time, branch, scope) with a commit and push
before implementation. Keep the heartbeat and next action current, and write a
complete HANDOFF before stopping. A claim does not authorize merging: merge
only after successful CI and owner authorization.
