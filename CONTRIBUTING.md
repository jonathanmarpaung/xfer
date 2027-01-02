# Contributing to XFER

Thank you for your interest in contributing to XFER. Before starting a large change, check [docs/ROADMAP.md](docs/ROADMAP.md) or open an issue to align on design and scope.

## Core Design Philosophy

XFER follows an **explicit, bounded, and procedural** philosophy:
- **No hidden allocations on hot paths:** Reuse `XferPool` slabs and fixed-size buffers.
- **Strict downward layering:** `src/core/` must remain 100% OS-free C11 (no Win32, POSIX, or Android headers).
- **Minimal dependencies:** Avoid heavy frameworks (no C++ OOP in `libxfer` or JNI, no embedded WebView, no Hilt/Dagger/Gson in Android, zero third-party `pub.dev` runtime plugins in Flutter).
- **Standard `en-US`:** All code comments, identifiers, logs, UI text, commit messages, and docs must be in English (`en-US`).

## Getting Started

1. Fork the repository and clone with submodules:
   ```bash
   git clone --recursive https://github.com/<your-username>/xfer.git
   cd xfer
   ```
   *(If you forgot `--recursive`, run `./scripts/bootstrap_deps.sh` on Linux or `.\scripts\bootstrap_deps.ps1` on Windows.)*
2. Read [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md), [docs/V2_SPEC.md](docs/V2_SPEC.md), and [docs/FLOW_AND_LIFECYCLE.md](docs/FLOW_AND_LIFECYCLE.md).
3. Create a feature branch from `main`:
   ```bash
   git checkout -b feat/your-topic
   ```

## Formatting (`clang-format` 21.1.6)

CI enforces formatting (blocking) against `.clang-format` using **`clang-format==21.1.6`**. To avoid version mismatch diffs:

- **Linux:**
  ```bash
  python3 -m venv /tmp/cf-venv && /tmp/cf-venv/pip install -q clang-format==21.1.6
  find include src apps/cli apps/linux apps/bench apps/android/android/app/src/main/cpp tests \
    -type f \( -name '*.c' -o -name '*.h' -o -name '*.cpp' \) -print0 \
    | xargs -0 /tmp/cf-venv/bin/clang-format -i
  rm -rf /tmp/cf-venv
  ```
- **Windows (PowerShell):**
  ```powershell
  python -m venv "$env:TEMP\cf-venv"
  & "$env:TEMP\cf-venv\Scripts\pip" install -q clang-format==21.1.6
  Get-ChildItem -Path include,src,apps\cli,apps\linux,apps\bench,apps\android\android\app\src\main\cpp,tests -Recurse -Include *.c,*.h,*.cpp |
    ForEach-Object { & "$env:TEMP\cf-venv\Scripts\clang-format.exe" -i $_.FullName }
  Remove-Item -Recurse -Force "$env:TEMP\cf-venv"
  ```

See [docs/STYLE_GUIDE.md](docs/STYLE_GUIDE.md) for full C11, C++/WinRT, Flutter/Dart, Kotlin, and CMake coding standards.

## Testing Requirements

Before opening a pull request, run the checks relevant to your change:
- **Core / Engine / PAL (Linux):**
  ```bash
  cmake --preset linux-asan && cmake --build --preset linux-asan && ctest --preset linux-asan
  CC=clang CXX=clang++ cmake --preset linux-tsan && cmake --build --preset linux-tsan && ctest --preset linux-tsan
  ```
- **Linux GTK4 GUI:**
  ```bash
  cmake --preset linux-release -DXFER_BUILD_GUI=ON && cmake --build --preset linux-release
  ```
- **Windows (MSVC + WinUI 3):**
  ```powershell
  cmake --preset win-release -DXFER_BUILD_GUI=OFF && cmake --build --preset win-release && ctest --preset win-release
  cmake --preset win-core-static && cmake --build --preset win-core-static
  nuget restore apps\windows\packages.config -PackagesDirectory apps\windows\packages
  msbuild apps\windows\XferWindows.sln /p:Configuration=Release /p:Platform=x64 /m
  ```
  Note: MSVC compiles `libxfer` with `/W4 /WX`—watch out for uninitialized locals (`C4701`), unreferenced parameters (`C4100`), and truncating constant casts (`C4310`).
- **Android (Flutter + NDK):**
  ```bash
  cd apps/android && flutter pub get && flutter analyze --no-fatal-infos && flutter build apk --debug
  ```
- **Hot-path changes:** Include before/after benchmark numbers using `xfer-bench` / `benchmarks/run_bench.py`.

## Commit Messages

Use [Conventional Commits](https://www.conventionalcommits.org/):
- `feat(core): ...`, `feat(linux): ...`, `feat(windows): ...`, `feat(android): ...`, `feat(cli): ...`
- `fix(pal): ...`, `fix(engine): ...`, `fix(ci): ...`
- `security(core): ...`
- `docs: ...`, `test: ...`, `refactor: ...`, `build(cmake): ...`

## Pull Request Checklist

- [ ] Code compiles cleanly with zero warnings on your target platform(s).
- [ ] Formatted with `clang-format==21.1.6` (for C/C++ files).
- [ ] All relevant unit and E2E tests pass (including new tests for bug fixes or features).
- [ ] No banned C functions (`strcpy`, `strcat`, `sprintf`, `gets`, `strncpy`, `atoi`, etc.).
- [ ] Documentation updated (`docs/ROADMAP.md`, `docs/CLI_REFERENCE.md`, etc.) if behavior changed.
- [ ] `CHANGELOG.md` updated for user-visible changes.
