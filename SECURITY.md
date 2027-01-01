# Security Policy

## Reporting a Vulnerability

Open a private security advisory on GitHub (or contact the maintainers directly) with reproduction steps instead of filing a public issue.

## Security Model Summary

- **Protected:** Passive eavesdropping, active MITM (Commit-then-Reveal SAS / QR PSK), downgrade, replay/reordering/splicing, path traversal, zip bombs/OOM, UDP flood/spoofing, XSS in WebView (strict CSP, zero `innerHTML`), and terminal escape injection.
- **Out of scope / residual:** Traffic-analysis metadata (size/duration), compromised OS/kernel, WebView engine bugs owned by OS vendors, consumer SSDs that do not honor `fsync`, and immutable JavaScript passphrase strings in `xfer-gui` (use `xfer-cli` interactive prompt for high-sensitivity vaults).
