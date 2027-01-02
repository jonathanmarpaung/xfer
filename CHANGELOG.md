# Changelog

## [2.0.0] - 2027-01-02

### Added
- **Native Linux GUI (`apps/linux/`):** GTK4 (>= 4.12) + Libadwaita (>= 1.5) C11 app linking directly to `libxfer`, replacing the WebView GUI. Includes multi-file queue, drag-and-drop, Cairo QR renderer, 60-sample sparkline, offline Vault tab, TOFU device trust, and adaptive narrow-window navigation.
- **Native Windows GUI (`apps/windows/`):** WinUI 3 (Windows App SDK 1.6) C++/WinRT unpackaged self-contained app with Mica Alt backdrop, custom title bar, inline transfer overlay, serial `ContentDialog` queue, drag-and-drop, offline Vault tab, and TOFU device trust.
- **Flutter Android App (`apps/android/`):** Material 3 Flutter UI backed by a thin Kotlin `ForegroundService` (with `AtomicLong` lifecycle guards and UDP LAN announce on receive), CameraX + ZXing QR scanner with torch toggle, `StatFs` free-space pre-check, zero-copy SAF lazy FD streaming, and zero third-party `pub.dev` plugins.
- **Streaming `XFER_CRYPTO_AT_REST`:** End-to-end encrypted `.xferenc` streaming during transfer, directly decryptable by `xferFileDecrypt()`.
- **Interactive `XFER_CONFLICT_ASK`:** Live per-file conflict prompts across CLI, Linux GTK4, Windows WinUI 3, and Android Flutter.
- **Performance & Profiling (`libxfer` v2.0):** `sendVec()`/`recvVec()` scatter-gather I/O, `XFER_INTEGRITY_AEAD_ONLY` (skip redundant `XXH3-64` when AEAD is active), 16 KiB entropy sampling, O(D) directory hash map in `ensureDirSeg()`, `sendfile()` zero-copy fast-TCP path, `TCP_CONGESTION=bbr` option, async receiver finalizer (`xfer-fin`), and 4-stage `XferStats` profiling (`xfer-bench --gen-tree` / `--profile`).
- **Security & Fuzzing:** Async `DATA_BIND` accept pool (8 pending slots) with sender retry backoff, `xferSessionGetPeerPubkey()` / `xferPubkeyFingerprint()` for TOFU, and 4 `libFuzzer` harnesses (`tests/fuzz/`).
- **CLI v2.0:** Added `--aead-only`, `--bbr`, `--no-async-finalize`, `--conflict ask`, `[IPv6]:port` support, C11 `_Atomic` event flags, EOF handling on stdin prompts, and 20 ms poll loop responsiveness.
- **Build System:** Full `XFER_USE_SYSTEM_DEPS=ON` support in `third_party/CMakeLists.txt`, `win-core-static` preset, and `docs/V2_SPEC.md`, `docs/LINUX_GUIDE.md`, `docs/WINDOWS_GUIDE.md`, `docs/RELEASE_NOTES_v2.0.0.md`.

### Changed
- Bumped `libxfer` version to `2.0.0` (maintains backward compatibility with `RFC-001` v1.0 wire protocol for `transit`, `none`, and `fast-tcp`).
- Updated `xferSessionPause()` / `xferSessionResume()` to synchronize `XFER_STATE_PAUSED` and emit `PAUSE`/`RESUME` control frames.
- Made CI `format-check` (`clang-format==21.1.6`) blocking again.

### Fixed
- Synchronized `s->pool`, `s->pool_waiter`, and `s->file_table` publication under `s->state_mtx` (TSan data race fix).
- Shut down `ctrl_conn` and active data channels immediately on error/cancel to prevent 30-second peer stalls.
- Incremented `large_blocks_done` when skipping large files via `XFER_CONFLICT_SKIP`.
- Included `.xferenc` suffix when checking auto-rename collisions in `AT_REST` mode.
- Forced `enable_resume = false` for `AT_REST` sessions and truncated `.part` files on fresh 128-byte header writes until `AT_REST_RESUME` key reuse is implemented.
- Added explicit `NULL` guard in `xferPoolWaiterRelease()`.

### Removed
- Legacy WebView desktop GUI (`apps/gui/`), `cmake/EmbedAssets.cmake`, `tests/test_cli_gui.c`, `third_party/webview`, `third_party/nfd`, and old Jetpack Compose UI screens.

## [1.1.0] - 2027-01-01
- Initial Android companion app (Jetpack Compose + JNI), `XferSourceProvider`, 11 security hardening fixes, and automated GitHub Releases.

## [1.0.0] - 2026-12-20
- Initial release of `libxfer`, `xfer-cli`, and `xfer-gui` for Windows and Linux.
