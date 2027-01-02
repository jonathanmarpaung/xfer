# XFER

**Fast, private, bounded-memory file transfer over your local network.**

XFER moves a single 10 GB video or a folder containing tens of thousands of tiny files across **Windows**, **Linux**, and **Android** at the full speed of your Wi-Fi or Ethernet—no cloud, no account, no administrator rights, and no kernel drivers required.

- **New to XFER?** Start with the [User Guide](docs/USER_GUIDE.md).
- **Looking for the full documentation map?** Open [docs/README.md](docs/README.md).
- **Want to understand how it works under the hood?** Read [Architecture](docs/ARCHITECTURE.md), [V2 Spec](docs/V2_SPEC.md), and [Flow & Lifecycle](docs/FLOW_AND_LIFECYCLE.md).
- **Want to contribute or see what is left to build?** Check [CONTRIBUTING.md](CONTRIBUTING.md) and the [Roadmap](docs/ROADMAP.md).

## Why XFER?

- **Built for real local speeds:** Parallel dual-lane TCP channels (up to 8 on desktop, 4 on Android), unified in-memory slabs (default 4 MiB), dynamic heavy-first scheduling, `sendVec()`/`recvVec()` scatter-gather I/O, adaptive LZ4 compression (16 KiB entropy sampling), zero-block skipping, `AEAD-Only` integrity mode, `sendfile()` zero-copy fast-TCP, optional Linux TCP BBR, and an asynchronous receiver finalizer.
- **Bounded RAM:** Whether you transfer 100 MB or 100 GB, the default desktop data pool stays locked at 128 MiB (32–64 MiB adaptive on Android) with zero allocations on the transfer hot path.
- **Encrypted by default:** X25519 + XChaCha20-Poly1305 with Commit-then-Reveal 6-digit SAS pairing, TOFU fingerprint trust, or mutual-auth QR URIs (`xfer://v1?...`), plus **streaming at-rest** `.xferenc` transfers and a standalone offline **Vault** (Argon2id + XChaCha20-Poly1305).
- **Crash-resilient & verified:** Writes through isolated `.xfer_sessions/` staging files with atomic `.xferstate` checkpoints, `XXH3-64` or `AEAD-Only` per-slab integrity checks, interactive per-file conflict prompts (`ask`), and source-mutation detection.
- **Native UIs, one C11 engine:** **GTK4 + Libadwaita** (Linux), **WinUI 3 / C++/WinRT** (Windows), and **Flutter** (Android) all share the same `libxfer` v2.0 C11 library and backward-compatible `RFC-001` wire protocol (v1.0).

## Platforms & Releases

| Platform | UI Stack | Binary / Package | Status |
| :--- | :--- | :--- | :--- |
| **Windows (x64)** | WinUI 3 (C++/WinRT) + CLI | `xfer-cli-windows-x64.exe`, `xfer-v2.0.0-windows-x64.zip` *(self-contained `xfer-gui.exe` + `xfer-cli.exe`)* | Supported (v2.0.0) |
| **Linux (x86_64)** | GTK4 + Libadwaita + CLI | `xfer-cli-linux-x86_64`, `xfer-gui-linux-x86_64`, `.tar.gz`, `.deb` | Supported (v2.0.0) |
| **Android (8.0–15)** | Flutter (Material 3) + Kotlin/JNI | `.apk` (`arm64-v8a`, `x86_64`, 16 KB page-aligned) | Supported (v2.0.0) |
| **macOS / iOS** | — | — | Planned (see [Roadmap](docs/ROADMAP.md)) |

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
# .\scripts\bootstrap_deps.ps1     # Windows (PowerShell)

# 2. Configure & build (Linux, including GTK4 GUI; use -DXFER_BUILD_GUI=OFF for CLI-only)
cmake --preset linux-release -DXFER_BUILD_GUI=ON
cmake --build --preset linux-release

# 3. Run the test suite
ctest --preset linux-release
```

For platform-specific GUI instructions, see the [Linux Guide](docs/LINUX_GUIDE.md), [Windows Guide](docs/WINDOWS_GUIDE.md), and [Android Guide](docs/ANDROID_GUIDE.md).

## Documentation Index

| Document | Audience | Summary |
| :--- | :--- | :--- |
| [docs/USER_GUIDE.md](docs/USER_GUIDE.md) | End users | Install, send/receive, SAS/QR/TOFU pairing, conflicts, Android Share Sheet, Vault, troubleshooting |
| [docs/CLI_REFERENCE.md](docs/CLI_REFERENCE.md) | Power users | All `xfer-cli` commands, v2.0 flags, defaults, examples, and exit codes |
| [docs/V2_SPEC.md](docs/V2_SPEC.md) | Contributors | v2.0.0 monorepo layout, C API additions, and shared cross-platform design tokens |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | Contributors | 4-layer design, module map, RAM accounting, threading, and native UI architecture |
| [docs/FLOW_AND_LIFECYCLE.md](docs/FLOW_AND_LIFECYCLE.md) | Contributors | End-to-end execution flows, state machine, SAF streaming, and resume reconciliation |
| [docs/DEVELOPER_GUIDE.md](docs/DEVELOPER_GUIDE.md) | Contributors | Building, CMake presets, `third_party` / system deps, fuzzers, testing, CI/CD & releases |
| [docs/LINUX_GUIDE.md](docs/LINUX_GUIDE.md) | Linux devs | GTK4 + Libadwaita prerequisites, building, and packaging |
| [docs/WINDOWS_GUIDE.md](docs/WINDOWS_GUIDE.md) | Windows devs | WinUI 3 (C++/WinRT) prerequisites, NuGet restore, and MSBuild steps |
| [docs/ANDROID_GUIDE.md](docs/ANDROID_GUIDE.md) | Android devs | Flutter + Kotlin `ForegroundService` + NDK r27 JNI bridge and APK signing |
| [docs/STYLE_GUIDE.md](docs/STYLE_GUIDE.md) | Contributors | Procedural C11, C++/WinRT, Flutter/Dart, Kotlin, CMake rules, and `clang-format` |
| [docs/ROADMAP.md](docs/ROADMAP.md) | Everyone | Completed v2.0 milestones, remaining limitations, and open contributor tasks |
| [docs/rfc/RFC-001.md](docs/rfc/RFC-001.md) | Implementers | Wire protocol v1.0 specification (with v2.0 `AEAD_ONLY` and `AT_REST` extensions) |
| [docs/RELEASE_NOTES_v2.0.0.md](docs/RELEASE_NOTES_v2.0.0.md) | Everyone | Full v2.0.0 changelog highlights, upgrade notes, and included assets |
| [SECURITY.md](SECURITY.md) | Everyone | Threat model, security invariants, and vulnerability reporting |
| [CONTRIBUTING.md](CONTRIBUTING.md) | Contributors | Branching, commits, formatting, and pull request checklist |

## License

MIT License. See [LICENSE](LICENSE).
