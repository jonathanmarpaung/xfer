# XFER Linux Guide (GTK4 + Libadwaita)

## Dependencies (Ubuntu 24.04 / Debian)

```bash
sudo apt-get install -y cmake ninja-build pkg-config gcc libgtk-4-dev libadwaita-1-dev libcairo2-dev
```

## Building

```bash
./scripts/bootstrap_deps.sh
cmake --preset linux-release -DXFER_BUILD_GUI=ON
cmake --build --preset linux-release
ctest --preset linux-release
./build/linux-release/bin/xfer-gui
```

To build against system-installed `xxHash`, `lz4`, `monocypher` (≥ 4.0), and `qrcodegen` instead of `third_party/`, add `-DXFER_USE_SYSTEM_DEPS=ON`.

## Packaging (`.tar.gz` / `.deb`)

```bash
cmake --build --preset linux-release --target package
```

Configuration and TOFU fingerprints are stored in `~/.config/xfer/config.ini` and `trusted.ini` (`0700`). Passphrases are never persisted.
