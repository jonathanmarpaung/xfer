#ifndef XFER_WIN_CORE_BRIDGE_H
#define XFER_WIN_CORE_BRIDGE_H
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "xfer/xfer.h"
namespace xfer_win {
inline constexpr std::size_t kSpeedSamples = 60u;
inline constexpr std::uint16_t kDefaultPort = 47911u;
inline constexpr std::uint16_t kDefaultUdpPort = 47910u;
inline constexpr std::size_t kMaxQueueItems = 64u;
struct SecureString {
  std::string value;
  SecureString() = default;
  explicit SecureString(std::string s) : value(std::move(s)) {}
  SecureString(const SecureString &) = delete;
  SecureString &operator=(const SecureString &) = delete;
  SecureString(SecureString &&other) noexcept : value(std::move(other.value)) {}
  SecureString &operator=(SecureString &&other) noexcept {
    if (this != &other) { wipe(); value = std::move(other.value); }
    return *this;
  }
  ~SecureString() { wipe(); }
  void wipe() noexcept { if (!value.empty()) { xferSecureZero(value.data(), value.size()); value.clear(); } }
};
struct WinConfig {
  std::string device_name = "Windows-Device";
  int theme = 0, crypto_mode = 1, integrity_mode = 2, pool_mib = 128, max_channels = 4, tcp_port = 47911, conflict_policy = 0;
  bool enable_lz4 = true, enable_resume = true, enable_async_finalize = true;
  std::string recv_dir;
};
struct SpeedRing {
  std::array<std::uint64_t, kSpeedSamples> data{};
  std::size_t count = 0u;
  void clear() noexcept { count = 0u; }
  void push(std::uint64_t bps) noexcept;
  std::uint64_t max_value() const noexcept;
};
struct QrImageBgra { int size = 0; std::vector<std::uint8_t> pixels; };
std::string format_bytes(std::uint64_t bytes);
std::string format_eta(std::uint64_t seconds);
std::string format_sas(const std::string &raw);
std::string sanitize_single_line(const std::string &s, std::size_t max_len);
bool parse_host_port(const std::string &input, std::string &host_out, std::uint16_t &port_out);
const char *os_kind_name(std::uint8_t os_kind);
const char *os_kind_glyph(std::uint8_t os_kind);
WinConfig default_config(const std::string &hostname, const std::string &downloads_dir);
std::string serialize_config_ini(const WinConfig &cfg);
WinConfig parse_config_ini(const std::string &ini, const WinConfig &defaults);
void apply_common_xfer_config(const WinConfig &wcfg, XferConfig &out);
bool is_valid_fingerprint_hex(const std::string &fp_hex);
bool trusted_ini_contains(const std::string &ini, const std::string &fp_hex);
std::string trusted_ini_insert(const std::string &ini, const std::string &fp_hex, const std::string &label);
std::string derive_vault_output_path(const std::string &src, bool is_encrypt);
bool build_qr_bgra(const std::string &uri, int target_px, QrImageBgra &out);
#if defined(_WIN32)
std::wstring utf8_to_wide(const std::string &u8);
std::string wide_to_utf8(const std::wstring &w);
std::string get_local_appdata_xfer_dir();
std::string get_default_downloads_xfer_dir();
std::string get_windows_hostname();
#endif
} // namespace xfer_win
#endif
