# XFER Developer Guide

## Prerequisites

- **Linux:** `cmake` (≥ 3.22.1; ≥ 3.24 for `CMakePresets.json`), `ninja-build`, `gcc` or `clang`, `pkg-config`. For `xfer-gui`: `libgtk-4-dev` (≥ 4.12), `libadwaita-1-dev` (≥ 1.5), and `libcairo2-dev`.
- **Windows:** Visual Studio 2022/2026 (MSVC with C11 atomics + Windows App SDK C++ workload), CMake, Ninja, and `nuget.exe`. See [WINDOWS_GUIDE.md](WINDOWS_GUIDE.md).
- **Android:** Flutter SDK (≥ 3.27.0; CI pins `3.29.3`), JDK 17, Android SDK 35, NDK `27.2.12479018`, CMake `3.22.1`. See [ANDROID_GUIDE.md](ANDROID_GUIDE.md).

## Fetching Dependencies

If you extracted a source ZIP instead of cloning with `git clone --recursive`:
```bash
./scripts/bootstrap_deps.sh              # Linux (all deps)
./scripts/bootstrap_deps.sh --core-only  # Linux (core/Android deps only)
```
```powershell
.\scripts\bootstrap_deps.ps1             # Windows (PowerShell)
```

### Third-Party Dependency Matrix

| Library | Path | Pinned Version | Used By |
| :--- | :--- | :--- | :--- |
| `xxHash` | `third_party/xxHash` | `v0.8.2` | `xfer_core` (`XXH_NAMESPACE=XFER_INT_`) |
| `lz4` | `third_party/lz4` | `v1.10.0` | `xfer_core` (optional via `XFER_ENABLE_LZ4`) |
| `Monocypher` | `third_party/monocypher` | `4.0.2` | `xfer_core` (optional via `XFER_ENABLE_CRYPTO`) |
| `QR-Code-generator` | `third_party/qrcodegen` | `v1.8.0` | `xfer-cli`, `apps/linux`, `apps/windows` |
| `utest.h` | `third_party/utest` | latest pinned | `tests/` |

*(Note: `apps/windows/packages.config` restores `Microsoft.WindowsAppSDK`, `Microsoft.Windows.CppWinRT`, `Microsoft.Windows.SDK.BuildTools`, and `Microsoft.Web.WebView2` via NuGet. `Microsoft.Web.WebView2` is only required at build time because `Microsoft.UI.Xaml.winmd` references its metadata during `cppwinrt` projection; XFER does not use WebView2 for rendering.)*

Pass `-DXFER_USE_SYSTEM_DEPS=ON` to resolve `xxHash`, `lz4`, `monocypher` (≥ 4.0), and `qrcodegen` via `pkg-config` / `find_library()` instead of `third_party/`.

## CMake Presets

Defined in `CMakePresets.json`:

| Preset | Purpose |
| :--- | :--- |
| `linux-debug` / `win-debug` | Debug symbols + tests |
| `linux-release` / `win-release` | Optimized release + tests |
| `linux-asan` / `win-asan` | AddressSanitizer + UBSan (`GUI=OFF`) |
| `linux-tsan` | ThreadSanitizer (`GUI=OFF`, recommended with `clang`) |
| `linux-core-only` / `win-core-only` | Shared `libxfer` only (no CLI, GUI, bench, or tests) |
| `win-core-static` | Static `xfer.lib` only (prerequisite for `apps/windows/XferWindows.sln`) |

### Key CMake Options

- `XFER_BUILD_SHARED` (`OFF`): Build `libxfer` as a shared library (`.so`/`.dll`).
- `XFER_BUILD_CLI` / `XFER_BUILD_GUI` / `XFER_BUILD_BENCH` / `XFER_BUILD_TESTS`: Default `ON` when top-level, `OFF` when included via `add_subdirectory()`.
- `XFER_BUILD_FUZZERS` (`OFF`): Build 4 `libFuzzer` targets (`tests/fuzz/fuzz_{codec,manifest,discovery,uri}.c`, Clang only).
- `XFER_ENABLE_LZ4` (`ON`) / `XFER_ENABLE_CRYPTO` (`ON`).
- `XFER_USE_SYSTEM_DEPS` (`OFF`): Use system-installed libraries instead of `third_party/`.
- `XFER_AUTO_SUBMODULE` (`ON` when top-level): Auto-initialize tracked missing submodules (gracefully skipped if a path is not in the Git index).
- `XFER_ENABLE_WERROR` (`ON` when top-level): Treat warnings as errors.
- `XFER_ENABLE_INSTALL` (`ON` when top-level): Generate install rules and CPack config.
- `XFER_SANITIZER` (`NONE`, `ASAN_UBSAN`, `TSAN`).

## Running Tests & Fuzzers

```bash
ctest --preset linux-release --output-on-failure
```

| Test Target | Scope |
| :--- | :--- |
| `xfer_test_core` | Version, status, math/mem safety, pool, SPSC ring, bitmap, log ring, codec (`NO_HASH\|AEAD`), path sanitization, slab, manifest, URI, xenc, crypto SAS/AEAD |
| `xfer_test_pal_net` | RNG, file I/O, atomic rename, TCP cancel/eventfd |
| `xfer_test_engine_e2e` | Loopback transfer (encrypted & plaintext), `.xferstate` roundtrip |
| `xfer_test_security_provider` | Unix-only: `AT_REST`/`ASK`/`AEAD_ONLY` validation, `XferSourceProvider` lazy FD & deep-copy, `ESPIPE` pipe handling, TOFU fingerprint determinism, `CONFLICT_ASK` + zero-copy `fast-tcp`, `AEAD_ONLY` + peer pubkey, streaming `AT_REST` E2E + decrypt |
| `xfer_test_cli` | CLI arg parsing (including v2.0 flags & mutual exclusion), terminal sanitization, byte formatting |

When `XFER_BUILD_SHARED=ON`, white-box tests link directly against the internal `OBJECT` libraries so `libxfer.so` keeps `-fvisibility=hidden`.

```bash
# Build & run libFuzzer targets (Clang)
CC=clang cmake -S . -B build-fuzz -G Ninja -DXFER_BUILD_FUZZERS=ON -DXFER_BUILD_GUI=OFF -DXFER_BUILD_TESTS=OFF
cmake --build build-fuzz
./build-fuzz/bin/xfer_fuzz_codec -max_total_time=60
```

## Embedding `libxfer`

### Via `add_subdirectory()`
```cmake
add_subdirectory(path/to/xfer EXCLUDE_FROM_ALL)
target_link_libraries(my_app PRIVATE xfer::xfer)
```

### Custom Source Provider (`XferSourceProvider`)
To stream files without raw filesystem paths (e.g., Android SAF):
- Populate `XferSourceProvider` (`struct_size`, `entries`, `entry_count`, `flags`, `open_fd`, `user_data`).
- Set `cfg.source_provider = &provider` (and leave `cfg.source_paths = NULL`, `cfg.source_count = 0`).
- `xferSessionCreate()` deep-copies `entries` and `rel_path`, so you may free them immediately after it returns.
- `open_fd` must be thread-safe and transfer ownership of the returned `int fd` to `libxfer` (which closes it via the 64-FD LRU table).

## CI/CD & Automated Releases

- **`.github/workflows/ci.yml` (`XFER CI`):** Runs on `push` to `main` and pull requests. Checks blocking `format-check` (`clang-format==21.1.6`), `linux-gcc-asan`, `linux-clang-tsan`, `linux-feature-matrix` (`no-crypto-no-lz4`, `shared-lib`, `full-gui-gtk4`), `windows-msvc-release` (CMake + WinUI 3 MSBuild), and `android-flutter-debug` (Flutter `3.29.3`).
- **`.github/workflows/release.yml` (`XFER Release`):** Runs on pushing a `v*` tag or manually via `workflow_dispatch`. Builds Windows x64, Linux x86_64, and Android APKs in parallel, generates `SHA256SUMS.txt`, loads `docs/RELEASE_NOTES_<tag>.md` if present, and publishes via `gh release create` (or updates assets with `--clobber` if the tag already exists).
