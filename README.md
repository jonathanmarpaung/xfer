# XFER

**Fast, private, bounded-memory file transfer over your local network.**

XFER moves a single 10 GB video or a messy folder with tens of thousands of tiny files across Windows and Linux at the full speed of your Wi-Fi or Ethernet—no cloud, no account, no admin rights, and no kernel drivers required.

- **Just want to send files?** Read the [User Guide](docs/USER_GUIDE.md).
- **Building, contributing, or embedding `libxfer`?** Read the [Developer Guide](docs/DEVELOPER_GUIDE.md).
- **Looking for command recipes?** See the [CLI Reference](docs/CLI_REFERENCE.md).

## Why XFER?

- **Built for real local speeds:** Parallel dual-lane TCP channels, unified in-memory slabs (default 4 MiB), dynamic heavy-first scheduling, and zero-block skipping.
- **Bounded RAM:** Whether you transfer 100 MB or 100 GB, the default data pool stays locked at 128 MiB with zero allocations in the transfer hot path.
- **Encrypted by default:** X25519 + XChaCha20-Poly1305 with Commit-then-Reveal 6-digit SAS pairing (or mutual-auth QR URIs) and an optional offline `.xferenc` vault (Argon2id).
- **Crash-resilient & verified:** Writes through isolated `.xfer_sessions/` staging files with atomic checkpoints, `XXH3-64` per-slab integrity checks, and source-mutation detection.
- **Reusable C11 library:** `libxfer` exposes a clean, ABI-stable C API ready for `add_subdirectory()` or `find_package(xfer)`.

## Typical Local Speeds (2x2 MIMO, 1-Hop Direct / Hotspot)

| Standard | Typical Real-World Speed | 10 GB File (approx.) |
| :--- | :--- | :--- |
| Wi-Fi 5 (80 MHz) | 45–65 MB/s | ~2.5–3.5 min |
| Gigabit Ethernet | 112–117 MB/s | ~85 sec |
| Wi-Fi 6 (160 MHz) | 130–185 MB/s | ~55–78 sec |
| Wi-Fi 6E (6 GHz, 160 MHz) | 170–225 MB/s | ~45–60 sec |

## Quick Start (Build from Source)

```bash
# 1. Fetch dependencies (if extracted from a release ZIP)
./scripts/bootstrap_deps.sh        # Linux
# .\scripts\bootstrap_deps.ps1   # Windows (PowerShell)

# 2. Configure & build (use -DXFER_BUILD_GUI=OFF for headless/CLI-only)
cmake --preset linux-release -DXFER_BUILD_GUI=OFF
cmake --build --preset linux-release

# 3. Run the test suite
ctest --preset linux-release
```

## License

MIT License. See [LICENSE](LICENSE).
