# XFER

**Fast, private, bounded-memory file transfer over your local network.**

XFER moves a single 10 GB video or a folder containing tens of thousands of tiny files across **Windows**, **Linux**, and **Android** at the full speed of your Wi-Fi or Ethernet—no cloud, no account, no administrator rights, and no kernel drivers required.

- **New to XFER?** Start with the [User Guide](docs/USER_GUIDE.md).
- **Looking for the full documentation map?** Open [docs/README.md](docs/README.md).
- **Want to understand how it works under the hood?** Read [Architecture](docs/ARCHITECTURE.md) and [Flow & Lifecycle](docs/FLOW_AND_LIFECYCLE.md).
- **Want to contribute or see what is left to build?** Check [CONTRIBUTING.md](CONTRIBUTING.md) and the [Roadmap](docs/ROADMAP.md).

## Why XFER?

- **Built for real local speeds:** Parallel dual-lane TCP channels (up to 8 on desktop, 4 on Android), unified in-memory slabs (default 4 MiB), dynamic heavy-first scheduling, adaptive LZ4 compression, and zero-block skipping.
- **Bounded RAM:** Whether you transfer 100 MB or 100 GB, the default desktop data pool stays locked at 128 MiB (32–64 MiB adaptive on Android) with zero allocations on the transfer hot path.
- **Encrypted by default:** X25519 + XChaCha20-Poly1305 with Commit-then-Reveal 6-digit SAS pairing or mutual-auth QR URIs (`xfer://v1?...`), plus a standalone offline `.xferenc` vault (Argon2id + XChaCha20-Poly1305).
- **Crash-resilient & verified:** Writes through isolated `.xfer_sessions/` staging files with atomic `.xferstate` checkpoints, `XXH3-64` per-slab integrity checks, and source-mutation detection.
- **One C11 engine everywhere:** Windows, Linux, and Android share the exact same `libxfer` C11 library and `RFC-001` wire protocol (v1.0).

## Platforms & Releases

| Platform | Binary / Package | Status |
| :--- | :--- | :--- |
| **Windows (x64)** | `xfer-cli-windows-x64.exe`, `xfer-gui-windows-x64.exe`, `.zip` | Supported (v2.0.0) |
| **Linux (x86_64)** | `xfer-cli-linux-x86_64`, `xfer-gui-linux-x86_64`, `.tar.gz`, `.deb` | Supported (v2.0.0) |
| **Android (8.0–15)** | `.apk` (`arm64-v8a`, `x86_64`, 16 KB page-aligned) | Supported (v2.0.0) |
| **macOS / iOS** | — | Planned (see [Roadmap](docs/ROADMAP.md)) |

Download prebuilt binaries from the [GitHub Releases](../../releases) page and verify them with `SHA256SUMS.txt`.

## Typical Local Speeds (2x2 MIMO, 1-Hop Direct / Hotspot)

| Standard | Typical Real-World Speed | 10 GB File (approx.) |
| :--- | :--- | :--- |
| Wi-Fi 5 (80 MHz) | 45–65 MB/s | ~2.5–3.5 min |
| Gigabit Ethernet | 112–117 MB/s | ~85 sec |
| Wi-Fi 6 (160 MHz) | 130–185 MB/s | ~55–78 sec |
| Wi-Fi 6E (6 GHz, 160 MHz) | 170–225 MB/s | ~45–60 sec |

## Quick Start (Build from Source)

```bash
# 1. Fetch third-party dependencies (if not cloned with --recursive)
./scripts/bootstrap_deps.sh        # Linux
# .\scripts\bootstrap_deps.ps1   # Windows (PowerShell)

# 2. Configure & build (add -DXFER_BUILD_GUI=OFF for CLI-only)
cmake --preset linux-release -DXFER_BUILD_GUI=OFF
cmake --build --preset linux-release

# 3. Run the test suite
ctest --preset linux-release
```

For Windows, Android, and embedding `libxfer` in your own project, see the [Developer Guide](docs/DEVELOPER_GUIDE.md) and [Android Guide](docs/ANDROID_GUIDE.md).

## Documentation Index

| Document | Audience | Summary |
| :--- | :--- | :--- |
| [docs/USER_GUIDE.md](docs/USER_GUIDE.md) | End users | Install, send/receive, SAS/QR pairing, Android Share Sheet, Vault, troubleshooting |
| [docs/CLI_REFERENCE.md](docs/CLI_REFERENCE.md) | Power users | All `xfer-cli` commands, flags, defaults, examples, and exit codes |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | Contributors | 4-layer design, module map, RAM accounting, threading, and Android JNI |
| [docs/FLOW_AND_LIFECYCLE.md](docs/FLOW_AND_LIFECYCLE.md) | Contributors | End-to-end execution flows, sequence diagrams, state machine, SAF & resume |
| [docs/DEVELOPER_GUIDE.md](docs/DEVELOPER_GUIDE.md) | Contributors | Building, CMake presets, `third_party` matrix, testing, CI/CD & releases |
| [docs/ANDROID_GUIDE.md](docs/ANDROID_GUIDE.md) | Android devs | SDK/NDK setup, JNI bridge, `ForegroundService`, SAF/MediaStore, APK signing |
| [docs/STYLE_GUIDE.md](docs/STYLE_GUIDE.md) | Contributors | Procedural C11, Kotlin/Compose, CMake rules, and `clang-format` setup |
| [docs/ROADMAP.md](docs/ROADMAP.md) | Everyone | Unbuilt features, known limitations, and contributor task list |
| [docs/rfc/RFC-001.md](docs/rfc/RFC-001.md) | Implementers | Wire protocol v1.0 specification, frames, flags, nonces, and file formats |
| [SECURITY.md](SECURITY.md) | Everyone | Threat model, security invariants, and vulnerability reporting |
| [CONTRIBUTING.md](CONTRIBUTING.md) | Contributors | Branching, commits, formatting, and pull request checklist |

## License

MIT License. See [LICENSE](LICENSE).
