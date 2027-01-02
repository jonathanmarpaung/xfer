# XFER v2.0.0

XFER **v2.0.0** is a major release that replaces the legacy WebView desktop GUI and Jetpack Compose Android app with **three native user interfaces**—**GTK4 + Libadwaita** (Linux), **WinUI 3 / C++/WinRT** (Windows), and **Flutter** (Android)—all sharing the upgraded **C11 `libxfer` v2.0** engine and backward-compatible `RFC-001` (v1.0) wire protocol.

## Highlights

### Native User Interfaces
- **Linux (`apps/linux/`):** Pure C11 **GTK4 (>= 4.12) + Libadwaita (>= 1.5)** app linked statically against `libxfer`. Includes a 4-tab layout (**Send**, **Receive**, **Vault**, **Settings**), multi-file/folder queue with drag-and-drop, Cairo QR code renderer, 60-sample throughput sparkline, offline Vault, TOFU device trust, and adaptive narrow-window navigation.
- **Windows (`apps/windows/`):** Native **WinUI 3 (Windows App SDK 1.6) / C++/WinRT** unpackaged self-contained app with Mica Alt backdrop, custom title bar, inline transfer overlay, serial `ContentDialog` queue, drag-and-drop, offline Vault, and TOFU device trust.
- **Android (`apps/android/`):** **Flutter (Material 3)** UI with zero third-party `pub.dev` plugins, backed by a thin Kotlin `ForegroundService` (`dataSync`), CameraX + ZXing offline QR scanner (with torch toggle), UDP LAN announce while receiving, `StatFs` free-space pre-check, zero-copy SAF lazy FD streaming, Android Share Sheet integration, `FLAG_SECURE` on sensitive screens, and 16 KB page-aligned `libxfer_jni.so`.

### Core Engine, Protocol & Performance (`libxfer` v2.0)
- **Streaming `XFER_CRYPTO_AT_REST`:** Encrypts files directly into `.xferenc` (Argon2id + XChaCha20-Poly1305) while streaming over the wire, decryptable with `xferFileDecrypt()` or the Vault tab.
- **Interactive `XFER_CONFLICT_ASK`:** Live per-file conflict resolution prompts (**Keep Both**, **Overwrite**, **Skip**) across CLI, Linux, Windows, and Android.
- **`XFER_INTEGRITY_AEAD_ONLY`:** Skips redundant per-slab `XXH3-64` hashing when AEAD encryption is active while keeping adaptive LZ4 compression enabled.
- **Throughput & Scalability:** `sendVec()`/`recvVec()` scatter-gather I/O, 16 KiB entropy sampling, O(D) directory hash map in `ensureDirSeg()`, `sendfile()` zero-copy fast-TCP path, optional `TCP_CONGESTION=bbr` (Linux), and an asynchronous receiver finalizer thread (`xfer-fin`).
- **Profiling (`xfer-bench`):** Added 4-stage timing counters (`prof_disk_ns`, `prof_cpu_ns`, `prof_crypto_ns`, `prof_net_ns`) and `xfer-bench --gen-tree` / `--profile` plus `benchmarks/run_bench.py`.
- **Backward Compatibility:** Wire-compatible with XFER v1.1.0 for `transit`, `none`, and `fast-tcp` transfers.

### Security, Hardening & Fixes
- **Async `DATA_BIND` Accept Pool:** Bounded 8-slot pending bind pool on the receiver with sender retry backoff (`bindCh`) to resist idle-socket (Slowloris) floods.
- **TOFU Helpers:** Added `xferSessionGetPeerPubkey()` and `xferPubkeyFingerprint()` to verify and remember trusted peer identities.
- **Fuzzing:** Added 4 `libFuzzer` harnesses under `tests/fuzz/` (`codec`, `manifest`, `discovery`, `uri`).
- **Concurrency & Reliability:**
  - Synchronized `pool`, `pool_waiter`, and `file_table` publication under `state_mtx` (resolved ThreadSanitizer data race).
  - Shut down `ctrl_conn` and active data channels immediately on error or cancellation to prevent 30-second peer stalls.
  - Synchronized `XFER_STATE_PAUSED` and `PAUSE`/`RESUME` control frames.
  - Fixed `large_blocks_done` accounting on `XFER_CONFLICT_SKIP`, `.xferenc` collision checks during auto-rename, `NULL` guard in `xferPoolWaiterRelease()`, and Android `AtomicLong` session handle guards.
  - Disabled resume checkpoints for `XFER_CRYPTO_AT_REST` sessions (until `AT_REST_RESUME` key reuse is implemented) and truncated `.part` files on fresh header writes.

### CLI & Build System
- **CLI v2.0:** Added `--aead-only`, `--bbr`, `--no-async-finalize`, `--conflict ask`, `[IPv6]:port` parsing, C11 `_Atomic` event flags, clean EOF handling on `stdin` prompts, and 20 ms poll responsiveness.
- **Build & CI:** Added `XFER_USE_SYSTEM_DEPS=ON`, `win-core-static` preset, blocking `clang-format==21.1.6` check, graceful submodule checks in `cmake/Submodules.cmake`, and pinned Flutter `3.29.3` in workflows.
- **Removed:** Legacy WebView desktop GUI (`apps/gui/`), `cmake/EmbedAssets.cmake`, `tests/test_cli_gui.c`, `third_party/webview`, `third_party/nfd`, and legacy Jetpack Compose UI screens.

## Upgrade Notes (from v1.1.0)

- **Windows & Linux:** The old WebView-based `xfer-gui` is removed. Windows now ships as an unpackaged self-contained WinUI 3 bundle inside the `.zip` archive (extract the entire folder before launching `xfer-gui.exe`). Linux requires `libgtk-4-1` and `libadwaita-1-0`.
- **Android:** Uninstall any previous debug APK signed with a different key before installing the new APK.

## Included Assets

| Platform | Files |
| :--- | :--- |
| **Windows (x64)** | `xfer-cli-windows-x64.exe`, `xfer-v2.0.0-windows-x64.zip` *(contains self-contained `xfer-gui.exe` + runtime + `xfer-cli.exe`)* |
| **Linux (x86_64)** | `xfer-cli-linux-x86_64`, `xfer-gui-linux-x86_64`, `xfer-v2.0.0-linux-x86_64.tar.gz`, `xfer-v2.0.0-linux-x86_64.deb` |
| **Android** | `xfer-v2.0.0-android-release.apk` *(or `xfer-v2.0.0-android-debug.apk` if keystore secrets are not configured)* |
| **Checksums** | `SHA256SUMS.txt` |

## Verification

Verify your download integrity using `SHA256SUMS.txt`:

```bash
sha256sum -c SHA256SUMS.txt --ignore-missing
```
