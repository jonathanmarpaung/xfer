# XFER Style Guide

## C11 (`include/`, `src/`, `apps/cli/`, `apps/linux/`, `apps/bench/`, `apps/android/android/app/src/main/cpp/`)

- **Paradigm:** Strict procedural C11 (`-std=c11`, `C_EXTENSIONS OFF`). No C++ classes, namespaces, or heavy abstractions.
- **Indentation:** 2 spaces, no tabs, UTF-8, LF line endings.
- **Header guards:** Classic `#ifndef XFER_..._H` / `#define XFER_..._H` / `#endif` (no `#pragma once`).
- **Naming:**
  - Types / structs / enums: `PascalCase` (e.g., `XferSession`, `XferSourceProvider`).
  - Functions: `camelCase` with `xfer` prefix for library symbols (e.g., `xferSessionCreate`).
  - Variables / struct fields: `snake_case` (e.g., `slab_size`, `pool_bytes`).
  - Macros / enum constants: `UPPER_SNAKE_CASE` (e.g., `XFER_OK`, `XFER_SLAB_DEFAULT_BYTES`).
- **Formatter:** `.clang-format` (LLVM-based, `ColumnLimit: 100`, `PointerAlignment: Right`, `SortIncludes: CaseSensitive`). Always use **`clang-format==21.1.6`** to match CI.
- **Banned functions:** Do not use `strcpy`, `strcat`, `sprintf`, `vsprintf`, `gets`, `strncpy`, `wcscpy`, `wcscat`, `scanf`, `sscanf`, `atoi`, `atof`, `atol`, `strtok`, `mktemp`, `rand`, or `system`/`popen`. Use `xferStrCopy()`, `snprintf()`, `strtoul()` with full validation, `xferSafeMulSize()`, and `xferPalRandomBytes()`.
- **Warnings:** All library targets compile with `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Wformat=2 -Wnull-dereference -Wdouble-promotion -Werror` (GCC/Clang) and `/W4 /permissive- /utf-8 /WX` (MSVC). Always initialize structs (e.g., `= {0}`) and avoid truncating constant casts (use `(~MASK & 0xFFu)`).

## C++/WinRT (`apps/windows/`)

- Keep platform-independent logic (formatting, INI parsing, TOFU helpers, QR generation) in `xfer_core_bridge.{h,cpp}` and `xfer_session_host.{h,cpp}` so it stays testable without WinRT headers.
- Marshal all `libxfer` callbacks onto the UI thread via `DispatcherQueue::TryEnqueue()` using `get_weak()`.
- Use `SecureString` (wipes via `xferSecureZero()` in destructor) for passphrases.
- Remember MIDL 3.0 (`.idl`) uses dots (`.`), not `::`, for namespaces (e.g., `Microsoft.UI.Xaml.Window`).

## Flutter / Dart & Kotlin (`apps/android/`)

- **Dart:** Follow `package:flutter_lints/flutter.yaml` (`avoid_print`, `prefer_const_constructors`, `prefer_final_fields`). Always wrap multi-line `if`/`for` bodies in braces and guard `BuildContext` usage after `await` with `mounted`.
- **Kotlin:** Follow official Kotlin code style (`kotlin.code.style=official`). Guard native session/discovery handles with `AtomicLong`, keep state immutable (`data class`, `StateFlow`), and wire dependencies explicitly in `XferApp.kt`.
- **Privacy:** Never log or persist passphrases; zero `ByteArray` passphrase buffers immediately after JNI calls.

## CMake

- Never use `set(var "...;...")` followed by unquoted `string(CONCAT ... ${var})` when writing C/C++ code—CMake treats `;` as a list separator and will strip semicolons. Use `file(WRITE ...)` directly.
- Always use `${PROJECT_SOURCE_DIR}` / `${CMAKE_CURRENT_SOURCE_DIR}` instead of `${CMAKE_SOURCE_DIR}` so `libxfer` works when embedded via `add_subdirectory()`.
- Call `include(GNUInstallDirs)` **before** `add_subdirectory(apps/...)`.
