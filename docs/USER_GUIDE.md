# XFER User Guide

## Installation

Download the latest release for your platform from **GitHub Releases**:
- **Windows (x64):** Extract the entire `xfer-v2.0.0-windows-x64.zip` folder (contains the self-contained native WinUI 3 `xfer-gui.exe`, its Windows App SDK runtime files, and `xfer-cli.exe`), or download `xfer-cli-windows-x64.exe` alone for CLI-only usage. Requires Windows 10 (1809+) or Windows 11.
- **Linux (x86_64):** Install `xfer-v2.0.0-linux-x86_64.deb` (`sudo apt install ./xfer-v2.0.0-linux-x86_64.deb`) or extract the `.tar.gz` archive. The native GUI requires `libgtk-4-1` and `libadwaita-1-0`.
- **Android (8.0+):** Install the `.apk` file (enable *Install unknown apps* if prompted). If upgrading from a previous debug APK signed with a different key, uninstall the older version first.

### Verify Your Download (Optional)

```bash
sha256sum -c SHA256SUMS.txt --ignore-missing
```

## Quick Start: Sending & Receiving

Both devices must be on the **same local network** (Wi-Fi router, Ethernet LAN, or mobile hotspot).

### Desktop GUI (`xfer-gui`) & Android App
1. On the **receiving** device, open the **Receive** tab and click **Start Receiving**.
   - Note the displayed `IP:47911` address and **QR Code** / pairing URI (`xfer://v1?...`).
   - All three platforms (Linux, Windows, Android) announce themselves over UDP `47910` while listening.
2. On the **sending** device, open the **Send** tab:
   - Click **Add Files** or **Add Folder** (or **drag and drop** on Linux/Windows) to queue items (up to 64 top-level items on desktop). *(On Android, you can also pick files in your Gallery/File Manager and tap **Share → XFER**.)*
   - Select the receiver from **Nearby Devices**, enter `IP:47911`, or paste/scan the **QR Code** *(Android includes a flashlight toggle)*.
   - Click **Send Now**.
3. **Verify pairing:**
   - If you connected by IP or Nearby Devices, both screens display a **6-digit SAS code**. Confirm the codes match and tap **Match & Continue** (or **Reject** if they differ).
   - Check **Remember this device (TOFU)** to skip the SAS prompt on future transfers with the same peer key fingerprint.
   - If you scanned the QR Code (or pasted the `xfer://v1?...` URI), pairing is authenticated automatically.
4. **Resolve conflicts (if enabled):** If **File Conflict Policy** is set to **Ask Every Time**, XFER prompts you to **Keep Both**, **Overwrite**, or **Skip** existing files.
5. Wait for the transfer to finish. On Android, received files are saved to **`Downloads/XFER/`**.

### Command Line (`xfer-cli`)
```bash
# Receiver (with QR code and interactive conflict prompt)
xfer-cli recv ./incoming --qr --conflict ask

# Sender (using IP, skipping redundant XXH3 under AEAD)
xfer-cli send ./video.mkv --to 192.168.1.25 --aead-only

# Sender (using QR URI from receiver)
xfer-cli send ./video.mkv --uri "xfer://v1?h=192.168.1.25&p=47911&k=...&t=..."

# Sender (streaming at-rest encryption; receiver writes .xferenc files directly)
xfer-cli recv ./incoming --crypto at-rest
xfer-cli send ./secrets --to 192.168.1.25 --crypto at-rest
```

## Settings Highlights

Open the **Settings** tab (Linux, Windows, Android) to configure:
- **Encryption Mode:** `In-Transit (XChaCha20)` (default), `At-Rest (.xferenc)`, or `None (Plaintext)`.
- **Integrity Mode:** `AEAD-Only (Faster)` (skips redundant `XXH3-64` while encrypted), `Full XXH3-64`, or `Fast TCP (No Hash)` (requires plaintext and LZ4 off).
- **File Conflict Policy:** `Auto-Rename` (default), `Overwrite`, `Skip`, or `Ask Every Time`.
- **Performance:** RAM pool budget (`32–256 MiB` desktop, `32–128 MiB` Android), max parallel channels, adaptive LZ4, resume checkpoints, async finalizer (`fsync`), and TCP BBR (Linux).

## Offline Encrypted Vault (`.xferenc`)

To encrypt or decrypt files locally without starting a transfer, use the **Vault** (available on **CLI**, **Linux**, **Windows**, and **Android**):
- **GUI / Android:** Open the **Vault** tab, choose **Encrypt** or **Decrypt**, pick a file, enter a passphrase (confirmed on encrypt), and start. On Android, output is exported to `Downloads/XFER/`.
- **CLI:**
  ```bash
  xfer-cli encrypt ./secrets ./secrets-vault
  xfer-cli decrypt ./secrets-vault ./secrets-restored
  ```

> **Important:** Passphrases are never stored. If you lose your passphrase, `.xferenc` files cannot be recovered.

## Troubleshooting

- **No nearby devices appear:** Make sure both devices are on the same Wi-Fi/hotspot (not isolated by guest Wi-Fi AP isolation) and allow UDP `47910` and TCP `47911` in your firewall. You can always connect directly using the receiver's `IP:47911` or QR Code.
- **Connection blocked on Windows Firewall:** Allow `xfer-cli.exe` / `xfer-gui.exe` on **Private networks** when prompted.
- **Windows GUI does not start:** Make sure you extracted the **entire** `.zip` folder (do not copy `xfer-gui.exe` alone without its DLLs and `resources.pri`).
- **Transfer paused or interrupted:** Keep partial files and start the same transfer again with the same destination folder—XFER resumes from the last `.xferstate` checkpoint. *(Note: resume checkpoints are disabled for `At-Rest` streaming sessions in v2.0.0.)*
