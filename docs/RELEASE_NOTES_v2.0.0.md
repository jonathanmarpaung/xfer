# XFER v2.0.0

XFER **v2.0.0** replaces the legacy WebView GUI and Jetpack Compose app with **three native user interfaces**—**GTK4 + Libadwaita** (Linux), **WinUI 3 / C++/WinRT** (Windows), and **Flutter** (Android)—all powered by the upgraded **C11 `libxfer` v2.0** engine.

## Highlights

- **Zero WebView, Zero Bloat:** Removed `apps/gui/`, `third_party/webview`, and `third_party/nfd`.
- **Native Linux (`apps/linux/`):** Pure C11 GTK4 + Libadwaita with multi-file queue, drag-and-drop, Cairo QR pairing, offline Vault tab, TOFU trust, and adaptive narrow-window navigation.
- **Native Windows (`apps/windows/`):** C++/WinRT WinUI 3 (unpackaged self-contained) with Mica Alt backdrop, custom title bar, inline transfer overlay, serial modal queue, drag-and-drop, Vault tab, and TOFU trust.
- **Flutter Android (`apps/android/`):** Material 3 UI with zero third-party `pub.dev` plugins, backed by a thin Kotlin `ForegroundService`, CameraX + ZXing QR scanner (with torch toggle), UDP LAN announce while receiving, `StatFs` free-space pre-check, zero-copy SAF streaming, and 16 KB page-aligned `libxfer_jni.so`.
- **Engine & Protocol:** Streaming `XFER_CRYPTO_AT_REST`, interactive `XFER_CONFLICT_ASK`, `XFER_INTEGRITY_AEAD_ONLY`, `sendVec()`/`recvVec()` scatter-gather I/O, 16 KiB entropy sampling, O(D) directory hash map, `sendfile()` fast-TCP zero-copy, `TCP_CONGESTION=bbr`, async `DATA_BIND` pool (8 pending slots) with retry backoff, async receiver finalizer (`xfer-fin`), and 4 `libFuzzer` harnesses.
- **CLI v2.0:** `--aead-only`, `--bbr`, `--no-async-finalize`, `--conflict ask`, `[IPv6]:port`, atomic event flags, EOF prompt handling, and 20 ms poll responsiveness.
- **Backward Compatibility:** Wire-compatible with XFER v1.1.0 for `transit`, `none`, and `fast-tcp` transfers.

## Verification

```bash
sha256sum -c SHA256SUMS.txt --ignore-missing
```
