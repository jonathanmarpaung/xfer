#include "xfer/status.h"
XFER_API const char *xferStatusString(XferStatus s) {
  switch (s) {
    case XFER_OK:
      return "XFER_OK";
    case XFER_ERR_INVALID_ARG:
      return "XFER_ERR_INVALID_ARG";
    case XFER_ERR_NOMEM:
      return "XFER_ERR_NOMEM";
    case XFER_ERR_OVERFLOW:
      return "XFER_ERR_OVERFLOW";
    case XFER_ERR_BUFFER_TOO_SMALL:
      return "XFER_ERR_BUFFER_TOO_SMALL";
    case XFER_ERR_NOT_SUPPORTED:
      return "XFER_ERR_NOT_SUPPORTED";
    case XFER_ERR_INVALID_STATE:
      return "XFER_ERR_INVALID_STATE";
    case XFER_ERR_WOULD_BLOCK:
      return "XFER_ERR_WOULD_BLOCK";
    case XFER_ERR_TIMEOUT:
      return "XFER_ERR_TIMEOUT";
    case XFER_ERR_CANCELLED:
      return "XFER_ERR_CANCELLED";
    case XFER_ERR_PROTO_BAD_MAGIC:
      return "XFER_ERR_PROTO_BAD_MAGIC";
    case XFER_ERR_PROTO_VERSION_MISMATCH:
      return "XFER_ERR_PROTO_VERSION_MISMATCH";
    case XFER_ERR_PROTO_MALFORMED:
      return "XFER_ERR_PROTO_MALFORMED";
    case XFER_ERR_PROTO_CHECKSUM:
      return "XFER_ERR_PROTO_CHECKSUM";
    case XFER_ERR_PROTO_TOO_LARGE:
      return "XFER_ERR_PROTO_TOO_LARGE";
    case XFER_ERR_PATH_UNSAFE:
      return "XFER_ERR_PATH_UNSAFE";
    case XFER_ERR_MANIFEST_INVALID:
      return "XFER_ERR_MANIFEST_INVALID";
    case XFER_ERR_IO_READ:
      return "XFER_ERR_IO_READ";
    case XFER_ERR_IO_WRITE:
      return "XFER_ERR_IO_WRITE";
    case XFER_ERR_IO_OPEN:
      return "XFER_ERR_IO_OPEN";
    case XFER_ERR_IO_SYNC:
      return "XFER_ERR_IO_SYNC";
    case XFER_ERR_IO_DISK_FULL:
      return "XFER_ERR_IO_DISK_FULL";
    case XFER_ERR_IO_NOT_FOUND:
      return "XFER_ERR_IO_NOT_FOUND";
    case XFER_ERR_IO_PERMISSION:
      return "XFER_ERR_IO_PERMISSION";
    case XFER_ERR_IO_EXISTS:
      return "XFER_ERR_IO_EXISTS";
    case XFER_ERR_SOURCE_CHANGED:
      return "XFER_ERR_SOURCE_CHANGED";
    case XFER_ERR_NET_CONNECT:
      return "XFER_ERR_NET_CONNECT";
    case XFER_ERR_NET_BIND:
      return "XFER_ERR_NET_BIND";
    case XFER_ERR_NET_SEND:
      return "XFER_ERR_NET_SEND";
    case XFER_ERR_NET_RECV:
      return "XFER_ERR_NET_RECV";
    case XFER_ERR_NET_CLOSED:
      return "XFER_ERR_NET_CLOSED";
    case XFER_ERR_NET_RESET:
      return "XFER_ERR_NET_RESET";
    case XFER_ERR_BIND_FAILED:
      return "XFER_ERR_BIND_FAILED";
    case XFER_ERR_CRYPTO_DISABLED:
      return "XFER_ERR_CRYPTO_DISABLED";
    case XFER_ERR_CRYPTO_AUTH_FAILED:
      return "XFER_ERR_CRYPTO_AUTH_FAILED";
    case XFER_ERR_CRYPTO_KEY_EXCHANGE:
      return "XFER_ERR_CRYPTO_KEY_EXCHANGE";
    case XFER_ERR_CRYPTO_RNG:
      return "XFER_ERR_CRYPTO_RNG";
    case XFER_ERR_AUTH_REJECTED:
      return "XFER_ERR_AUTH_REJECTED";
    case XFER_ERR_CRYPTO_DOWNGRADE:
      return "XFER_ERR_CRYPTO_DOWNGRADE";
    case XFER_ERR_SYS_THREAD:
      return "XFER_ERR_SYS_THREAD";
    case XFER_ERR_SYS_INTERNAL:
      return "XFER_ERR_SYS_INTERNAL";
    default:
      return "XFER_ERR_UNKNOWN";
  }
}
XFER_API const char *xferStatusHint(XferStatus s) {
  switch (s) {
    case XFER_OK:
      return "Completed successfully.";
    case XFER_ERR_INVALID_ARG:
      return "Invalid transfer settings or address. Check your encryption, integrity, and port "
             "options.";
    case XFER_ERR_NOMEM:
      return "Out of memory. Try lowering the RAM pool budget in Settings.";
    case XFER_ERR_NOT_SUPPORTED:
      return "This option or mode is not supported by this build.";
    case XFER_ERR_INVALID_STATE:
      return "Another operation is already in progress or the session is not ready.";
    case XFER_ERR_TIMEOUT:
      return "Connection timed out. Check that both devices share the same Wi-Fi/hotspot, disable "
             "VPNs, and allow TCP 47911 in your firewall.";
    case XFER_ERR_NET_CONNECT:
      return "Could not reach the receiver. Verify the LAN IP (not a VPN/virtual IP), port, and "
             "firewall rules.";
    case XFER_ERR_NET_BIND:
      return "Port is already in use or blocked. Wait a moment, close other XFER instances, or "
             "pick another port.";
    case XFER_ERR_NET_CLOSED:
      return "The other device closed the connection unexpectedly (e.g. cancelled, crashed, or "
             "mismatched encryption mode).";
    case XFER_ERR_NET_RESET:
      return "The network connection was reset. Check Wi-Fi stability and firewall/antivirus "
             "rules.";
    case XFER_ERR_NET_SEND:
    case XFER_ERR_NET_RECV:
      return "Network read/write failed mid-transfer. Check your Wi-Fi or cable connection and "
             "retry.";
    case XFER_ERR_BIND_FAILED:
      return "Failed to attach a parallel data channel. Retry, or lower Max Parallel Channels in "
             "Settings.";
    case XFER_ERR_PROTO_BAD_MAGIC:
      return "The remote port did not reply with the XFER protocol. Verify the IP address and "
             "port.";
    case XFER_ERR_PROTO_VERSION_MISMATCH:
      return "Incompatible XFER protocol version. Update XFER on both devices.";
    case XFER_ERR_PROTO_MALFORMED:
      return "Received an unexpected or malformed message during handshake/transfer.";
    case XFER_ERR_PROTO_TOO_LARGE:
      return "Received a message larger than the allowed limit.";
    case XFER_ERR_PATH_UNSAFE:
      return "Blocked an unsafe file path or symbolic link.";
    case XFER_ERR_MANIFEST_INVALID:
      return "The file list (manifest) could not be parsed or exceeded the limit.";
    case XFER_ERR_IO_DISK_FULL:
      return "Not enough free disk space in the destination folder.";
    case XFER_ERR_IO_PERMISSION:
      return "Permission denied while accessing the file or folder.";
    case XFER_ERR_IO_NOT_FOUND:
      return "A selected file or destination folder could not be found.";
    case XFER_ERR_IO_OPEN:
    case XFER_ERR_IO_READ:
    case XFER_ERR_IO_WRITE:
    case XFER_ERR_IO_SYNC:
      return "File I/O error on the source or destination storage.";
    case XFER_ERR_SOURCE_CHANGED:
      return "A source file was modified while transferring. Retry once the file stops changing.";
    case XFER_ERR_PROTO_CHECKSUM:
      return "Data integrity check failed. Transfer stopped safely to prevent corruption.";
    case XFER_ERR_CRYPTO_AUTH_FAILED:
      return "Authentication failed or passphrase is incorrect.";
    case XFER_ERR_CRYPTO_KEY_EXCHANGE:
      return "Key exchange failed. Retry the transfer.";
    case XFER_ERR_AUTH_REJECTED:
      return "Pairing was rejected by one of the devices.";
    case XFER_ERR_CRYPTO_DOWNGRADE:
      return "Encryption modes do not match between sender and receiver. Match them in Settings "
             "(e.g. In-Transit on both).";
    case XFER_ERR_CRYPTO_DISABLED:
      return "This build of XFER was compiled without encryption support.";
    case XFER_ERR_CANCELLED:
      return "Transfer was cancelled.";
    default:
      return "An unexpected error occurred. Copy the error log for details.";
  }
}
