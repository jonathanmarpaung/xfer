#include "xfer_session_host.h"
#include <cstdio>
#include <cstring>
namespace xfer_win {
SessionHost::SessionHost(IXferUiSink *sink) : m_sink(sink) {}
SessionHost::~SessionHost() { shutdown(); }
bool SessionHost::is_active() const noexcept { return m_active.load(std::memory_order_acquire); }
bool SessionHost::is_receiving() const noexcept { return m_receiving.load(std::memory_order_acquire); }

void SessionHost::on_native_event(const XferEvent *ev, void *ud) {
  auto *self = static_cast<SessionHost *>(ud); if (!self || !ev || !self->m_sink) { return; }
  UiEvent ue; ue.type = ev->type; ue.state = ev->state; ue.status = ev->status;
  ue.file_id = ev->file_id; ue.path_utf8 = ev->path_utf8; ue.sas_code = ev->sas_code;
  if (ev->type == XFER_EVT_AUTH_SAS_READY) {
    std::lock_guard<std::mutex> lk(self->m_mtx);
    if (self->m_session) {
      std::uint8_t pk[XFER_PUBKEY_BYTES]; bool valid = false;
      if (xferSessionGetPeerPubkey(self->m_session, pk, &valid) == XFER_OK && valid) {
        char fp[65] = {}; if (xferPubkeyFingerprint(fp, pk) == XFER_OK) { ue.peer_fp_hex = fp; }
      }
    }
  }
  self->m_sink->on_xfer_event(std::move(ue));
}

std::string SessionHost::start_send(const WinConfig &wcfg, const std::string &target,
                                    const std::vector<std::string> &paths, const SecureString *at_rest_pass) {
  if (is_active()) { return "A transfer is already active."; }
  if (paths.empty()) { return "Add at least one file or folder first."; }
  if (target.empty()) { return "Enter a receiver address or paste a pairing URI."; }
  XferConfig cfg{}; apply_common_xfer_config(wcfg, cfg);
  cfg.role = XFER_ROLE_SENDER; cfg.event_cb = &SessionHost::on_native_event; cfg.event_user_data = this;
  XferUriInfo ui{}; std::string host; const std::string up = "xfer://v1?";
  if (target.size() >= up.size() && target.compare(0u, up.size(), up) == 0) {
    if (xferUriDecode(&ui, target.c_str()) != XFER_OK) { return "Invalid xfer:// pairing URI."; }
    cfg.host = ui.host; cfg.port = ui.port; cfg.pairing_mode = XFER_PAIR_QR;
    cfg.expected_peer_pubkey = ui.pubkey; cfg.qr_psk = ui.qr_psk;
  } else {
    std::uint16_t port = cfg.port;
    if (!parse_host_port(target, host, port)) { return "Invalid host or port (use IP:47911)."; }
    cfg.host = host.c_str(); cfg.port = port; cfg.pairing_mode = XFER_PAIR_SAS;
  }
  if (cfg.crypto_mode == XFER_CRYPTO_AT_REST) {
    if (!at_rest_pass || at_rest_pass->value.empty()) { return "Passphrase required for At-Rest encryption."; }
    cfg.at_rest_passphrase = reinterpret_cast<const std::uint8_t *>(at_rest_pass->value.data());
    cfg.at_rest_passphrase_len = at_rest_pass->value.size();
  }
  std::vector<const char *> cpaths; cpaths.reserve(paths.size());
  for (const auto &p : paths) { cpaths.push_back(p.c_str()); }
  cfg.source_paths = cpaths.data(); cfg.source_count = cpaths.size();
  XferSession *sess = nullptr; XferStatus rc = xferSessionCreate(&sess, &cfg);
  if (rc != XFER_OK) { return std::string("Cannot create session: ") + xferStatusHint(rc); }
  { std::lock_guard<std::mutex> lk(m_mtx); m_session = sess; }
  m_receiving.store(false, std::memory_order_release); m_active.store(true, std::memory_order_release);
  rc = xferSessionStart(sess);
  if (rc != XFER_OK) { finish_and_destroy_session(); return std::string("Cannot start session: ") + xferStatusHint(rc); }
  return {};
}

std::string SessionHost::start_receive(const WinConfig &wcfg, ReceiveInfo &out_info) {
  out_info = ReceiveInfo{};
  if (is_active()) { return "A session is already active."; }
  if (wcfg.recv_dir.empty()) { return "Destination folder is not set."; }
  XferConfig cfg{}; apply_common_xfer_config(wcfg, cfg);
  cfg.role = XFER_ROLE_RECEIVER; cfg.dest_dir = wcfg.recv_dir.c_str();
  cfg.event_cb = &SessionHost::on_native_event; cfg.event_user_data = this;
  XferSession *sess = nullptr; XferStatus rc = xferSessionCreate(&sess, &cfg);
  if (rc != XFER_OK) { return std::string("Cannot create receiver: ") + xferStatusHint(rc); }
  { std::lock_guard<std::mutex> lk(m_mtx); m_session = sess; }
  m_receiving.store(true, std::memory_order_release); m_active.store(true, std::memory_order_release);
  rc = xferSessionStart(sess);
  if (rc != XFER_OK) { finish_and_destroy_session(); return std::string("Cannot start receiver: ") + xferStatusHint(rc); }
  std::uint16_t bp = 0u; (void)xferSessionGetBoundPort(sess, &bp); if (bp == 0u) { bp = cfg.port; }
  XferNetAddr addrs[8]{}; std::size_t ac = 0u; std::string ip = "127.0.0.1";
  if (xferNetGetLocalAddrs(addrs, 8u, &ac) == XFER_OK && ac > 0u) { ip = addrs[0].ip_str; }
  char abuf[96]; std::snprintf(abuf, sizeof(abuf), "%s:%u", ip.c_str(), static_cast<unsigned>(bp));
  out_info.listen_addr = abuf;
  std::uint8_t pk[XFER_PUBKEY_BYTES]{}, psk[XFER_QR_PSK_BYTES]{};
  if (xferSessionGetLocalPairingInfo(sess, pk, psk) == XFER_OK) {
    char uri[513] = {};
    if (xferUriEncode(uri, sizeof(uri), nullptr, ip.c_str(), bp, pk, psk, wcfg.device_name.c_str()) == XFER_OK) {
      out_info.pairing_uri = uri; (void)build_qr_bgra(out_info.pairing_uri, 220, out_info.qr);
    }
    xferSecureZero(psk, sizeof(psk));
  }
  { std::lock_guard<std::mutex> lk(m_mtx); if (m_discovery) { (void)xferDiscoverySetAnnounce(m_discovery, true, bp, wcfg.device_name.c_str()); } }
  return {};
}

void SessionHost::confirm_auth(bool a) { std::lock_guard<std::mutex> lk(m_mtx); if (m_session) { (void)xferSessionConfirmAuth(m_session, a); } }
void SessionHost::resolve_conflict(std::uint32_t f, XferConflictPolicy d) { std::lock_guard<std::mutex> lk(m_mtx); if (m_session) { (void)xferSessionResolveConflict(m_session, f, d); } }
void SessionHost::pause() { std::lock_guard<std::mutex> lk(m_mtx); if (m_session) { (void)xferSessionPause(m_session); } }
void SessionHost::resume() { std::lock_guard<std::mutex> lk(m_mtx); if (m_session) { (void)xferSessionResume(m_session); } }
void SessionHost::cancel(bool kp) { std::lock_guard<std::mutex> lk(m_mtx); if (m_session) { (void)xferSessionCancel(m_session, kp); } }
bool SessionHost::get_stats(XferStats &o) { std::lock_guard<std::mutex> lk(m_mtx); return m_session && (xferSessionGetStats(m_session, &o) == XFER_OK); }
std::string SessionHost::drain_logs() {
  std::lock_guard<std::mutex> lk(m_mtx);
  if (!m_session) { return {}; }
  std::string out;
  XferLogEntry e{};
  for (int i = 0; i < 32 && xferSessionPopLog(m_session, &e) == XFER_OK; ++i) {
    char line[320];
    const char *st = xferStatusString(static_cast<XferStatus>(e.status_code));
    std::snprintf(line, sizeof(line), "[L%u/M%u] %s (%s = %d)\n",
                  static_cast<unsigned>(e.level), static_cast<unsigned>(e.module_id),
                  e.msg, st, static_cast<int>(e.status_code));
    out += line;
  }
  return out;
}

void SessionHost::finish_and_destroy_session() {
  XferSession *sess = nullptr;
  { std::lock_guard<std::mutex> lk(m_mtx); sess = m_session; m_session = nullptr;
    if (m_discovery && m_receiving.load(std::memory_order_acquire)) { (void)xferDiscoverySetAnnounce(m_discovery, false, 0u, ""); }
  }
  if (sess) { xferSessionDestroy(sess); }
  m_active.store(false, std::memory_order_release); m_receiving.store(false, std::memory_order_release);
}
void SessionHost::start_discovery(const std::string &nm) {
  std::lock_guard<std::mutex> lk(m_mtx); if (m_discovery) { return; }
  XferDiscoveryConfig dc{}; xferDiscoveryConfigInit(&dc); dc.udp_port = kDefaultUdpPort; dc.device_name = nm.c_str();
  XferDiscovery *d = nullptr;
  if (xferDiscoveryCreate(&d, &dc) == XFER_OK) { if (xferDiscoveryStart(d) == XFER_OK) { m_discovery = d; } else { xferDiscoveryDestroy(d); } }
}
void SessionHost::probe_discovery() { std::lock_guard<std::mutex> lk(m_mtx); if (m_discovery) { (void)xferDiscoveryProbeNow(m_discovery); } }
std::vector<XferPeerInfo> SessionHost::snapshot_peers() {
  std::vector<XferPeerInfo> out; std::lock_guard<std::mutex> lk(m_mtx); if (!m_discovery) { return out; }
  XferPeerInfo buf[64]{}; std::size_t cnt = 0u; std::uint64_t dr = 0u;
  if (xferDiscoverySnapshot(m_discovery, buf, 64u, &cnt, &dr) == XFER_OK) { out.assign(buf, buf + cnt); }
  return out;
}
void SessionHost::shutdown() {
  cancel(true); finish_and_destroy_session();
  XferDiscovery *d = nullptr; { std::lock_guard<std::mutex> lk(m_mtx); d = m_discovery; m_discovery = nullptr; }
  if (d) { xferDiscoveryDestroy(d); }
}
} // namespace xfer_win
