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

For Android update releases, use one stable release-signing key stored only in GitHub Actions Secrets; never commit signing material, expose it in logs/artifacts, or silently fall back to debug/unsigned signing. Publish signed APK releases only from `main`, use a unique tag and monotonically increasing `versionCode` (the release workflow's `github.run_number` is suitable), and preserve the package ID, signer, and supported ABIs for in-place upgrades. If signing secrets are unavailable, fail clearly and request their setup rather than publishing an incompatible APK. Keep pull-request builds non-publishing, document the repository/Release URL for optional Obtainium tracking, and do not require a new app or repository.
