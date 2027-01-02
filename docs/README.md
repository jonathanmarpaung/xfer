# XFER Documentation Hub

Welcome to the XFER documentation. All repository documentation is written in standard American English (`en-US`).

## Choose Your Path

### I want to use XFER
1. **[User Guide](USER_GUIDE.md)** — Sending and receiving files on Windows, Linux, and Android, verifying 6-digit SAS codes or QR URIs, TOFU trust, conflict prompts, using the offline Vault, and fixing common network issues.
2. **[CLI Reference](CLI_REFERENCE.md)** — Complete syntax for `xfer-cli`, every flag, value constraints, JSON output, and exit codes.
3. **[Release Notes (v2.0.0)](RELEASE_NOTES_v2.0.0.md)** — What changed in the latest release and which assets are included. *(Previous: [v1.1.0](RELEASE_NOTES_v1.1.0.md).)*

### I want to understand how XFER works
1. **[V2 Specification](V2_SPEC.md)** — v2.0.0 monorepo layout, C API additions, and shared cross-platform design tokens.
2. **[Architecture](ARCHITECTURE.md)** — The 4 strict layers (`include/`, `src/core/`, `src/platform/` + `src/transport/`, `src/engine/` + `apps/`), memory budget, threading model, and lock ordering.
3. **[Flow & Lifecycle](FLOW_AND_LIFECYCLE.md)** — Step-by-step execution flows from app launch to completion: UDP discovery, TCP handshake, authentication, manifest sync, resume reconciliation, dual-lane transfer, pause/cancel, and Android SAF lazy FD streaming.
4. **[RFC-001: Wire Protocol v1.0](rfc/RFC-001.md)** — Binary layouts, magic tags, message types, flags, `AEAD_ONLY` / `AT_REST` extensions, and container formats.

### I want to build or contribute
1. **[Developer Guide](DEVELOPER_GUIDE.md)** — Local builds, CMake presets, `third_party` submodules, `XFER_USE_SYSTEM_DEPS`, fuzzers, running tests (including ASan/TSan), embedding `libxfer`, and how GitHub Actions CI/Release works.
2. **[Linux Guide](LINUX_GUIDE.md)** — Building the native GTK4 + Libadwaita app (`apps/linux/`).
3. **[Windows Guide](WINDOWS_GUIDE.md)** — Building the native WinUI 3 / C++/WinRT app (`apps/windows/`).
4. **[Android Guide](ANDROID_GUIDE.md)** — Building the Flutter + thin Kotlin `ForegroundService` + NDK r27 app (`apps/android/`).
5. **[Style Guide](STYLE_GUIDE.md)** — Procedural C11, C++/WinRT, Flutter/Dart, Kotlin, and CMake rules, plus `clang-format` `21.1.6`.
6. **[Roadmap & Open Tasks](ROADMAP.md)** — Completed v2.0.0 features, remaining limitations, and concrete tasks ready for contributors.
7. **[Contributing Guide](../CONTRIBUTING.md)** & **[Security Policy](../SECURITY.md)**.
