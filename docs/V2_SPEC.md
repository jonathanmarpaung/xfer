# XFER v2.0.0 Architecture, C API & Design System Specification

**Status:** Locked · **Wire Protocol:** `RFC-001` v1.0 (extended with `NO_HASH|AEAD` and streaming `AT_REST`)

## 1. Monorepo Layout

```text
apps/
├── cli/      # C11 cross-platform CLI (xfer-cli)
├── bench/    # C11 generator & 4-stage profiler (xfer-bench)
├── linux/    # Native GTK4 + Libadwaita GUI (C11, static link to libxfer)
├── windows/  # Native WinUI 3 GUI (C++/WinRT, unpackaged self-contained)
└── android/  # Flutter (Material 3) + thin Kotlin ForegroundService + xfer_jni.c
```

## 2. C API v2.0 Additions (`include/xfer/`)

- `XFER_INTEGRITY_AEAD_ONLY = 2`: Skips redundant `XXH3-64` per-slab hashing when AEAD is active while keeping adaptive LZ4 enabled. Requires `crypto_mode != XFER_CRYPTO_NONE`.
- `XferConfig`: `enable_bbr` (default `false`), `enable_async_finalize` (default `true`), `XFER_CRYPTO_AT_REST` (sender requires passphrase; resume disabled until `AT_REST_RESUME`), `XFER_CONFLICT_ASK` (requires `event_cb`).
- `XferStats`: `prof_disk_ns`, `prof_cpu_ns`, `prof_crypto_ns`, `prof_net_ns`.
- TOFU helpers: `xferSessionGetPeerPubkey(sess, out_pk32, out_valid)` and `xferPubkeyFingerprint(out_hex[65], pk32)`.

## 3. Shared Design System (GTK4, WinUI 3, Flutter)

| Token | Value | Notes |
| :--- | :--- | :--- |
| Primary Accent | `#2563EB` (Light) / `#3B82F6` (Dark) | Shared across all 3 platforms |
| Success / Error | `#16A34A` / `#DC2626` | Progress bars & status badges |
| Surfaces | Native system materials | Libadwaita (Linux), Mica Alt (Windows), Material 3 tonal (Android) |
| Numerals | `tabular-nums` (`tnum`) | Prevents jitter on speeds, byte counters, ETA, and SAS codes |
| Navigation | `Send`, `Receive`, `Vault`, `Settings` | Identical 4-tab layout and `en-US` terminology |
| Throughput Graph | 60 bounded samples (30 s at 2 Hz) | Zero external chart libraries |
