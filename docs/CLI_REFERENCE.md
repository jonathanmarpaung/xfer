# XFER CLI Reference

```text
Usage: xfer-cli <send|recv|discover|encrypt|decrypt|version|help> [options] [args...]
```

## Commands

| Command | Arguments | Description |
| :--- | :--- | :--- |
| `send` | `<path...>` (up to 64) | Send files or directories to a receiver (`--to` or `--uri` required). |
| `recv` | `[dest_dir]` (default `.`) | Listen for an incoming transfer and save into `dest_dir`. |
| `discover` | — | Scan the local network for announcing XFER receivers via UDP `47910`. |
| `encrypt` | `<src> <dst>` | Encrypt a file or directory into `.xferenc` format (Argon2id + XChaCha20-Poly1305). |
| `decrypt` | `<src> <dst>` | Decrypt a `.xferenc` file or directory. |
| `version` | — | Print XFER library version, protocol version, and enabled features (`lz4`, `crypto`). |
| `help` | — | Show usage help (`-h`, `--help`). |

## Options

Size suffixes support `K`/`k` (1024), `M`/`m` (1024²), and `G`/`g` (1024³).

| Flag | Default | Valid Values | Applies To | Description |
| :--- | :--- | :--- | :--- | :--- |
| `--to HOST[:PORT]` | — | IPv4, hostname, or `[IPv6]:PORT` | `send` | Receiver address (defaults to `--port`, port `1..65535`). |
| `--uri URI` | — | `xfer://v1?...` | `send` | Mutual-auth pairing URI (enables QR pairing mode). |
| `--port P` | `47911` | `0..65535` | `send`, `recv` | TCP port (`0` picks an ephemeral port on `recv`). |
| `--bind IP` | all (`::` / `0.0.0.0`) | IPv4/IPv6 | `recv` | Specific local interface IP to bind. |
| `--qr` | off | — | `recv` | Print Unicode QR code for the pairing URI. |
| `--ascii` | off | — | `recv` | Render QR code using plain ASCII (`##` / spaces). |
| `--crypto MODE` | `transit` | `transit`, `at-rest`, `none` | `send`, `recv` | Encryption mode. `at-rest` streams encrypted `.xferenc` files directly (resume disabled). |
| `--passphrase-file FILE` | — | File path or `-` (stdin) | `send`, `encrypt`, `decrypt` | Read passphrase from file or stdin (first line). `--passphrase` is disabled for security. |
| `--aead-only` | off | — | `send`, `recv` | Skip per-slab `XXH3-64` hashing when AEAD encryption is active (`transit` or `at-rest`). |
| `--fast-tcp` | off | — | `send`, `recv` | Skip per-slab `XXH3-64` hashing (requires `--crypto none --no-lz4`; mutually exclusive with `--aead-only`). |
| `--bbr` | off | — | `send`, `recv` | Request TCP BBR congestion control (`TCP_CONGESTION=bbr`, Linux only). |
| `--no-async-finalize` | off | — | `recv` | Disable background receiver `fsync()`/rename worker thread (`xfer-fin`). |
| `--rate SIZE` | `0` (unlimited) | Bytes/sec | `send` | Throttle outbound transfer speed (e.g. `50M`). |
| `--slab SIZE` | `4M` | Power of 2, `256K..16M` | `send`, `recv` | Slab size for large-file slicing. |
| `--pool SIZE` | `128M` | `>= 1M` | `send`, `recv` | Total in-memory slab pool budget. |
| `--channels N` | auto | `1..8` | `send`, `recv` | Maximum parallel data channels. |
| `--no-lz4` | off | — | `send`, `recv` | Disable adaptive LZ4 compression. |
| `--no-resume` | off | — | `send`, `recv` | Disable `.xferstate` resume checkpoints. |
| `--conflict POLICY` | `rename` | `rename`, `overwrite`, `skip`, `ask` | `recv` | Behavior when a destination file already exists (`ask` prompts interactively; defaults to skip on EOF/timeout). |
| `--on-error POLICY` | `fail` | `fail`, `skip` | `send` | Behavior when reading a source file fails. |
| `--yes-sas` | off | — | `send`, `recv` | Auto-accept 6-digit SAS code (use only on trusted networks / automation). |
| `--timeout SEC` | `3` | `0..3600` | `discover` | Scan duration in seconds. |
| `--watch` | off | — | `discover` | Continuously print discovered peers until `Ctrl+C`. |
| `--json` | off | — | all | Emit machine-readable, escaped JSON output. |
| `--quiet` | off | — | `send`, `recv` | Suppress progress and summary output. |

Use `--` to stop option parsing when a file path starts with `-`.

## Examples

```bash
# Receive with a QR code and interactive conflict prompts
xfer-cli recv ./incoming --qr --conflict ask

# Send a folder at max 50 MiB/s using AEAD-only integrity
xfer-cli send ./my-project --to 192.168.137.1 --rate 50M --aead-only

# Send over IPv6
xfer-cli send ./archive.tar --to "[fe80::1]:47911"

# Streaming at-rest encrypted transfer (receiver never sees plaintext)
xfer-cli recv ./vault-in --crypto at-rest
xfer-cli send ./secrets --to 192.168.137.1 --crypto at-rest

# Maximum raw throughput on a trusted direct cable (no crypto, no LZ4, no XXH3, zero-copy sendfile)
xfer-cli recv ./out --crypto none --no-lz4 --fast-tcp
xfer-cli send ./big.bin --to 192.168.137.1 --crypto none --no-lz4 --fast-tcp

# Discover peers as JSON
xfer-cli discover --timeout 3 --json

# Offline vault encryption / decryption
xfer-cli encrypt ./secrets ./secrets-vault
xfer-cli decrypt ./secrets-vault ./secrets-restored
```

## Exit Codes

| Code | Meaning |
| :--- | :--- |
| `0` | Success |
| `1` | General or internal error |
| `2` | Invalid CLI arguments or configuration |
| `3` | Network, connection, or timeout error |
| `4` | Authentication or cryptography error |
| `5` | Filesystem, disk-full, source-changed, or checksum error |
| `130` | Cancelled by user (`Ctrl+C`) |
