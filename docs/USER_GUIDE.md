# XFER User Guide

Welcome! This guide explains how to send and receive files with XFER in plain English—no programming background needed.

## Sending Files in 3 Steps

1. Open **XFER** on the receiving laptop, go to **Receive**, and click **Start Receiving**.
2. Open **XFER** on the sending laptop, drop your files or folders into the **Send** area (or click **Select Files** / **Select Folders**).
3. Click the receiver under **Nearby Devices** (or paste its `xfer://v1?...` URI), verify that the **6-digit code** matches on both screens, and watch the transfer finish.

## Understanding the Lock Modes

- **In-Transit (Recommended, default):** Creates a locked tunnel between the two laptops so nobody else on the Wi-Fi can read filenames or data. Files arrive normal and ready to open.
- **Vault / At-Rest (`.xferenc`):** Locks each file with your passphrase before it leaves your laptop. The receiver stores `.xferenc` files and cannot open them without the passphrase.
- **None:** Fastest option when both laptops are connected directly via your own private hotspot (already protected by WPA2/WPA3).

## Tip: Double Your Speed with a Direct Hotspot

Wi-Fi sends and receives one hop at a time. Going `Laptop A -> Router -> Laptop B` cuts speed roughly in half. Turn on **Mobile Hotspot (5 GHz or 6 GHz)** on one laptop and connect the other laptop directly to it, placing them 0.5–2 meters apart.

## Firewall Rules (One-Time Setup)

If devices cannot see each other, allow **TCP 47911** (transfer) and **UDP 47910** (discovery):

**Ubuntu / Debian (`ufw`):**
```bash
sudo ufw allow 47910/udp
sudo ufw allow 47911/tcp
```

**Windows (PowerShell as Administrator):**
```powershell
New-NetFirewallRule -DisplayName "XFER Transfer" -Direction Inbound -Protocol TCP -LocalPort 47911 -Action Allow
New-NetFirewallRule -DisplayName "XFER Discovery" -Direction Inbound -Protocol UDP -LocalPort 47910 -Action Allow
```

## Frequently Asked Questions

- **What if Wi-Fi drops at 95%?** XFER keeps temporary staging files inside `.xfer_sessions/` and resumes from the last verified checkpoint when you restart the transfer.
- **Why is receiving slightly slower than sending?** Antivirus scanners inspect incoming files in real time, and some SSDs slow down once their fast write cache fills up.
- **Can I encrypt or decrypt `.xferenc` files offline?** Yes—use the **Vault** tab or `xfer-cli encrypt` / `xfer-cli decrypt`.
