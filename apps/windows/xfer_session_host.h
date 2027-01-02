#ifndef XFER_WIN_SESSION_HOST_H
#define XFER_WIN_SESSION_HOST_H
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>
#include "xfer_core_bridge.h"
namespace xfer_win {
struct UiEvent {
  XferEventType type = XFER_EVT_STATE_CHANGED; XferState state = XFER_STATE_IDLE; XferStatus status = XFER_OK;
  std::uint32_t file_id = 0u; std::string path_utf8, sas_code, peer_fp_hex;
};
struct ReceiveInfo { std::string listen_addr, pairing_uri; QrImageBgra qr; };
class IXferUiSink { public: virtual ~IXferUiSink() = default; virtual void on_xfer_event(UiEvent ev) = 0; };
class SessionHost {
public:
  explicit SessionHost(IXferUiSink *sink); ~SessionHost();
  SessionHost(const SessionHost &) = delete; SessionHost &operator=(const SessionHost &) = delete;
  bool is_active() const noexcept; bool is_receiving() const noexcept;
  std::string start_send(const WinConfig &wcfg, const std::string &target, const std::vector<std::string> &paths, const SecureString *at_rest_pass);
  std::string start_receive(const WinConfig &wcfg, ReceiveInfo &out_info);
  void confirm_auth(bool accepted); void resolve_conflict(std::uint32_t file_id, XferConflictPolicy decision);
  void pause(); void resume(); void cancel(bool keep_partial);
  bool get_stats(XferStats &out); std::string drain_logs(); void finish_and_destroy_session();
  void start_discovery(const std::string &device_name); void probe_discovery();
  std::vector<XferPeerInfo> snapshot_peers(); void shutdown();
private:
  static void on_native_event(const XferEvent *ev, void *ud);
  IXferUiSink *m_sink = nullptr; mutable std::mutex m_mtx;
  XferSession *m_session = nullptr; XferDiscovery *m_discovery = nullptr;
  std::atomic<bool> m_active{false}, m_receiving{false};
};
} // namespace xfer_win
#endif
