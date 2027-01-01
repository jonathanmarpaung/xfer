# XFER User Guide

## Installation

Download the latest release for your platform from **GitHub Releases**:
- **Windows (x64):** Extract `xfer-v1.1.0-windows-x64.zip` or download `xfer-gui-windows-x64.exe` / `xfer-cli-windows-x64.exe`. *(Requires Microsoft Edge WebView2 Runtime on Windows 10 for the GUI; preinstalled on Windows 11.)*
- **Linux (x86_64):** Install `xfer-v1.1.0-linux-x86_64.deb` (`sudo apt install ./xfer-v1.1.0-linux-x86_64.deb`) or extract the `.tar.gz` archive. The GUI requires GTK 3 and WebKitGTK 4.1.
- **Android (8.0+):** Install the `.apk` file (enable *Install unknown apps* if prompted).

### Verify Your Download (Optional)

```bash
sha256sum -c SHA256SUMS.txt --ignore-missing
```

## Quick Start: Sending & Receiving

Both devices must be on the **same local network** (Wi-Fi router, Ethernet LAN, or mobile hotspot).

### Desktop GUI (`xfer-gui`) & Android App
1. On the **receiving** device, open the **Receive** tab and click **Start Receiving**.
   - Note the displayed `IP:47911` address and **QR Code** / pairing URI (`xfer://v1?...`).
2. On the **sending** device, open the **Send** tab:
   - Click **Add Files** or **Add Folder** to queue items. *(On Android, you can also pick files in your Gallery/File Manager and tap **Share → XFER**.)*
   - Select the receiver from **Nearby Devices**, enter `IP:47911`, or paste/scan the **QR Code**.
   - Click **Send Now**.
3. **Verify pairing:**
   - If you connected by IP or Nearby Devices, both screens display a **6-digit SAS code**. Confirm the codes match and tap **Match & Continue** (or **Reject** if they differ).
   - If you scanned the QR Code (or pasted the `xfer://v1?...` URI), pairing is authenticated automatically.
4. Wait for the transfer to finish. On Android, received files are saved to **`Downloads/XFER/`**.

### Command Line (`xfer-cli`)
```bash
# Receiver
xfer-cli recv ./incoming --qr

# Sender (using IP)
xfer-cli send ./video.mkv --to 192.168.1.25

# Sender (using QR URI from receiver)
xfer-cli send ./video.mkv --uri "xfer://v1?h=192.168.1.25&p=47911&k=...&t=..."
```

## Offline Encrypted Vault (`.xferenc`)

To encrypt files before storing them on a USB drive or sending them over an untrusted channel, use the standalone **Vault**:
- **CLI:**
  ```bash
  xfer-cli encrypt ./secrets ./secrets-vault
  xfer-cli decrypt ./secrets-vault ./secrets-restored
  ```
- **Android:** Open the **Vault** tab, choose **Encrypt** or **Decrypt**, enter a passphrase, and pick a file. Output is saved to `Downloads/XFER/`.

> **Important:** Passphrases are never stored. If you lose your passphrase, `.xferenc` files cannot be recovered.

## Troubleshooting

- **No nearby devices appear:** Make sure both devices are on the same Wi-Fi/hotspot (not isolated by guest Wi-Fi AP isolation) and allow UDP `47910` and TCP `47911` in your firewall. You can always connect directly using the receiver's `IP:47911` or QR Code.
- **Connection blocked on Windows Firewall:** Allow `xfer-cli.exe` / `xfer-gui.exe` on **Private networks** when prompted.
- **Transfer paused or interrupted:** Keep partial files and start the same transfer again with the same destination folder—XFER resumes from the last `.xferstate` checkpoint.
- **`--crypto at-rest` returns "Not supported":** In v1.1.0, live transfer sessions support `transit` (default) and `none`. Encrypt files first using the standalone **Vault** (`xfer-cli encrypt` or the Android Vault tab).
