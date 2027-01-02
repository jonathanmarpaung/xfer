# Security Policy

## Supported Versions

| Version | Supported |
| :--- | :--- |
| `2.0.x` | Yes |
| `1.1.x` | Upgrade to `2.0.x` |
| `1.0.x` | Upgrade to `2.0.x` |

## Reporting a Vulnerability

Please **do not** open a public GitHub issue for security vulnerabilities. Instead, open a **private security advisory** on GitHub (or contact the repository maintainers directly) with:
- A clear description of the issue and affected component/version.
- Step-by-step reproduction instructions or a minimal proof of concept.
- Potential impact assessment.

## Threat Model

### Protected Against
- **Passive eavesdropping:** Default `XFER_CRYPTO_TRANSIT` mode uses ephemeral X25519 key exchange and XChaCha20-Poly1305 AEAD (`Monocypher 4.0.2`). `XFER_CRYPTO_AT_REST` adds per-file `.xferenc` encryption (Argon2id KEK + random 32-byte per-file key + chunked XChaCha20-Poly1305) directly during streaming.
- **Active MITM attacks:** Commit-then-Reveal 6-digit Short Authentication String (SAS) pairing, optional TOFU peer public-key fingerprinting (`xferPubkeyFingerprint()`), or mutual-auth QR URIs (`xfer://v1?...` carrying peer public key and 16-byte PSK).
- **Downgrade attacks:** Full `HELLO`/`HELLO_ACK` transcript is bound into the BLAKE2b transcript hash; mismatched `crypto_mode` returns `XFER_ERR_CRYPTO_DOWNGRADE`.
- **Replay, reordering, and splicing:** Monotonic per-direction control `seq_no` (starts at `0`, never resets on AEAD activation) and per-channel data `slab_seq` (starts at `1`) are authenticated as part of the nonce and AAD.
- **Slowloris / idle-socket `DATA_BIND` floods:** Receiver offloads 40-byte `DATA_BIND` reads from the coordinator into a bounded **8-slot** async accept pool (`xfer-db`) with a 1000 ms timeout; the sender retries transient `XFER_ERR_BIND_FAILED` responses with exponential-style backoff.
- **Path traversal & symlink escape:** `src/core/path_safe.c` validates strict UTF-8 (rejects overlong encodings), blocks `..`, `/`, `\`, and Windows reserved names (`CON`, `PRN`, etc.). Symlinks are skipped, and receiver files are opened with `O_NOFOLLOW` / `XFER_OPEN_NO_FOLLOW`.
- **OOM / zip bombs:** Bounded `XferPool` (default 128 MiB desktop, 32–64 MiB Android), capped manifest arena (64 MiB default, 256 MiB hard max), capped `XferCtrlInbox(32)`, capped `XferFinQueue(256)`, capped `XferOpenFileTable(64)`, and `xferSafeMulSize()` overflow guards.
- **UDP discovery spoofing / floods:** Peer table capped at 64 entries; `GOODBYE` beacons are verified against the sender's IP address.
- **CLI & UI injection:** No embedded WebView or HTML/JS rendering surface in v2.0.0. Strict `strtoul()` port parsing (`1..65535`), JSON string escaping in `xfer-cli --json`, terminal control-character sanitization, and single-line sanitization on stored config/TOFU labels.
- **Android-specific isolation:** `XferTransferService` is `exported="false"`, `allowBackup="false"`, `usesCleartextTraffic="false"`, Share Sheet strictly rejects non-`content://` URIs, and `FLAG_SECURE` is enabled during SAS verification and inside the Vault tab.

### Out of Scope / Residual Risks
- **Traffic analysis:** Packet sizes, timing, and transfer duration on the local network are visible to observers.
- **Compromised OS or kernel:** XFER runs in user space without hardware enclave guarantees.
- **Dishonest storage hardware:** Consumer SSDs/SD cards that ignore `fsync()` cannot guarantee durability on sudden power loss.
- **Managed-language passphrase strings (Android Flutter/Kotlin):** Dart `String` and Kotlin `String` objects are immutable and garbage-collected; XFER minimizes lifetime by immediately converting to `ByteArray` on the native bridge and wiping both the Kotlin `ByteArray` and the C buffer (`xferSecureZero()`). On Windows/Linux, `SecureString` and `xferSecureZero()` wipe passphrase buffers after use. For maximum passphrase hygiene, use `xfer-cli`'s interactive prompt.

## Hardening Notes (v2.0.0)

- **Streaming `XFER_CRYPTO_AT_REST`:** Enabled end-to-end; resume checkpoints are forcibly disabled for `AT_REST` sessions (and `.part` files are truncated before writing fresh 128-byte headers) until `AT_REST_RESUME` key reuse is implemented, preventing nonce/key mismatch across restarts.
- **Interactive `XFER_CONFLICT_ASK`:** Requires an `event_cb` (rejected with `XFER_ERR_INVALID_ARG` otherwise) and defaults to `XFER_CONFLICT_SKIP` if the prompt times out.
- **`XFER_INTEGRITY_AEAD_ONLY`:** Rejected with `XFER_ERR_INVALID_ARG` when `crypto_mode == XFER_CRYPTO_NONE`. Skips redundant `XXH3-64` per-slab hashing only when the slab is authenticated by XChaCha20-Poly1305 AEAD.
- **Small-bundle & plaintext frame guards:** `recvDW()` enforces `f->block_count == 0u` and exact `uint64_t` size equality (including `.xferenc` overhead in `AT_REST` mode), rejects AEAD flags on plaintext sessions, blocks `small_done` replay, and verifies exact completion counts before `SESSION_DONE`.
- **Atomic Vault writes & concurrency safety:** `xferFileEncrypt()` and `xferFileDecrypt()` write to `dst.xfertmp`, call `fsync()`, and atomically rename to `dst`. Shared session pointers (`pool`, `pool_waiter`, `file_table`) are published under `state_mtx` (TSan-clean), and `ctrl_conn` is shut down immediately on error or cancel.
- **Passphrase hygiene:** Passphrases are never accepted via `--passphrase` CLI flags (disabled), never saved to config files, Android `DataStore`, or `Logcat`, and are wiped in C using `xferSecureZero()`.
