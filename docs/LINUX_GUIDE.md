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

Configuration and TOFU fingerprints are stored in `~/.config/xfer/config.ini` and `trusted.ini` (`0700`). Passphrases are never persisted.
