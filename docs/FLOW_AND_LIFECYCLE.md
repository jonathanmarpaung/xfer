# Application Flow & Lifecycle

This document traces exactly how XFER runs from startup to shutdown across desktop and Android.

## 1. Session State Machine

Every `XferSession` moves through `XferState` (`include/xfer/types.h`):

```text
  IDLE (0)
    |  xferSessionStart()
    v
  HANDSHAKE (1) -----------> FAILED (9)
    |  (if crypto_mode != NONE)
    v
  AUTHENTICATING (2) ------> CANCELLED (8) / FAILED (9)
    |
    v
  MANIFEST_SYNC (3) -------> FAILED (9)
    |
    v
  TRANSFERRING (4) <=======> PAUSED (5)
    |  SENDER_DRAINED + completion verified
    v
  FINALIZING (6) ----------> FAILED (9)
    |  SESSION_DONE
    v
  COMPLETED (7)
```

## 2. LAN Discovery Flow (UDP)

- **Port & group:** UDP `47910`, multicast `239.255.88.70` (TTL = 1), plus subnet broadcast.
- **Beacon types (`XFSD`):** `1` = `ANNOUNCE`, `2` = `PROBE`, `3` = `GOODBYE`.
- When a receiver calls `xferDiscoverySetAnnounce(disc, true, tcp_port, name)`, it broadcasts `ANNOUNCE` every **1 second** (and replies to `PROBE`, rate-limited to 500 ms).
- When a sender opens the Send tab or runs `xfer-cli discover`, it sends `PROBE` and listens for `ANNOUNCE` packets, storing up to **64 peers** (ignoring its own `instance_id`).
- When a receiver stops, it sends `GOODBYE` twice (20 ms apart). Receivers only remove a peer entry if the `GOODBYE` source IP matches the stored `ip_str`.
- On Android, cellular interfaces (`rmnet*`, `ccmni*`, `pdp*`, `clat*`, `dummy*`) are filtered out so beacons never leak onto 4G/5G.

## 3. End-to-End Transfer Sequence

```text
Sender (xfer-coord)                        Receiver (xfer-coord)
       |                                            |
       |--- TCP connect (port 47911) -------------->|  (accept loop)
       |--- HELLO (caps, slab, ch, crypto, name) -->|  reject AT_REST / mismatch
       |<-- HELLO_ACK (negotiated params) ----------|  feed transcript hash
       |                                            |
       |  [If crypto_mode == XFER_CRYPTO_TRANSIT]   |
       |--- AUTH_INIT (commit(pk, nonce)) --------->|
       |<-- AUTH_RESP (pk, nonce) ------------------|  (QR: verify expected pk)
       |--- AUTH_REVEAL (pk, nonce) --------------->|  verify commit; derive keys
       |   [SAS mode: both sides display 6-digit]   |
       |   [code & wait for xferSessionConfirmAuth] |
       |--- AUTH_CONFIRM (HMAC, now AEAD) --------->|
       |<-- AUTH_CONFIRM (HMAC, now AEAD) ----------|
       |                                            |
       |  (Build manifest using negotiated slab)    |
       |--- MANIFEST_META ------------------------->|  check disk free space
       |--- MANIFEST_CHUNK (1..N, XXH3-64) -------->|  parse & create dirs
       |<-- RESUME_BITMAP (durable_large) ----------|  load .xferstate if resume
       |<-- RESUME_BITMAP (small_done) -------------|  resolve conflicts
       |                                            |
       |  [Spawn xfer-sl / xfer-ss workers]         |  [Spawn xfer-crx reader]
       |=== TCP connect + DATA_BIND (40 B) ========>|  timeout 1000 ms; verify token
       |<== DATA_ACK (8 B) =========================|  [Spawn xfer-rd worker]
       |=== DATA SLABS (48 B hdr + body + 16 B tag)=>  verify seq, AEAD, XXH3, bounds
       |                                            |  write .part -> atomic rename
       |                                            |  save .xferstate every 4 s
       |                                            |
       |--- SENDER_DRAINED ------------------------>|  join all xfer-rd workers
       |                                            |  verify files_done+skipped == total
       |                                            |  verify large_blocks_done == total
       |<-- SESSION_DONE ---------------------------|  remove .xferstate & empty dir
       v                                            v
   COMPLETED                                    COMPLETED
```

## 4. Resume & Crash Recovery Flow

1. After manifest sync, both sides compute `transfer_key = BLAKE2b-128("xfer-tkey-v1" || ...)`.
2. The receiver creates `{dest_dir}/.xfer_sessions/{transfer_key_hex}/` (mode `0700` on Linux/Android) with `.part` files (`p_{file_id}.part`, mode `0600`) and a `.xferstate` checkpoint.
3. Every **4 seconds** (and on `PAUSE` or non-cancel failure), `saveCkpt()` flushes dirty files in `XferOpenFileTable`, updates `durable_large` and `small_done` bitmaps, and writes `.xferstate.tmp` → `fsync()` → atomic rename.
4. On reconnect with `enable_resume = true`, `resResume()` loads `.xferstate`, verifies the manifest hash and `slab_size`, and sends both bitmaps to the sender.
5. The sender's `XferWorkQueue` skips all blocks/files already marked `1` in the resume bitmaps.
6. When a large file's final remaining block is written, `finLarge()` calls `fsync()`, sets `mtime`, atomically renames `p_{file_id}.part` to the final destination path, and syncs the parent directory.

## 5. Pause, Resume, and Cancel

- **Pause:** Sends `XFER_MSG_PAUSE`. Sender workers block inside `xferSessWaitIfPaused()`. Receiver saves a clean checkpoint (`clean_shutdown = true`) and enters `PAUSED`.
- **Resume:** Sends `XFER_MSG_RESUME` and wakes worker threads.
- **Cancel:** `xferSessionCancel(sess, keep_partial)` sets `cancel_flag`, triggers `XferPalCancel` (immediately interrupting `poll()`), and wakes inbox/waiters. If `keep_partial == true`, `.part` files and `.xferstate` are kept for a later resume; otherwise they are deleted.

## 6. Android-Specific Flows

### Sending via SAF (Zero-Copy Lazy FD)
```text
User picks files/folder (or Share Sheet)
  -> MainActivity filters scheme == "content"
  -> StorageManager scans DocumentsContract metadata (relPath, size, mtimeNs, uri)
     (skips FLAG_VIRTUAL_DOCUMENT; max depth 128)
  -> XferNative.sessionCreateSender() passes metadata arrays + SourceOpener
     -> libxfer deep-copies entries; caller arrays are freed immediately
  -> Worker thread (sendLW/sendSW) needs file N:
     -> jniOpenFdCb() attaches pthread once (auto-detach via pthread_key_t)
     -> SourceOpener.openFd(N) -> contentResolver.openFileDescriptor(uri, "r")?.detachFd()
     -> libxfer wraps fd in XferPalFileWrapFd(), reads via pread(), closes fd via LRU (max 64)
```
Note: `XFER_SRC_FLAG_SKIP_MTIME_CHECK` is enabled for Android SAF because `fstat()` on `ParcelFileDescriptor` frequently differs from `DocumentsContract.COLUMN_LAST_MODIFIED`.

### Receiving via Staging + MediaStore Export
1. `XferTransferService` creates a private staging directory under `context.filesDir/xfer_staging/<timestamp>/`.
2. `libxfer` runs normally against that staging directory (so `pwrite()`, `fallocate()`, `.part`, and `.xferstate` work natively).
3. On `XFER_EVT_SESSION_ENDED` with `state == COMPLETED`, the service switches UI to `"Exporting to Downloads/XFER..."` and copies each received file (1 MiB buffer) into `MediaStore.Downloads` (`RELATIVE_PATH = "Download/XFER/..."`, `IS_PENDING = 1` → `0` on API 29+, or `Downloads/XFER/` on API 26–28), then deletes the staging directory.
4. On Android 15 (API 35), if the system triggers `onTimeout()` for a `dataSync` foreground service, `XferTransferService` calls `cancelSession(keepPartial = true)` and `stopSelf()` cleanly.

## 7. Standalone Vault Flow (`.xferenc`)

1. Derive 32-byte KEK from passphrase + 16-byte salt using **Argon2id** (default 64 MiB, 3 iterations, 1 lane; max work memory 512 MiB).
2. Generate random 32-byte file key, 24-byte wrap nonce, and 12-byte chunk nonce prefix; wrap the file key with XChaCha20-Poly1305.
3. Write the 128-byte `XENC` header and encrypted chunks (each with a 16-byte AEAD tag and AAD binding the header, chunk index, raw length, and `is_last` flag) into **`dst.xfertmp`**.
4. Call `fsync()` and atomically rename `dst.xfertmp` → `dst`. On any error, delete `dst.xfertmp` so the original destination is never corrupted.
5. Wipe KEK, file key, and passphrase buffers with `xferSecureZero()`.
