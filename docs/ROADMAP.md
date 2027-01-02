# Roadmap & Open Contributor Tasks

This document tracks features completed in `v2.0.0`, remaining known limitations, and concrete improvements for future releases. Contributors are welcome to pick up any open item—please open or comment on an issue first for `Medium` or `Large` tasks.

## Known Limitations in v2.0.0

1. **No resume for `XFER_CRYPTO_AT_REST` sessions:** Resume checkpoints are forcibly disabled when `crypto_mode == 2` until `AT_REST_RESUME` (`0x14`) per-file key/nonce reuse is implemented. Interrupted `AT_REST` transfers restart cleanly from byte 0.
2. **No `macOS` or `iOS` PAL:** Only Linux (including Android) and Windows are implemented under `src/platform/`.
3. **Android CI pinned to Flutter `3.29.3`:** Matches Gradle 8.9 / AGP 8.7.3. Upgrading to Flutter 3.47+ will require upgrading Gradle/AGP and migrating `package:flutter/material.dart` imports to `package:material_ui/material_ui.dart`.
4. **No IPv6 UDP LAN discovery:** Transfer sockets support `[IPv6]:port`, while LAN discovery currently uses IPv4 multicast (`239.255.88.70`).
5. **Android `gradle-wrapper.jar` is omitted from source archives:** Keeps source archives pure text; `flutter build` / CI manages Gradle automatically.

## Completed in v2.0.0

- [x] **Streaming `XFER_CRYPTO_AT_REST`** via `XFER_MSG_AT_REST_META` (`0x13`) and `XFER_SLAB_FLAG_AT_REST` (`bit 5`).
- [x] **Interactive `XFER_CONFLICT_ASK`** across CLI, Linux GTK4, Windows WinUI 3, and Android Flutter.
- [x] **Async `DATA_BIND` accept pool** (8 bounded pending slots) with sender retry backoff.
- [x] **Native Linux GUI (GTK4 + Libadwaita)** and **Native Windows GUI (WinUI 3 / C++/WinRT)** with multi-file queue, drag-and-drop, offline Vault tab, and TOFU trust (replacing legacy WebView `apps/gui/`).
- [x] **Flutter Android app (Material 3)** with modular screens, QR torch toggle, permission rationale, Vault progress & passphrase confirmation, full Settings UI, `StatFs` free-space pre-check, UDP LAN announce while receiving, and `compilerOptions`.
- [x] **Performance upgrades:** `XFER_INTEGRITY_AEAD_ONLY`, `sendVec()`/`recvVec()`, 16 KiB entropy sampling, O(D) directory hash map, zero-copy `sendfile()` on fast-TCP, optional Linux TCP BBR, async receiver finalizer (`xfer-fin`), and 4-stage `xfer-bench` profiling.
- [x] **Blocking `format-check`** in CI (`clang-format==21.1.6`), `XFER_USE_SYSTEM_DEPS=ON`, and 4 `libFuzzer` harnesses (`tests/fuzz/`).

## Planned Features & Contributor Tasks

### Priority 1 — Core & Security
- [ ] **`AT_REST_RESUME` (`Medium`, `src/engine/`):** Implement `XFER_MSG_AT_REST_RESUME` (`0x14`) so interrupted streaming `.xferenc` transfers can resume safely without nonce reuse.
- [ ] **Continuous fuzzing corpus & CI job (`Small`, `.github/workflows/`, `tests/fuzz/`):** Run short time-boxed `libFuzzer` smoke runs on PRs or scheduled nightly builds.
- [ ] **TOFU management UI (`Small`, `apps/linux/`, `apps/windows/`, `apps/android/`):** Add a list/revoke screen in Settings for saved peer fingerprints (`trusted.ini` / `DataStore`).
- [ ] **Windows `xfer_test_security_provider` parity (`Small`, `tests/`):** Enable the non-POSIX subset of `test_security_and_provider.c` (`AT_REST`, `AEAD_ONLY`, `CONFLICT_ASK`, TOFU) on Windows CI.

### Priority 2 — Android & CI Maintenance
- [ ] **Upgrade Android toolchain to Flutter 3.47+ / Gradle 9 / AGP 9 (`Medium`, `apps/android/`, `.github/workflows/`):** Migrate `package:flutter/material.dart` to `package:material_ui/material_ui.dart` and replace `DropdownButtonFormField.value` with `initialValue`.
- [ ] **Optional `armeabi-v7a` ABI (`Small`, `apps/android/`):** Test and document 32-bit ARM support (`_FILE_OFFSET_BITS=64` is already enabled in root `CMakeLists.txt`).
- [ ] **Upgrade GitHub Actions to Node 24-native majors (`Small`, `.github/workflows/`):** Migrate `actions/checkout`, `actions/setup-java`, `ilammy/msvc-dev-cmd`, and artifact actions to silence Node 20 deprecation warnings.

### Priority 3 — New Platforms & Extensions
- [ ] **macOS PAL (`Large`, `src/platform/macos/`):** Implement `pal.h` and `pal_net.h` for Darwin (`kqueue`, `arc4random_buf`), plus CI runner `macos-latest`.
- [ ] **IPv6 LAN discovery (`Medium`, `src/engine/discovery.c`):** Add IPv6 link-local multicast alongside `239.255.88.70`.
- [ ] **Optional kernel/RDMA/io_uring transport (`Large`, `src/transport/`, `drivers/`):** Implement alternative `XferTransportOps` backends using the existing `registerPool` / `unregisterPool` hooks.
