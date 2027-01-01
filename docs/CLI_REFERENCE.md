# XFER CLI Reference

## Common Recipes

```bash
xfer-cli recv ./incoming --qr
xfer-cli send ./my-project --to 192.168.137.1
xfer-cli send ./video.mkv --uri "xfer://v1?h=192.168.137.1&p=47911&k=...&t=..."
xfer-cli send ./iso.img --to 10.42.0.1 --rate 50M
xfer-cli recv ./out --crypto none --no-lz4 --fast-tcp
xfer-cli send ./big.bin --to 192.168.137.1 --crypto none --no-lz4 --fast-tcp
xfer-cli encrypt ./secrets ./secrets-vault
xfer-cli decrypt ./secrets-vault ./secrets-restored
xfer-cli discover --timeout 3 --json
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
