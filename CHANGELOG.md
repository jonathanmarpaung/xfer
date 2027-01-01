# Changelog

## [1.1.0] - 2027-01-01

### Added
- Android companion app (`apps/android/`) using Kotlin, Jetpack Compose (Material 3), CameraX + ZXing offline QR scanner, `ForegroundService`, SAF lazy FD sending, and `MediaStore` export.
- Procedural C11 JNI bridge (`libxfer_jni.so`) with 16 KB page-size alignment for Android 15.
- `XferSourceProvider` & `xferPalFileWrapFd()` in `libxfer` for zero-copy SAF streaming, plus `XFER_OS_ANDROID = 5` and Android Bionic compatibility (`arc4random_buf`, cellular NIC filtering, `ESPIPE` mapping, `SO_MAX_PACING_RATE` guard).
- Automated `.github/workflows/release.yml` for Windows x64, Linux x86_64, and Android APKs with `SHA256SUMS.txt`.

### Security
- Explicitly reject `XFER_CRYPTO_AT_REST` and `XFER_CONFLICT_ASK` at session creation (Option A; use standalone Vault for `.xferenc` encryption).
- Fixed small-bundle integer truncation (`uint64_t` comparison + `block_count == 0u` check), rejected AEAD flags on plaintext sessions, blocked `small_done` replay, and verified completion counts before `SESSION_DONE`.
- Shortened `DATA_BIND` accept timeout to 1000 ms, verified sender IP on UDP `GOODBYE`, switched Vault writes to atomic `.xfertmp` + rename, guarded allocation multiplications with `xferSafeMulSize`, replaced `atoi()` with strict `strtoul()`, escaped JSON strings in CLI `--json`, and made `gui_json.c` key lookup string-aware.

## [1.0.0] - 2027-01-01

### Added
- Initial release of `libxfer` (C11), `xfer-cli`, `xfer-bench`, and `xfer-gui` (`webview/webview` + NFD).
- Dual-lane parallel TCP engine with bounded 4 KiB-aligned `XferPool`, lock-free `SpscRing`, dynamic LPT work queue, and unified 4 MiB slabs.
- Monocypher 4.x encryption (`X25519`, `BLAKE2b`, `XChaCha20-Poly1305`, `Argon2id`) with Commit-then-Reveal SAS, QR URIs, and offline `.xferenc` vault.
- Crash-consistent staging (`.xfer_sessions/`) and atomic `.xferstate` resume checkpoints.
- UDP multicast/broadcast LAN discovery (port `47910`, `239.255.88.70`) with multi-NIC priority scoring and 64-peer flood cap.
