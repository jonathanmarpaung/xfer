# XFER v1.1.0

XFER **v1.1.0** introduces the official **Android companion app** sharing the exact same C11 `libxfer` engine and `RFC-001` wire protocol (v1.0) as Windows and Linux, alongside **11 security hardening fixes** and automated multi-platform GitHub Releases.

## Highlights

### Android Companion App (`apps/android/`)
- **Native UI:** Built with Kotlin and Jetpack Compose (Material 3), matching the 4-tab desktop layout (**Send**, **Receive**, **Vault**, **Settings**) with edge-to-edge display and dynamic light/dark theme support.
- **Offline QR Pairing:** Built-in CameraX + ZXing QR scanner (no Google Play Services required) to scan `xfer://v1?...` URIs directly from desktop or another phone, plus a QR code generator for receiving.
- **Zero-Copy SAF Streaming:** Sends files and folders via Android's Storage Access Framework (SAF) using lazy `ParcelFileDescriptor` callbacks—no temporary duplication of large files.
- **Background-Safe Transfers:** Runs inside a `ForegroundService` (`dataSync`) with progress notifications, Pause/Resume/Cancel controls, `MulticastLock`, `WifiLock`, and `PARTIAL_WAKE_LOCK`.
- **Android 15 Ready:** Targets API 35 (`minSdk 26`, `arm64-v8a` & `x86_64`) with **16 KB page-size alignment** (`-Wl,-z,max-page-size=16384`) on `libxfer_jni.so` and `onTimeout()` handling.
- **Share Sheet & Privacy:** Supports `ACTION_SEND` / `ACTION_SEND_MULTIPLE` (restricted strictly to `content://` URIs) and enables `FLAG_SECURE` during 6-digit SAS verification and inside the Vault tab.

### Core & NDK (`libxfer` v1.1.0)
- Added `XferSourceProvider` and `xferPalFileWrapFd()` for thread-safe, LRU-bounded (64 FD) lazy FD streaming.
- Added `XFER_OS_ANDROID = 5` to `XferOsKind` (fully backward-compatible with v1.0 wire protocol).
- Android Bionic compatibility: `arc4random_buf()` for RNG, cellular interface filtering (`rmnet*`, `ccmni*`, `pdp*`, `clat*`, `dummy*`), hotspot interface prioritization, `ESPIPE` mapping for non-seekable virtual documents, and `#ifdef SO_MAX_PACING_RATE` guard.
- Automated `.github/workflows/release.yml` generating Windows x64, Linux x86_64, and Android APKs with `SHA256SUMS.txt`.

### Security & Hardening
- Explicitly rejects `XFER_CRYPTO_AT_REST` and `XFER_CONFLICT_ASK` at session creation with `XFER_ERR_NOT_SUPPORTED` (use the standalone **Vault** feature for `.xferenc` Argon2id + XChaCha20-Poly1305 encryption).
- Fixed integer truncation and lane confusion on small-file bundles (`block_count == 0u` and `uint64_t` size check).
- Rejected AEAD/encrypted frame flags on plaintext sessions and blocked replay of already-completed small files.
- Verified exact completion counts (`files_done + files_skipped` and `large_blocks_done`) before sending `SESSION_DONE`.
- Shortened `DATA_BIND` accept timeout to `1000 ms` to mitigate coordinator blocking, and verified sender IP on UDP `GOODBYE` beacons.
- Switched Vault encryption/decryption writes to atomic `.xfertmp` + `fsync()` + rename.
- Guarded allocation multiplications with `xferSafeMulSize()`, replaced `atoi()` with strict `strtoul()` port validation (`1..65535`), escaped JSON strings in CLI `--json` output, and made `gui_json.c` key lookup string-aware.

## Included Assets

| Platform | Files |
| :--- | :--- |
| **Windows (x64)** | `xfer-cli-windows-x64.exe`, `xfer-gui-windows-x64.exe`, `xfer-v1.1.0-windows-x64.zip` |
| **Linux (x86_64)** | `xfer-cli-linux-x86_64`, `xfer-gui-linux-x86_64`, `xfer-v1.1.0-linux-x86_64.tar.gz`, `xfer-v1.1.0-linux-x86_64.deb` |
| **Android** | `xfer-v1.1.0-android-release.apk` *(or `xfer-v1.1.0-android-debug.apk` if keystore secrets are not configured)* |
| **Checksums** | `SHA256SUMS.txt` |

## Verification

Verify your download integrity using `SHA256SUMS.txt`:

```bash
sha256sum -c SHA256SUMS.txt --ignore-missing
```
