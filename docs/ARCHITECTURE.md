# XFER Architecture

XFER is structured into **four strict layers** with **one-way downward dependencies**. Lower layers never include headers from upper layers.

```text
+-------------------------------------------------------------------+
| Layer 4: Apps & Engine                                            |
|   apps/cli/   apps/gui/   apps/bench/   apps/android/ (Kotlin/JNI)|
|   src/engine/ (session, discovery, file_table, work_queue, vault) |
+-------------------------------------------------------------------+
                                 |
                                 v
+-------------------------------------------------------------------+
| Layer 3: PAL & Transport DAL                                      |
|   src/platform/linux/   src/platform/windows/                     |
|   src/transport/tcp/    (tcp_posix.c, tcp_winsock.c)              |
+-------------------------------------------------------------------+
                                 |
                                 v
+-------------------------------------------------------------------+
| Layer 2: OS-Free Core (C11)                                       |
|   src/core/ (codec, crypto_wrap, hash, compress, manifest, slab,  |
|              pool, spsc_ring, bitmap, log_ring, path_safe, uri,   |
|              xenc, discovery_codec, math_safe, mem_safe)          |
+-------------------------------------------------------------------+
                                 |
                                 v
+-------------------------------------------------------------------+
| Layer 1: Public ABI Contract                                      |
|   include/xfer/ (xfer.h, types.h, status.h, discovery.h,          |
|                  export.h, version.h.in)                          |
+-------------------------------------------------------------------+
```

## Repository Directory Map

| Path | Responsibility |
| :--- | :--- |
| `include/xfer/` | Stable C11 public API: opaque handles (`XferSession *`, `XferDiscovery *`), `XferStatus`, and `struct_size`-versioned config structs. |
| `src/core/` | 100% OS-free C11 (`xfer_core` CMake OBJECT target; no Win32, POSIX, or Android feature macros). |
| `src/internal/` | Private headers shared between core, PAL, transport, and engine (never installed). |
| `src/platform/linux/` | POSIX/Linux PAL (`pal_lin_file.c`, `pal_lin_fs.c`, `pal_lin_netif.c`, `pal_lin_sys.c`, `pal_lin_thread.c`, `pal_lin_udp.c`), with `#if defined(__ANDROID__)` adaptations. |
| `src/platform/windows/` | Win32 PAL (`pal_win_*.c`) using native handles, overlapped/synchronous I/O, BCrypt RNG, and IP Helper API. |
| `src/transport/tcp/` | Transport Driver Abstraction Layer (`transport_dal.h`) with `tcp_posix.c` and `tcp_winsock.c`. |
| `src/engine/` | Session coordinator, sender/receiver dual-lane workers, UDP discovery, LRU open-file table, checkpoint state store, rate limiter, and `.xferenc` vault runner. |
| `apps/cli/` | Cross-platform command-line tool (`xfer-cli`). |
| `apps/gui/` | Desktop GUI (`xfer-gui`) embedding HTML/CSS/JS via `cmake/EmbedAssets.cmake`, backed by `webview` and `nfd`. |
| `apps/bench/` | Deterministic test-file generator (`xfer-bench --gen-file`). |
| `apps/android/` | Monorepo Android app: Kotlin + Jetpack Compose (Material 3) + procedural C11 JNI bridge (`libxfer_jni.so`). |
| `third_party/` | Vendored submodules (`xxHash`, `lz4`, `monocypher`, `qrcodegen`, `utest`, `webview`, `nfd`). |
| `tests/` | `utest.h` unit and E2E loopback test suites. |
| `cmake/` | `CompilerWarnings.cmake`, `Sanitizers.cmake`, `EmbedAssets.cmake`, `Submodules.cmake`, and `xferConfig.cmake.in`. |
| `.github/workflows/` | `ci.yml` (build/test/format matrix) and `release.yml` (automated multi-platform GitHub Releases). |

## Dual-Lane Transfer Design

To avoid head-of-line blocking when mixing a 10 GB video with 50,000 tiny files, XFER splits every manifest into two lanes after `HELLO_ACK`:

- **Small file threshold:** `min(1 MiB, negotiated_slab_size / 4)` (e.g., 1 MiB when `slab_size = 4 MiB`).
- **Large Lane (`XFER_LANE_LARGE`):** Files `> threshold` are sliced into fixed-size slabs (default 4 MiB) and scheduled **heaviest-file-first** (`work_queue.c`). On the receiver, each file is written to an isolated `.part` staging file via `pwrite()`, then atomically renamed when all blocks finish.
- **Small Lane (`XFER_LANE_SMALL`):** Files `<= threshold` are sorted by `parent_dir_id` for locality and packed into contiguous `XFER_SLAB_SMALL_BUNDLE` slabs (`XferBundlePacker`), amortizing TCP and syscall overhead.
- **Zero-block skipping:** All-zero slabs are flagged with `XFER_SLAB_FLAG_ZERO_BLOCK` and transmitted with `wire_size = 0`.
- **Adaptive LZ4:** `xferCompressTryLz4()` checks entropy and compresses only when output shrinks by the required margin; incompressible data is sent raw.

## Memory & Resource Accounting

All hot-path memory is bounded at session startup:

| Component | Default (Desktop) | Default (Android) | Notes |
| :--- | :--- | :--- | :--- |
| `XferPool` | 128 MiB (32 × 4 MiB) | 32 MiB (≤4 GB RAM) / 64 MiB | 4 KiB-aligned; dynamic dual-lane quotas (`30/16` on desktop). |
| LZ4 scratch buffers | Up to 32 MiB | Up to 16 MiB | 1 buffer per worker channel; 0 when LZ4 is disabled. |
| Manifest arena | Up to 64 MiB | Up to 64 MiB | Dynamic up to `max_manifest_bytes` (hard max 256 MiB). |
| `XferOpenFileTable` | 64 open FDs | 64 open FDs | LRU cache preventing `EMFILE` when sending/receiving 10,000+ files. |
| `XferCtrlInbox` | 32 messages | 32 messages | Bounded queue between Control Reader and Coordinator threads. |
| `XferLogRing` | 256 entries | 256 entries | Drop-newest ring buffer. |

## Threading Model & Lock Ordering

A single `XferSession` owns the following threads:
1. **`xfer-coord` (Coordinator):** Runs `xferSessRunSender()` or `xferSessRunReceiver()`. Owns handshake, authentication, manifest sync, channel setup, checkpointing, and finalization.
2. **`xfer-crx` (Control Reader — Receiver only):** Dedicated thread reading control frames from `ctrl_conn` into `XferCtrlInbox(32)` so the coordinator can simultaneously `accept()` data channels without blocking.
3. **`xfer-sl` / `xfer-ss` (Sender workers):** Pull large-block tasks or small-file IDs from `XferWorkQueue`, read from disk (or `XferSourceProvider`), compress/encrypt, and send over their bound TCP channel.
4. **`xfer-rd` (Receiver workers):** One thread per accepted data channel. Receives slab header + payload + AEAD tag, verifies integrity, and writes to disk.

**Cancellation:** Every blocking socket `poll()`/`WSAPoll()` waits on both the socket FD and a per-session `XferPalCancel` (`eventfd` on Linux/Android, `WSAEvent` on Windows). Calling `xferSessionCancel()` triggers the cancel handle immediately.

**Key invariants:**
- `XferOpenFileTable` always performs `open()`, `fsync()`, and `close()` **outside** its internal mutex `t->m` to prevent stalling other worker threads.
- `xferSessionDestroy()` must **never** be called from inside an event callback on `xfer-coord` (enforced by `XFER_ASSERT`). It cancels and joins `xfer-coord` before freeing any shared state.
- `XferHashState` stores `XXH3_state_t` with 63 bytes of internal padding (`opaque[640 + 63]`) and aligns the pointer to 64 bytes manually, avoiding unaligned SIMD faults when embedded in `calloc()`-allocated structs like `XferManifest`.

## Desktop GUI & Android Architecture

- **Desktop GUI (`apps/gui/`):** `cmake/EmbedAssets.cmake` bundles `index.html`, `style.css`, and `app.js` into a C byte array (`gui_assets.h`) at build time. The UI communicates with C via `webview_bind` RPC handlers in `gui_bridge.c` and receives asynchronous events via `webview_dispatch`.
- **Android (`apps/android/`):** Single-Activity Kotlin app with Jetpack Compose (Material 3) and manual wiring in `XferApp.kt` (no Hilt/Dagger). `XferNative.kt` loads `libxfer_jni.so` (which statically links `libxfer` with `-Wl,--exclude-libs,ALL` and `-Wl,-z,max-page-size=16384`).
