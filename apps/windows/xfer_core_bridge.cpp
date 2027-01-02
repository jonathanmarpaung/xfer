#include "xfer_core_bridge.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <qrcodegen.h>
#if defined(_WIN32)
#include <windows.h>
#include <shlobj.h>
#endif

namespace xfer_win {
namespace {
int clamp_int(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
bool parse_port_str(const std::string &s, std::uint16_t &out) {
  if (s.empty() || s[0] < '0' || s[0] > '9') { return false; }
  char *end = nullptr; unsigned long v = std::strtoul(s.c_str(), &end, 10);
  if (!end || *end != '\0' || v == 0ul || v > 65535ul) { return false; }
  out = static_cast<std::uint16_t>(v); return true;
}
std::string trim_ws(const std::string &s) {
  std::size_t a = 0u, b = s.size();
  while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) { ++a; }
  while (b > a && (s[b - 1u] == ' ' || s[b - 1u] == '\t' || s[b - 1u] == '\r' || s[b - 1u] == '\n')) { --b; }
  return s.substr(a, b - a);
}
bool parse_int_strict(const std::string &s, int &out) {
  if (s.empty()) { return false; }
  char *end = nullptr; long v = std::strtol(s.c_str(), &end, 10);
  if (!end || *end != '\0') { return false; }
  out = static_cast<int>(v); return true;
}
} // namespace

void SpeedRing::push(std::uint64_t bps) noexcept {
  if (count < kSpeedSamples) { data[count++] = bps; }
  else { std::memmove(data.data(), data.data() + 1, (kSpeedSamples - 1u) * sizeof(std::uint64_t)); data[kSpeedSamples - 1u] = bps; }
}
std::uint64_t SpeedRing::max_value() const noexcept {
  std::uint64_t mx = 1u; for (std::size_t i = 0u; i < count; ++i) { if (data[i] > mx) { mx = data[i]; } } return mx;
}
std::string format_bytes(std::uint64_t bytes) {
  char buf[48]; double v = static_cast<double>(bytes);
  if (v >= 1073741824.0) { std::snprintf(buf, sizeof(buf), "%.2f GiB", v / 1073741824.0); }
  else if (v >= 1048576.0) { std::snprintf(buf, sizeof(buf), "%.2f MiB", v / 1048576.0); }
  else if (v >= 1024.0) { std::snprintf(buf, sizeof(buf), "%.1f KiB", v / 1024.0); }
  else { std::snprintf(buf, sizeof(buf), "%llu B", static_cast<unsigned long long>(bytes)); }
  return buf;
}
std::string format_eta(std::uint64_t sec) {
  char buf[48]; if (sec == 0u) { return "--"; }
  if (sec >= 3600u) { std::snprintf(buf, sizeof(buf), "%lluh %llum", static_cast<unsigned long long>(sec / 3600u), static_cast<unsigned long long>((sec % 3600u) / 60u)); }
  else if (sec >= 60u) { std::snprintf(buf, sizeof(buf), "%llum %llus", static_cast<unsigned long long>(sec / 60u), static_cast<unsigned long long>(sec % 60u)); }
  else { std::snprintf(buf, sizeof(buf), "%llus", static_cast<unsigned long long>(sec)); }
  return buf;
}
std::string format_sas(const std::string &raw) {
  return raw.size() >= 6u ? (raw.substr(0, 3) + " " + raw.substr(3, 3)) : (raw.empty() ? "------" : raw);
}
std::string sanitize_single_line(const std::string &s, std::size_t max_len) {
  std::string out; out.reserve(std::min(s.size(), max_len));
  for (char raw : s) {
    unsigned char c = static_cast<unsigned char>(raw);
    if (out.size() >= max_len) { break; }
    out.push_back((c == '\r' || c == '\n' || c == '\t' || c < 0x20u || c == 0x7Fu) ? ' ' : static_cast<char>(c));
  }
  return trim_ws(out);
}
bool parse_host_port(const std::string &input, std::string &host_out, std::uint16_t &port_out) {
  std::string t = trim_ws(input); if (t.empty()) { return false; }
  if (t.front() == '[') {
    std::size_t rb = t.find(']'); if (rb == std::string::npos || rb <= 1u) { return false; }
    std::string h = t.substr(1u, rb - 1u);
    if (rb + 1u == t.size()) { host_out = std::move(h); return true; }
    if (t[rb + 1u] != ':') { return false; }
    std::uint16_t p = port_out; if (!parse_port_str(t.substr(rb + 2u), p)) { return false; }
    host_out = std::move(h); port_out = p; return true;
  }
  std::size_t first = t.find(':'), last = t.rfind(':');
  if (first != std::string::npos && first == last) {
    std::string h = t.substr(0u, first); if (h.empty()) { return false; }
    std::uint16_t p = port_out; if (!parse_port_str(t.substr(first + 1u), p)) { return false; }
    host_out = std::move(h); port_out = p; return true;
  }
  host_out = std::move(t); return true;
}
const char *os_kind_name(std::uint8_t k) {
  switch (k) { case XFER_OS_LINUX: return "Linux"; case XFER_OS_WINDOWS: return "Windows"; case XFER_OS_MACOS: return "macOS"; case XFER_OS_ANDROID: return "Android"; default: return "Device"; }
}
const char *os_kind_glyph(std::uint8_t k) {
  switch (k) { case XFER_OS_ANDROID: return "\uE8EA"; case XFER_OS_LINUX: case XFER_OS_WINDOWS: case XFER_OS_MACOS: return "\uE7F8"; default: return "\uE968"; }
}
WinConfig default_config(const std::string &hostname, const std::string &downloads_dir) {
  WinConfig cfg; std::string clean = sanitize_single_line(hostname, 64u);
  cfg.device_name = clean.empty() ? "Windows-Device" : clean; cfg.recv_dir = downloads_dir; return cfg;
}
std::string serialize_config_ini(const WinConfig &cfg) {
  std::ostringstream os;
  os << "[xfer]\ndevice_name=" << sanitize_single_line(cfg.device_name, 128u)
     << "\nrecv_dir=" << sanitize_single_line(cfg.recv_dir, 4095u)
     << "\ntheme=" << clamp_int(cfg.theme, 0, 2)
     << "\ncrypto_mode=" << clamp_int(cfg.crypto_mode, 0, 2)
     << "\nintegrity_mode=" << clamp_int(cfg.integrity_mode, 0, 2)
     << "\npool_mib=" << clamp_int(cfg.pool_mib, 32, 256)
     << "\nmax_channels=" << clamp_int(cfg.max_channels, 1, 8)
     << "\ntcp_port=" << clamp_int(cfg.tcp_port, 1024, 65535)
     << "\nconflict_policy=" << clamp_int(cfg.conflict_policy, 0, 3)
     << "\nenable_lz4=" << (cfg.enable_lz4 ? 1 : 0)
     << "\nenable_resume=" << (cfg.enable_resume ? 1 : 0)
     << "\nenable_async_finalize=" << (cfg.enable_async_finalize ? 1 : 0) << "\n";
  return os.str();
}
WinConfig parse_config_ini(const std::string &ini, const WinConfig &defaults) {
  WinConfig cfg = defaults; std::istringstream is(ini); std::string line;
  while (std::getline(is, line)) {
    line = trim_ws(line); if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[') { continue; }
    std::size_t eq = line.find('='); if (eq == std::string::npos) { continue; }
    std::string k = trim_ws(line.substr(0u, eq)), v = trim_ws(line.substr(eq + 1u)); int iv = 0;
    if (k == "device_name" && !v.empty()) { cfg.device_name = sanitize_single_line(v, 128u); }
    else if (k == "recv_dir" && !v.empty()) { cfg.recv_dir = sanitize_single_line(v, 4095u); }
    else if (k == "theme" && parse_int_strict(v, iv)) { cfg.theme = clamp_int(iv, 0, 2); }
    else if (k == "crypto_mode" && parse_int_strict(v, iv)) { cfg.crypto_mode = clamp_int(iv, 0, 2); }
    else if (k == "integrity_mode" && parse_int_strict(v, iv)) { cfg.integrity_mode = clamp_int(iv, 0, 2); }
    else if (k == "pool_mib" && parse_int_strict(v, iv)) { cfg.pool_mib = clamp_int(iv, 32, 256); }
    else if (k == "max_channels" && parse_int_strict(v, iv)) { cfg.max_channels = clamp_int(iv, 1, 8); }
    else if (k == "tcp_port" && parse_int_strict(v, iv)) { cfg.tcp_port = clamp_int(iv, 1024, 65535); }
    else if (k == "conflict_policy" && parse_int_strict(v, iv)) { cfg.conflict_policy = clamp_int(iv, 0, 3); }
    else if (k == "enable_lz4" && parse_int_strict(v, iv)) { cfg.enable_lz4 = (iv != 0); }
    else if (k == "enable_resume" && parse_int_strict(v, iv)) { cfg.enable_resume = (iv != 0); }
    else if (k == "enable_async_finalize" && parse_int_strict(v, iv)) { cfg.enable_async_finalize = (iv != 0); }
  }
  return cfg;
}
void apply_common_xfer_config(const WinConfig &wcfg, XferConfig &out) {
  xferConfigInitDefault(&out);
  out.device_name = wcfg.device_name.c_str();
  out.port = static_cast<std::uint16_t>(clamp_int(wcfg.tcp_port, 1024, 65535));
  out.pool_bytes = static_cast<std::size_t>(clamp_int(wcfg.pool_mib, 32, 256)) * 1048576u;
  out.max_channels = static_cast<std::uint16_t>(clamp_int(wcfg.max_channels, 1, 8));
  out.crypto_mode = static_cast<XferCryptoMode>(clamp_int(wcfg.crypto_mode, 0, 2));
  out.integrity_mode = static_cast<XferIntegrityMode>(clamp_int(wcfg.integrity_mode, 0, 2));
  out.conflict_policy = static_cast<XferConflictPolicy>(clamp_int(wcfg.conflict_policy, 0, 3));
  out.enable_lz4 = wcfg.enable_lz4; out.enable_resume = wcfg.enable_resume;
  out.enable_bbr = false; out.enable_async_finalize = wcfg.enable_async_finalize;
  if (out.crypto_mode == XFER_CRYPTO_NONE && out.integrity_mode == XFER_INTEGRITY_AEAD_ONLY) { out.integrity_mode = XFER_INTEGRITY_FULL_XXH3; }
  if (out.integrity_mode == XFER_INTEGRITY_FAST_TCP_ONLY && (out.crypto_mode != XFER_CRYPTO_NONE || out.enable_lz4)) {
    out.integrity_mode = (out.crypto_mode == XFER_CRYPTO_NONE) ? XFER_INTEGRITY_FULL_XXH3 : XFER_INTEGRITY_AEAD_ONLY;
  }
}
bool is_valid_fingerprint_hex(const std::string &fp) {
  if (fp.size() != 64u) { return false; }
  for (char c : fp) { if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) { return false; } }
  return true;
}
bool trusted_ini_contains(const std::string &ini, const std::string &fp) {
  if (!is_valid_fingerprint_hex(fp)) { return false; }
  std::istringstream is(ini); std::string line;
  while (std::getline(is, line)) {
    line = trim_ws(line); std::size_t eq = line.find('=');
    if (eq == 64u && line.compare(0u, 64u, fp) == 0) { return true; }
  }
  return false;
}
std::string trusted_ini_insert(const std::string &ini, const std::string &fp, const std::string &label) {
  if (!is_valid_fingerprint_hex(fp) || trusted_ini_contains(ini, fp)) { return ini; }
  std::string out = ini.empty() ? "[devices]\n" : (ini.back() == '\n' ? ini : ini + "\n");
  std::string cl = sanitize_single_line(label, 64u);
  return out + fp + "=" + (cl.empty() ? "Trusted peer" : cl) + "\n";
}
std::string derive_vault_output_path(const std::string &src, bool is_encrypt) {
  if (src.empty()) { return {}; }
  if (is_encrypt) { return src + ".xferenc"; }
  const std::string ext = ".xferenc";
  return (src.size() > ext.size() && src.compare(src.size() - ext.size(), ext.size(), ext) == 0)
           ? src.substr(0u, src.size() - ext.size()) : (src + ".dec");
}
bool build_qr_bgra(const std::string &uri, int target_px, QrImageBgra &out) {
  out.size = 0; out.pixels.clear();
  if (uri.empty() || target_px < 32 || target_px > 2048) { return false; }
  std::uint8_t qr[qrcodegen_BUFFER_LEN_MAX], tmp[qrcodegen_BUFFER_LEN_MAX];
  if (!qrcodegen_encodeText(uri.c_str(), tmp, qr, qrcodegen_Ecc_LOW, qrcodegen_VERSION_MIN, qrcodegen_VERSION_MAX, qrcodegen_Mask_AUTO, true)) { return false; }
  int qsz = qrcodegen_getSize(qr); if (qsz <= 0) { return false; }
  const int quiet = 2, total = qsz + quiet * 2, scale = std::max(1, target_px / total), img_sz = total * scale;
  out.size = img_sz; out.pixels.assign(static_cast<std::size_t>(img_sz) * static_cast<std::size_t>(img_sz) * 4u, 255u);
  for (int y = 0; y < qsz; ++y) {
    for (int x = 0; x < qsz; ++x) {
      if (!qrcodegen_getModule(qr, x, y)) { continue; }
      for (int dy = 0; dy < scale; ++dy) {
        int py = (y + quiet) * scale + dy;
        for (int dx = 0; dx < scale; ++dx) {
          int px = (x + quiet) * scale + dx;
          std::size_t idx = (static_cast<std::size_t>(py) * static_cast<std::size_t>(img_sz) + static_cast<std::size_t>(px)) * 4u;
          out.pixels[idx] = 0u; out.pixels[idx + 1u] = 0u; out.pixels[idx + 2u] = 0u; out.pixels[idx + 3u] = 255u;
        }
      }
    }
  }
  return true;
}
#if defined(_WIN32)
std::wstring utf8_to_wide(const std::string &u8) {
  if (u8.empty()) { return {}; }
  int n = MultiByteToWideChar(CP_UTF8, 0, u8.data(), static_cast<int>(u8.size()), nullptr, 0);
  if (n <= 0) { return {}; }
  std::wstring w(static_cast<std::size_t>(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, u8.data(), static_cast<int>(u8.size()), w.data(), n); return w;
}
std::string wide_to_utf8(const std::wstring &w) {
  if (w.empty()) { return {}; }
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
  if (n <= 0) { return {}; }
  std::string u8(static_cast<std::size_t>(n), '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), u8.data(), n, nullptr, nullptr); return u8;
}
std::string get_local_appdata_xfer_dir() {
  PWSTR p = nullptr; std::string out = ".";
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p)) && p) { out = wide_to_utf8(p) + "\\XFER"; CoTaskMemFree(p); }
  return out;
}
std::string get_default_downloads_xfer_dir() {
  PWSTR p = nullptr; std::string out = ".\\XFER";
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Downloads, 0, nullptr, &p)) && p) { out = wide_to_utf8(p) + "\\XFER"; CoTaskMemFree(p); }
  return out;
}
std::string get_windows_hostname() {
  wchar_t buf[128] = {}; DWORD len = 128u;
  return (GetComputerNameExW(ComputerNameDnsHostname, buf, &len) && len > 0u) ? wide_to_utf8(std::wstring(buf, len)) : "Windows-Device";
}
#endif
} // namespace xfer_win
