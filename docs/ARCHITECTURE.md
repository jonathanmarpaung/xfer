# XFER Architecture

XFER is structured into **four strict layers** with **one-way downward dependencies**. Lower layers never include headers from upper layers.

```text
+-----------------------------------------------------------------------+
| Layer 4: Apps & Engine                                                |
|   apps/cli/     apps/bench/     apps/linux/ (GTK4/Libadwaita, C11)    |
|   apps/windows/ (WinUI 3, C++/WinRT)                                  |
|   apps/android/ (Flutter Material 3 + thin Kotlin + C11 JNI)          |
|   src/engine/   (session, discovery, file_table, work_queue, vault)   |
+-----------------------------------------------------------------------+
                                   |
                                   v
+-----------------------------------------------------------------------+
| Layer 3: PAL & Transport DAL                                          |
|   src/platform/linux/   src/platform/windows/                         |
|   src/transport/tcp/    (tcp_posix.c, tcp_winsock.c)                  |
+-----------------------------------------------------------------------+
                                   |
                                   v
+-----------------------------------------------------------------------+
| Layer 2: OS-Free Core (C11)                                           |
|   src/core/ (codec, crypto_wrap, hash, compress, manifest, slab,      |
|              pool, spsc_ring, bitmap, log_ring, path_safe, uri,       |
|              xenc, discovery_codec, math_safe, mem_safe)              |
+-----------------------------------------------------------------------+
                                   |
                                   v
+-----------------------------------------------------------------------+
| Layer 1: Public ABI Contract                                          |
|   include/xfer/ (xfer.h, types.h, status.h, discovery.h,              |
|                  export.h, version.h.in)                              |
+-----------------------------------------------------------------------+
```

## Repository Directory Map

| Path | Responsibility |
| :--- | :--- |
| `include/xfer/` | Stable C11 public API: opaque handles (`XferSession *`, `XferDiscovery *`), `XferStatus`, and `struct_size`-versioned config structs. |
| `src/core/` | 100% OS-free C11 (`xfer_core` CMake OBJECT target; no Win32, POSIX, or Android feature macros). |
| `src/internal/` | Private headers shared between core, PAL, transport, and engine (never installed). |
| `src/platform/linux/` | POSIX/Linux PAL (`pal_lin_*.c`), with `#if defined(__ANDROID__)` adaptations. |
| `src/platform/windows/` | Win32 PAL (`pal_win_*.c`) using native handles, overlapped/synchronous I/O, BCrypt RNG, and IP Helper API. |
| `src/transport/tcp/` | Transport Driver Abstraction Layer (`transport_dal.h`) with `tcp_posix.c` (`sendmsg`/`readv`, `sendfile`, optional `TCP_CONGESTION=bbr`) and `tcp_winsock.c` (`WSASend`). |
| `src/engine/` | Session coordinator, sender/receiver dual-lane workers, async `DATA_BIND` pool, async finalizer (`xfer-fin`), UDP discovery, LRU open-file table, checkpoint state store, rate limiter, and `.xferenc` vault runner. |
| `apps/cli/` | Cross-platform command-line tool (`xfer-cli`). |
| `apps/linux/` | Native Linux GUI (`xfer-gui`): pure C11 GTK4 + Libadwaita + Cairo QR/sparkline renderer. |
| `apps/windows/` | Native Windows GUI (`xfer-gui.exe`): C++/WinRT WinUI 3 (Windows App SDK 1.6), unpackaged self-contained. |
| `apps/android/` | Flutter (Material 3) UI + thin Kotlin `ForegroundService` (`dataSync`) + CameraX/ZXing QR scanner + procedural C11 JNI bridge (`libxfer_jni.so`). |
| `apps/bench/` | Deterministic generator (`--gen-file`, `--gen-tree`) and 4-stage loopback profiler (`--profile`). |
| `third_party/` | Vendored submodules (`xxHash`, `lz4`, `monocypher`, `qrcodegen`, `utest`), plus optional `XFER_USE_SYSTEM_DEPS=ON` support. |
| `tests/` | `utest.h` unit and E2E loopback test suites, plus 4 `libFuzzer` harnesses under `tests/fuzz/`. |
| `cmake/` | `CompilerWarnings.cmake`, `Sanitizers.cmake`, `Submodules.cmake`, and `xferConfig.cmake.in`. |
| `.github/workflows/` | `ci.yml` (blocking format check + Linux/Windows/Android matrix) and `release.yml` (automated multi-platform GitHub Releases). |

## Dual-Lane Transfer Design

To avoid head-of-line blocking when mixing a 10 GB video with 50,000 tiny files, XFER splits every manifest into two lanes after `HELLO_ACK`:

- **Small file threshold:** `min(1 MiB, negotiated_slab_size / 4)` (e.g., 1 MiB when `slab_size = 4 MiB`).
- **Large Lane (`XFER_LANE_LARGE`):** Files `> threshold` are sliced into fixed-size slabs (default 4 MiB) and scheduled **heaviest-file-first** (`work_queue.c`). On the receiver, each file is written to an isolated `.part` staging file via `pwrite()`, then queued to the async finalizer (`xfer-fin`, when enabled) for `fsync()` + atomic rename.
- **Small Lane (`XFER_LANE_SMALL`):** Files `<= threshold` are sorted by `parent_dir_id` for locality and packed into contiguous `XFER_SLAB_SMALL_BUNDLE` slabs (`XferBundlePacker`), amortizing TCP and syscall overhead.
- **Directory indexing:** `ensureDirSeg()` uses an open-addressing hash map (`XferDirHash`) for O(D) manifest construction on deep/wide trees.
- **Zero-block skipping:** All-zero slabs are flagged with `XFER_SLAB_FLAG_ZERO_BLOCK` and transmitted with `wire_size = 0`.
- **Adaptive LZ4:** `xferMathShouldCompress()` samples up to **16 KiB** (6 KiB head + 6 KiB mid + 4 KiB tail) to estimate entropy; incompressible data is sent raw.
- **Scatter-gather & zero-copy:** Control frames and unthrottled data slabs use `sendVec()`/`recvVec()` (`sendmsg`/`readv` on POSIX, `WSASend` on Windows). Unthrottled plaintext `FAST_TCP_ONLY` large-lane sends use `sendFileZeroCopy()` (`sendfile()` on Linux) directly from disk.
- **`AEAD-Only` integrity:** When `XFER_INTEGRITY_AEAD_ONLY` is active with encryption, per-slab `XXH3-64` is skipped (`NO_HASH | AEAD`) while keeping adaptive LZ4 enabled.

## Memory & Resource Accounting

All hot-path memory is bounded at session startup:

| Component | Default (Desktop) | Default (Android) | Notes |
| :--- | :--- | :--- | :--- |
| `XferPool` | 128 MiB (32 × 4 MiB) | 32 MiB (≤4 GB RAM) / 64 MiB | 4 KiB-aligned; dynamic dual-lane quotas (`30/16` on desktop). |
| LZ4 scratch buffers | Up to 32 MiB | Up to 16 MiB | 1 buffer per worker channel; 0 when LZ4 is disabled. |
| Manifest arena | Up to 64 MiB | Up to 64 MiB | Dynamic up to `max_manifest_bytes` (hard max 256 MiB). |
| `XferOpenFileTable` | 64 open FDs | 64 open FDs | LRU cache preventing `EMFILE` when sending/receiving 10,000+ files. |
| `XferCtrlInbox` | 32 messages | 32 messages | Bounded queue between Control Reader and Coordinator threads. |
| `XferFinQueue` | 256 file IDs | 256 file IDs | Bounded queue between Receiver workers and `xfer-fin`. |
| `XferPendingBind` | 8 slots | 8 slots | Bounded async `DATA_BIND` accept pool on receiver. |
| `XferLogRing` | 256 entries | 256 entries | Drop-newest ring buffer. |

## Threading Model & Lock Ordering

A single `XferSession` owns the following threads:
1. **`xfer-coord` (Coordinator):** Runs `xferSessRunSender()` or `xferSessRunReceiver()`. Owns handshake, authentication, manifest sync, conflict prompts, channel setup, checkpointing, and finalization.
2. **`xfer-crx` (Control Reader — Receiver only):** Dedicated thread reading control frames from `ctrl_conn` into `XferCtrlInbox(32)`.
3. **`xfer-db` (Pending Bind Workers — Receiver only):** Up to 8 short-lived threads executing the 40-byte `DATA_BIND` read (1000 ms timeout) so idle sockets never stall `xfer-coord`.
4. **`xfer-fin` (Async Finalizer — Receiver only, optional):** Background thread draining `XferFinQueue(256)` to run `fsync()`, `mtime` update, and atomic rename without blocking `xfer-rd`.
5. **`xfer-sl` / `xfer-ss` (Sender workers):** Pull large-block tasks or small-file IDs from `XferWorkQueue`, read from disk (or `XferSourceProvider`), compress/encrypt, and send over their bound TCP channel.
6. **`xfer-rd` (Receiver workers):** One thread per accepted data channel. Receives slab header + payload + AEAD tag (and optional 16-byte `AT_REST` tag), verifies integrity, and writes to disk.

**Cancellation & Shutdown:** Every blocking socket `poll()`/`WSAPoll()` waits on both the socket FD and a per-session `XferPalCancel` (`eventfd` on Linux/Android, `WSAEvent` on Windows). Calling `xferSessionCancel()` triggers the cancel handle immediately, and exiting with `st != XFER_OK` shuts down `ctrl_conn` and active data channels so the peer exits without waiting for the 30-second idle timeout.

**Key invariants:**
- `XferOpenFileTable` always performs `open()`, `fsync()`, and `close()` **outside** its internal mutex `t->m`.
- Shared pointers (`pool`, `pool_waiter`, `file_table`) are published and read under `state_mtx`.
- `xferSessionDestroy()` must **never** be called from inside an event callback on `xfer-coord` (enforced by `XFER_ASSERT`).
- `XferHashState` stores `XXH3_state_t` with 63 bytes of internal padding and aligns the pointer to 64 bytes manually for SIMD safety.

## Native UI Architecture

- **Linux (`apps/linux/`):** Pure C11 GTK4 + Libadwaita app linking statically against `libxfer`. Native events marshal to the GLib main loop via `g_idle_add()`. CSS is embedded at build time via `EmbedCss.cmake`.
- **Windows (`apps/windows/`):** C++/WinRT WinUI 3 app linking statically against `xfer.lib`. `SessionHost` (`xfer_session_host.cpp`) adapts C callbacks to `DispatcherQueue::TryEnqueue()` on the UI thread; `ContentDialog` prompts run through a serial modal queue (`MainWindow_Dialogs.cpp`).
- **Android (`apps/android/`):** Flutter (Material 3) UI communicating over `MethodChannel` (`dev.xfer.android/control`, 19 methods) and `EventChannel` (`dev.xfer.android/events`) with `MainActivity.kt` and `XferTransferService.kt` (`ForegroundService`). `XferNative.kt` loads `libxfer_jni.so` (28 JNI bindings, statically linking `libxfer` with `-Wl,--exclude-libs,ALL` and `-Wl,-z,max-page-size=16384`).
