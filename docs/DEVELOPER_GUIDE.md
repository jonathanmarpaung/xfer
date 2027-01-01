# XFER Developer Guide

## Prerequisites

- **Linux:** CMake 3.24+, Ninja, GCC 11+ or Clang 14+, Git. For `xfer-gui`, also install `pkg-config`, `libgtk-3-dev`, and `libwebkit2gtk-4.1-dev`.
- **Windows:** Visual Studio 2022 (MSVC 17.5+ recommended), CMake 3.24+, Ninja, Git. The first `xfer-gui` configure downloads the WebView2 SDK via NuGet; `XFER_BUILD_GUI=OFF` builds 100% offline after bootstrapping dependencies.

## Building in 60 Seconds

If you extracted `xfer-1.0.0-src.zip` (which has no `.git/` directory):
```bash
./scripts/bootstrap_deps.sh   # or .\scripts\bootstrap_deps.ps1 on Windows
```
Then configure, build, and test:
```bash
cmake --preset linux-asan     # or linux-release / linux-tsan / win-release
cmake --build --preset linux-asan
ctest --preset linux-asan
```

## Embedding `libxfer` in Another CMake Project

Via `add_subdirectory()`:
```cmake
add_subdirectory(third_party/xfer)
target_link_libraries(my_app PRIVATE xfer::xfer)
```
Via `find_package()` after `cmake --install`:
```cmake
find_package(xfer 1.0 REQUIRED)
target_link_libraries(my_app PRIVATE xfer::xfer)
```
See `examples/minimal_c/` for a complete working example.

## Mental Map of the Codebase

- `include/xfer/` — Public ABI-stable C11 headers (only headers apps may include).
- `src/core/` — Pure, OS-free C11 primitives, codec, manifest, slab, URI, `.xferenc`, and Monocypher wrapper.
- `src/engine/` — Session state machine, work queue, file table, state store, discovery, and vault runner.
- `src/platform/` — Win32 (`windows/`) and POSIX/GNU (`linux/`) abstractions behind `pal.h`.
- `src/transport/tcp/` — TCP backends behind `transport_dal.h`.
- `apps/cli/`, `apps/gui/`, `apps/bench/` — Command-line app, desktop GUI (`webview`), and benchmark helper.

## Troubleshooting

- **Wayland WebKitGTK flicker:** Launch with `WEBKIT_DISABLE_DMABUF_RENDERER=1 ./xfer-gui`.
- **Windows Developer Prompt:** Run `win-*` presets inside an *x64 Native Tools Command Prompt for VS 2022*.
