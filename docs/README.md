# XFER Documentation Hub

Welcome to the XFER documentation. All repository documentation is written in standard American English (`en-US`).

## Choose Your Path

### I want to use XFER
1. **[User Guide](USER_GUIDE.md)** — Sending and receiving files on Windows, Linux, and Android, verifying 6-digit SAS codes or QR URIs, using the offline Vault, and fixing common network issues.
2. **[CLI Reference](CLI_REFERENCE.md)** — Complete syntax for `xfer-cli`, every flag, value constraints, JSON output, and exit codes.
3. **[Release Notes (v1.1.0)](RELEASE_NOTES_v1.1.0.md)** — What changed in the latest release and which assets are included.

### I want to understand how XFER works
1. **[Architecture](ARCHITECTURE.md)** — The 4 strict layers (`include/`, `src/core/`, `src/platform/` + `src/transport/`, `src/engine/` + `apps/`), memory budget, threading model, and lock ordering.
2. **[Flow & Lifecycle](FLOW_AND_LIFECYCLE.md)** — Step-by-step execution flows from app launch to completion: UDP discovery, TCP handshake, authentication, manifest sync, resume reconciliation, dual-lane transfer, pause/cancel, and Android SAF lazy FD streaming.
3. **[RFC-001: Wire Protocol v1.0](rfc/RFC-001.md)** — Binary layouts, magic tags, message types, flags, and container formats.

### I want to build or contribute
1. **[Developer Guide](DEVELOPER_GUIDE.md)** — Local builds, CMake presets, `third_party` submodules, running tests (including ASan/TSan), embedding `libxfer`, and how GitHub Actions CI/Release works.
2. **[Android Guide](ANDROID_GUIDE.md)** — Building `apps/android/` with Gradle and NDK r27, JNI lifecycle rules, and signed APK releases.
3. **[Style Guide](STYLE_GUIDE.md)** — Procedural C11 conventions, naming rules, banned functions, and syncing `clang-format` `21.1.6` with CI.
4. **[Roadmap & Open Tasks](ROADMAP.md)** — Features not yet implemented, known limitations, and concrete tasks ready for contributors.
5. **[Contributing Guide](../CONTRIBUTING.md)** & **[Security Policy](../SECURITY.md)**.
