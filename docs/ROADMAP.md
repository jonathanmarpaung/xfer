# Roadmap & Open Contributor Tasks

This document tracks features that are **not yet implemented**, **known limitations**, and **concrete improvements** in XFER `v1.1.0`. Contributors are welcome to pick up any item—please open or comment on an issue first for `Medium` or `Large` tasks.

## Known Limitations in v1.1.0

1. **`XFER_CRYPTO_AT_REST` is disabled for live transfer sessions:** `xferSessionCreate()` and receiver `HELLO` reject `crypto_mode == 2` with `XFER_ERR_NOT_SUPPORTED`. The protocol constants (`XFER_MSG_AT_REST_META`, `XFER_MSG_AT_REST_RESUME`, `XFER_SLAB_FLAG_AT_REST`) are reserved, but streaming `.xferenc` encryption during transfer is not yet implemented. *(Standalone Vault `xfer-cli encrypt`/`decrypt` and Android Vault work fully.)*
2. **`XFER_CONFLICT_ASK` is disabled:** Interactive per-file conflict resolution during transfer is rejected with `XFER_ERR_NOT_SUPPORTED`. Use `rename`, `overwrite`, or `skip`.
3. **`XFER_USE_SYSTEM_DEPS=ON` is not wired:** `third_party/CMakeLists.txt` currently builds vendored submodules only and lacks `find_package()`/`pkg_check_modules()` branches.
4. **No `macOS` or `iOS` PAL:** Only Linux (including Android) and Windows are implemented under `src/platform/`.
5. **Android `gradle-wrapper.jar` is omitted from source ZIPs:** Keeps source archives pure text; CI uses `gradle/actions/setup-gradle@v4`.
6. **Android `format-check` is non-blocking:** `.github/workflows/ci.yml` sets `continue-on-error: true` on `format-check` as a transition safeguard.
7. **Synchronous `DATA_BIND` read in receiver coordinator:** Timeout was tightened from 5000 ms to 1000 ms in v1.1.0, but a dedicated pending-connection worker pool would eliminate coordinator stalls under Slowloris floods completely.

## Planned Features & Contributor Tasks

### Priority 1 — Core & Security
- [ ] **Streaming `XFER_CRYPTO_AT_REST` (`Large`, `src/engine/`, `apps/cli/`, `apps/gui/`, `apps/android/`):** Implement end-to-end streaming `.xferenc` encryption during live transfer using `XFER_MSG_AT_REST_META` / `XFER_MSG_AT_REST_RESUME`, plus E2E and resume tests.
- [ ] **Interactive `XFER_CONFLICT_ASK` (`Medium`, `src/engine/`, `apps/`):** Emit `XFER_EVT_CONFLICT_PROMPT`, pause the affected file until `xferSessionResolveConflict()` is called, and add UI dialogs.
- [ ] **Async `DATA_BIND` handshake (`Medium`, `src/engine/session_recv.c`):** Offload 40-byte `DATA_BIND` reads from `xfer-coord` with a bounded pending-connection cap (e.g., max 4).
- [ ] **Enforce `format-check` in CI (`Small`, `.github/workflows/ci.yml`):** Remove `continue-on-error: true` once all source files remain consistently formatted with `clang-format==21.1.6`.
- [ ] **System dependency support (`Small`, `third_party/CMakeLists.txt`):** Add `find_package()` / `pkg_check_modules()` branches when `XFER_USE_SYSTEM_DEPS=ON`.
- [ ] **Fuzzing targets (`Medium`, `tests/`):** Add `libFuzzer` harnesses for `codec.c`, `manifest.c`, `discovery_codec.c`, `uri.c`, and `gui_json.c`.

### Priority 2 — Desktop GUI & CLI
- [ ] **Multi-file queue in `xfer-gui` (`Small`, `apps/gui/`):** Currently `rpcSend` sends a single selected path; expand `rpcSend` and `app.js` to accept an array of paths.
- [ ] **Desktop Vault tab (`Medium`, `apps/gui/`):** Expose `xferVaultRun()` in the desktop web UI with progress updates (currently available in `xfer-cli` and Android).
- [ ] **Windows WebView2Loader bundling check (`Small`, `.github/workflows/release.yml`):** Verify whether `WebView2Loader.dll` is needed alongside `xfer-gui.exe` on clean Windows 10 machines without the static loader.
- [ ] **Zero-copy `sendfile()` path (`Medium`, `src/engine/session_send.c`):** Wire `transport->ops->sendFileZeroCopy` for plaintext large-lane transfers when `--no-lz4` is set.

### Priority 3 — Android App
- [ ] **Split `MainActivity.kt` into dedicated screen files (`Small`, `apps/android/`):** Move `SendScreen`, `ReceiveScreen`, `VaultScreen`, `SettingsScreen`, and a `ViewModel` (`XferController`) into `ui/screens/` as outlined in the architecture.
- [ ] **QR scanner torch toggle & permission rationale (`Small`, `apps/android/`):** Add flashlight toggle and a clear fallback message when `CAMERA` permission is denied.
- [ ] **Vault progress bar & passphrase confirmation (`Small`, `apps/android/`):** Pass a `VaultProgress` callback into `XferNative.vaultRun()` and add a confirm-passphrase field for encryption.
- [ ] **Settings UI completeness (`Small`, `apps/android/`):** Expose theme selector (`System`/`Light`/`Dark`), RAM pool budget (`32`/`64`/`128` MiB), max channels (`1..4`), and conflict policy (`rename`/`overwrite`/`skip`).
- [ ] **Storage free-space pre-check (`Small`, `apps/android/`):** Check `StatFs(filesDir.path).availableBytes` before starting a receive session.
- [ ] **Migrate `kotlinOptions` to `compilerOptions` (`Small`, `apps/android/app/build.gradle.kts`):** Silence the Kotlin 2.0 deprecation warning.
- [ ] **Optional `armeabi-v7a` ABI (`Small`, `apps/android/`):** Test and document 32-bit ARM support (`_FILE_OFFSET_BITS=64` is already enabled in root `CMakeLists.txt`).
- [ ] **Upgrade GitHub Actions to Node 24-native versions (`Small`, `.github/workflows/`):** Migrate `actions/checkout`, `actions/setup-java`, `actions/upload-artifact`, and `actions/download-artifact` when newer majors are ready.

### Priority 4 — New Platforms & Extensions
- [ ] **macOS PAL (`Large`, `src/platform/macos/`):** Implement `pal.h` and `pal_net.h` for Darwin (`kqueue`, `arc4random_buf`, `copyfile`/no `sync_file_range`), plus CI runner `macos-latest`.
- [ ] **IPv6 LAN discovery (`Medium`, `src/engine/discovery.c`):** Add IPv6 link-local multicast alongside `239.255.88.70`.
- [ ] **Optional kernel/RDMA/io_uring transport (`Large`, `src/transport/`, `drivers/`):** Implement alternative `XferTransportOps` backends using the existing `registerPool` / `unregisterPool` hooks.
