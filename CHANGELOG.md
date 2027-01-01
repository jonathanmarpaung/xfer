# Changelog

## [1.0.0] - 2027-01-01

### Added
- Initial release of `libxfer` (C11), `xfer-cli`, `xfer-bench`, and `xfer-gui` (`webview/webview` + NFD).
- Dual-lane parallel TCP engine with bounded 4 KiB-aligned `XferPool`, lock-free `SpscRing`, dynamic LPT work queue, and unified 4 MiB slabs.
- Monocypher 4.x encryption (`X25519`, `BLAKE2b`, `XChaCha20-Poly1305`, `Argon2id`) with Commit-then-Reveal SAS, QR URIs, and offline `.xferenc` vault.
- Crash-consistent staging (`.xfer_sessions/`) and atomic `.xferstate` resume checkpoints.
- UDP multicast/broadcast LAN discovery (port `47910`, `239.255.88.70`) with multi-NIC priority scoring and 64-peer flood cap.
