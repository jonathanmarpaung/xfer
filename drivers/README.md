# Optional Kernel Driver Shims (`drivers/`)

**XFER v2.0.0 does not require or ship any kernel driver.** Standard OS TCP stacks saturate Wi-Fi 6E (~170-225 MB/s) from user space with low CPU overhead, without administrator privileges, EV code-signing certificates, or disabling Secure Boot.

## Future Cross-Platform Extension Model

Because Windows (WDF/KMDF) and Linux (LKM) cannot share a single compiled kernel binary, `libxfer` keeps 95%+ of its logic in user space (`src/core/` and `src/engine/`) and isolates transport I/O behind `src/internal/transport_dal.h` (`XferTransportOps`).

1. Place shared plain-C `IOCTL` descriptor structs in `drivers/common/`.
2. Implement a thin Windows WDF shim in `drivers/windows_wdf/` exposing `\\.\XferDev0`.
3. Implement a thin Linux LKM shim in `drivers/linux_lkm/` exposing `/dev/xfer0`.
4. Support four minimal `IOCTL` operations: `GET_CAPS`, `REG_POOL` (called via `registerPool`), `UNREG_POOL`, and `SUBMIT_RING`.
5. Add a user-space backend in `src/transport/custom_drv/` implementing `XferTransportOps` and pass it via `XferConfig.custom_transport`. Zero lines in `src/core/` need to change.
