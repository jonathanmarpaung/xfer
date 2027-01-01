# XFER Style Guide

**Philosophy:** *Explicit, Bounded, & Procedural.*

- **Languages:** C11 (`-std=c11`, `C_EXTENSIONS OFF`) for `libxfer`, `xfer-cli`, and `xfer-bench`. Minimal C++17 only where required by COM/Win32 GUI hooks.
- **Formatting:** 2 spaces, no tabs, 100-column limit, K&R braces, right-aligned pointers (`uint8_t *buf`). Enforced by `.clang-format` and `.editorconfig`.
- **Naming:** `PascalCase` types (prefixed `Xfer` publicly), `snake_case` variables/fields, `camelCase` functions (prefixed `xfer` publicly), `UPPER_SNAKE_CASE` macros.
- **Header guards:** `#ifndef` / `#define` / `#endif` (no `#pragma once`).
- **Errors & cleanup:** Return `XferStatus`; pass outputs via pointers; use a single `goto cleanup;` exit label for functions holding resources.
- **Safety:** Zero `malloc`/`free` inside the transfer hot path. Never use `strcpy`, `strcat`, `sprintf`, `vsprintf`, `gets`, or `strncpy`. Validate all arithmetic on untrusted sizes via `math_safe.h`.
