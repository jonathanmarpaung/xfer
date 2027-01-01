# Security Policy

## Supported Versions

| Version | Supported |
| :--- | :--- |
| `1.1.x` | Yes |
| `1.0.x` | Upgrade to `1.1.x` |

## Reporting a Vulnerability

Please **do not** open a public GitHub issue for security vulnerabilities. Instead, open a **private security advisory** on GitHub (or contact the repository maintainers directly) with:
- A clear description of the issue and affected component/version.
- Step-by-step reproduction instructions or a minimal proof of concept.
- Potential impact assessment.

## Threat Model

### Protected Against
- **Passive eavesdropping:** Default `XFER_CRYPTO_TRANSIT` mode uses ephemeral X25519 key exchange and XChaCha20-Poly1305 AEAD (`Monocypher 4.0.2`).
- **Active MITM attacks:** Commit-then-Reveal 6-digit Short Authentication String (SAS) pairing or mutual-auth QR URIs (`xfer://v1?...` carrying peer public key and 16-byte PSK).
- **Downgrade attacks:** Full `HELLO`/`HELLO_ACK` transcript is bound into the BLAKE2b transcript hash; mismatched `crypto_mode` returns `XFER_ERR_CRYPTO_DOWNGRADE`.
- **Replay, reordering, and splicing:** Monotonic per-direction control `seq_no` (starts at `0`, never resets on AEAD activation) and per-channel data `slab_seq` (starts at `1`) are authenticated as part of the nonce and AAD.
- **Path traversal & symlink escape:** `src/core/path_safe.c` validates strict UTF-8 (rejects overlong encodings), blocks `..`, `/`, `\`, and Windows reserved names (`CON`, `PRN`, etc.). Symlinks are skipped, and receiver files are opened with `O_NOFOLLOW` / `XFER_OPEN_NO_FOLLOW`.
- **OOM / zip bombs:** Bounded `XferPool` (default 128 MiB desktop, 32–64 MiB Android), capped manifest arena (64 MiB default, 256 MiB hard max), capped `XferCtrlInbox(32)`, capped `XferOpenFileTable(64)`, and `xferSafeMulSize()` overflow guards.
- **UDP discovery spoofing / floods:** Peer table capped at 64 entries; `GOODBYE` beacons are verified against the sender's IP address.
- **UI & CLI injection:** Strict CSP and zero `innerHTML`/`eval` in `xfer-gui`, quote-aware JSON key parser in `gui_json.c`, strict `strtoul()` port parsing (`1..65535`), JSON string escaping in `xfer-cli --json`, and terminal control-character sanitization.
- **Android-specific isolation:** `XferTransferService` is `exported="false"`, `allowBackup="false"`, `usesCleartextTraffic="false"`, Share Sheet strictly rejects non-`content://` URIs, and `FLAG_SECURE` is enabled during SAS verification and inside the Vault tab.

### Out of Scope / Residual Risks
- **Traffic analysis:** Packet sizes, timing, and transfer duration on the local network are visible to observers.
- **Compromised OS or kernel:** XFER runs in user space without hardware enclave guarantees.
- **OS WebView engine bugs:** `xfer-gui` delegates rendering to WebKitGTK (Linux) and Edge WebView2 (Windows).
- **Dishonest storage hardware:** Consumer SSDs/SD cards that ignore `fsync()` cannot guarantee durability on sudden power loss.
- **JavaScript passphrase strings in `xfer-gui`:** JavaScript strings are immutable and garbage-collected; for high-sensitivity `.xferenc` vaults, prefer `xfer-cli`'s interactive prompt.

## Hardening Notes (v1.1.0)

- **`XFER_CRYPTO_AT_REST` rejected on transfer sessions:** Because streaming `.xferenc` encryption during live transfer is not yet implemented, `xferSessionCreate()` and receiver `HELLO` handling explicitly reject `XFER_CRYPTO_AT_REST` with `XFER_ERR_NOT_SUPPORTED` to avoid a false sense of security. Use the standalone **Vault** (`xfer-cli encrypt`/`decrypt` or the Android Vault tab) for encrypted-at-rest storage.
- **`XFER_CONFLICT_ASK` rejected:** Explicitly rejected until interactive conflict resolution is implemented end-to-end.
- **Small-bundle & plaintext frame guards:** `recvDW()` enforces `f->block_count == 0u` and `uint64_t` size equality (preventing 32-bit truncation), rejects AEAD flags on plaintext sessions, blocks `small_done` replay, and verifies exact completion counts before `SESSION_DONE`.
- **Atomic Vault writes:** `xferFileEncrypt()` and `xferFileDecrypt()` write to `dst.xfertmp`, call `fsync()`, and atomically rename to `dst`.
- **Passphrase hygiene:** Passphrases are never accepted via `--passphrase` CLI flags (disabled), never saved to Android `DataStore` or `Logcat`, and are wiped in C using `xferSecureZero()`.
