# XFER Architecture

XFER enforces four strict layers with one-way downward dependencies:

1. **Public API (`include/xfer/`):** Opaque handles (`XferSession *`, `XferDiscovery *`), `XferStatus`, and `struct_size`-versioned config structs.
2. **Core (`src/core/`):** 100% OS-free C11 (`xfer_core` CMake OBJECT target without OS feature macros). Contains `math_safe`, `mem_safe`, `pool`, `spsc_ring`, `bitmap`, `log_ring`, `hash`, `compress`, `codec`, `path_safe`, `manifest`, `slab`, `uri`, `xenc`, `crypto_wrap`, and `discovery_codec`.
3. **PAL & Transport DAL (`src/platform/`, `src/transport/`):** Isolates Win32/Winsock2 and POSIX/GNU behind `pal.h`, `pal_net.h`, and `transport_dal.h` (including `registerPool` for future driver shims).
4. **Engine & Apps (`src/engine/`, `apps/`):** Coordinates dual-lane parallel workers, dedicated Control Reader thread with bounded `XferCtrlInbox(32)`, LRU `XferOpenFileTable(64)`, and atomic `.xferstate` checkpoints.

## RAM Accounting (Default 4 MiB Slab, 128 MiB Pool)

- `XferPool`: ~128 MiB (32 x 4 MiB, 4 KiB-aligned, dynamic dual-lane quotas `30/16`).
- LZ4 per-worker scratch buffers: up to 32 MiB (0 MiB when LZ4 is disabled).
- Manifest arena: dynamic up to 64 MiB default cap (hard max 256 MiB).
- Control, bitmaps, rings, logs, and thread stacks: ~4–12 MiB.
