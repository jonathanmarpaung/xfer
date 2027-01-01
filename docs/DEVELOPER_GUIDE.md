# XFER Developer Guide

## Prerequisites

- **Linux:** `cmake` (≥ 3.22.1; ≥ 3.24 for `CMakePresets.json`), `ninja-build`, `gcc` or `clang`, `pkg-config`. For `xfer-gui`: `libgtk-3-dev` and `libwebkit2gtk-4.1-dev`.
- **Windows:** Visual Studio 2022/2026 (MSVC with C11 atomics), CMake, Ninja. WebView2 SDK is fetched automatically by `third_party/webview` when building the GUI.
- **Android:** See [ANDROID_GUIDE.md](ANDROID_GUIDE.md).

## Fetching Dependencies

If you extracted a source ZIP instead of cloning with `git clone --recursive`:
```bash
./scripts/bootstrap_deps.sh              # Linux (all deps)
./scripts/bootstrap_deps.sh --core-only  # Linux (core/Android deps only)
```
```powershell
.\scripts\bootstrap_deps.ps1           # Windows (PowerShell)
```

### Third-Party Dependency Matrix

| Library | Path | Pinned Version | Used By |
| :--- | :--- | :--- | :--- |
| `xxHash` | `third_party/xxHash` | `v0.8.2` | `xfer_core` (`XXH_NAMESPACE=XFER_INT_`) |
| `lz4` | `third_party/lz4` | `v1.10.0` | `xfer_core` (optional via `XFER_ENABLE_LZ4`) |
| `Monocypher` | `third_party/monocypher` | `4.0.2` | `xfer_core` (optional via `XFER_ENABLE_CRYPTO`) |
| `QR-Code-generator` | `third_party/qrcodegen` | `v1.8.0` | `xfer-cli`, `xfer-gui` |
| `webview` | `third_party/webview` | `0.12.0` | `xfer-gui` |
| `nativefiledialog-extended` | `third_party/nfd` | `v1.2.1` | `xfer-gui` |
| `utest.h` | `third_party/utest` | latest pinned | `tests/` |

## CMake Presets

Defined in `CMakePresets.json`:

| Preset | Purpose |
| :--- | :--- |
| `linux-debug` / `win-debug` | Debug symbols + tests |
| `linux-release` / `win-release` | Optimized release + tests |
| `linux-asan` / `win-asan` | AddressSanitizer + UBSan (`GUI=OFF`) |
| `linux-tsan` | ThreadSanitizer (`GUI=OFF`, recommended with `clang`) |
| `linux-core-only` / `win-core-only` | Shared `libxfer` only (no CLI, GUI, bench, or tests) |

### Key CMake Options

- `XFER_BUILD_SHARED` (`OFF`): Build `libxfer` as a shared library (`.so`/`.dll`).
- `XFER_BUILD_CLI` / `XFER_BUILD_GUI` / `XFER_BUILD_BENCH` / `XFER_BUILD_TESTS`: Default `ON` when top-level, `OFF` when included via `add_subdirectory()`.
- `XFER_ENABLE_LZ4` (`ON`) / `XFER_ENABLE_CRYPTO` (`ON`).
- `XFER_ENABLE_WERROR` (`ON` when top-level): Treat warnings as errors.
- `XFER_ENABLE_INSTALL` (`ON` when top-level): Generate install rules and CPack config.
- `XFER_GUI_LINUX_PORTAL` (`OFF`): Use `xdg-desktop-portal` for `nfd` on Linux.
- `XFER_SANITIZER` (`NONE`, `ASAN_UBSAN`, `TSAN`).

## Running Tests

```bash
ctest --preset linux-release --output-on-failure
```

| Test Target | Scope |
| :--- | :--- |
| `xfer_test_core` | Version, status, math/mem safety, pool, SPSC ring, bitmap, log ring, codec, path sanitization, slab, manifest, URI, xenc, crypto SAS/AEAD |
| `xfer_test_pal_net` | RNG, file I/O, atomic rename, TCP cancel/eventfd |
| `xfer_test_engine_e2e` | Loopback transfer (encrypted & plaintext), `.xferstate` roundtrip |
| `xfer_test_security_provider` | Unix-only: `AT_REST`/`ASK` rejection, `XferSourceProvider` lazy FD & deep-copy, `ESPIPE` pipe handling, quote-aware `gui_json` |
| `xfer_test_cli_gui` | CLI arg parsing, GUI JSON/config/QR helpers |

When `XFER_BUILD_SHARED=ON`, white-box tests link directly against the internal `OBJECT` libraries so `libxfer.so` can keep `-fvisibility=hidden`.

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

- **`.github/workflows/ci.yml` (`XFER CI`):** Runs on `push` to `main` and pull requests. Checks `format-check` (`clang-format==21.1.6`), `linux-gcc-asan`, `linux-clang-tsan`, `linux-feature-matrix` (`no-crypto-no-lz4`, `shared-lib`, `full-gui`), `windows-msvc-release`, and `android-debug`.
- **`.github/workflows/release.yml` (`XFER Release`):** Runs on pushing a `v*` tag or manually via `workflow_dispatch`. Builds Windows x64, Linux x86_64, and Android APKs in parallel, generates `SHA256SUMS.txt`, loads `docs/RELEASE_NOTES_<tag>.md` if present, and publishes via `gh release create` (or updates assets with `--clobber` if the tag already exists).
