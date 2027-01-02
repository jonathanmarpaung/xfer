#include "pch.h"
#include "MainWindow.xaml.h"
#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif
using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Imaging;
using namespace Windows::ApplicationModel::DataTransfer;
using namespace Windows::Storage;
using namespace Windows::Storage::Pickers;
using namespace Windows::Storage::Streams;

namespace winrt::XferWindows::implementation {
namespace {
    hstring to_hstr(const std::string &u8) { return hstring(xfer_win::utf8_to_wide(u8)); }
    std::string to_u8(hstring const &hs) { return xfer_win::wide_to_utf8(std::wstring(hs.c_str(), hs.size())); }
    std::string read_text_file(const std::string &path) {
        std::ifstream f(std::filesystem::path(xfer_win::utf8_to_wide(path)), std::ios::binary);
        if (!f) return {}; std::ostringstream ss; ss << f.rdbuf(); return ss.str();
    }
    void write_text_file(const std::string &path, const std::string &content) {
        std::filesystem::path p(xfer_win::utf8_to_wide(path)); std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
        std::ofstream f(p, std::ios::binary | std::ios::trunc);
        if (f) f.write(content.data(), static_cast<std::streamsize>(content.size()));
    }
}

MainWindow::MainWindow() : m_host(this) {
    InitializeComponent();
    if (auto native = this->try_as<::IWindowNative>()) { native->get_WindowHandle(&m_hwnd); }
    m_dispatcher = Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
    ExtendsContentIntoTitleBar(true); SetTitleBar(AppTitleBar());
    if (auto app_win = this->AppWindow()) {
        app_win.Resize({ 880, 700 }); app_win.Title(L"XFER");
    }
    m_config_dir = xfer_win::get_local_appdata_xfer_dir();
    load_config(); populate_settings_ui(); apply_theme(); refresh_queue_ui(); refresh_receive_ui(nullptr);
    NavView().SelectedItem(NavView().MenuItems().GetAt(0));
    m_host.start_discovery(m_cfg.device_name); start_timers();
    Closed([this](IInspectable const&, WindowEventArgs const&) {
        m_closing.store(true, std::memory_order_release); m_vault_cancel = 1;
        force_close_active_modal(); stop_timers(); m_host.shutdown();
        if (m_vault_thread.joinable()) m_vault_thread.join();
        save_config();
    });
}
MainWindow::~MainWindow() {
    m_closing.store(true, std::memory_order_release); m_vault_cancel = 1; m_host.shutdown();
    if (m_vault_thread.joinable()) m_vault_thread.join();
}
void MainWindow::load_config() {
    m_cfg = xfer_win::parse_config_ini(read_text_file(m_config_dir + "\\config.ini"),
        xfer_win::default_config(xfer_win::get_windows_hostname(), xfer_win::get_default_downloads_xfer_dir()));
}
void MainWindow::save_config() { write_text_file(m_config_dir + "\\config.ini", xfer_win::serialize_config_ini(m_cfg)); }
bool MainWindow::is_trusted(const std::string &fp) { return xfer_win::trusted_ini_contains(read_text_file(m_config_dir + "\\trusted.ini"), fp); }
void MainWindow::save_trusted(const std::string &fp, const std::string &lbl) {
    std::string p = m_config_dir + "\\trusted.ini";
    write_text_file(p, xfer_win::trusted_ini_insert(read_text_file(p), fp, lbl));
}
void MainWindow::populate_settings_ui() {
    m_loading_settings = true;
    SetDeviceName().Text(to_hstr(m_cfg.device_name)); SetTheme().SelectedIndex(m_cfg.theme);
    SetTcpPort().Value(static_cast<double>(m_cfg.tcp_port)); SetCrypto().SelectedIndex(m_cfg.crypto_mode);
    SetIntegrity().SelectedIndex(m_cfg.integrity_mode); SetConflict().SelectedIndex(m_cfg.conflict_policy);
    SetPoolMib().SelectedIndex(m_cfg.pool_mib <= 32 ? 0 : (m_cfg.pool_mib <= 64 ? 1 : (m_cfg.pool_mib <= 128 ? 2 : 3)));
    SetChannels().Value(static_cast<double>(m_cfg.max_channels));
    SetLz4().IsOn(m_cfg.enable_lz4); SetResume().IsOn(m_cfg.enable_resume); SetAsyncFin().IsOn(m_cfg.enable_async_finalize);
    uint32_t mj = 0u, mn = 0u, pt = 0u; xferVersionGet(&mj, &mn, &pt);
    char ver[96]; std::snprintf(ver, sizeof(ver), "XFER %u.%u.%u · Protocol %u.%u · MIT License", mj, mn, pt, XFER_PROTO_MAJOR, XFER_PROTO_MINOR);
    AboutVersionText().Text(to_hstr(ver)); m_loading_settings = false;
}
void MainWindow::apply_theme() {
    RootGrid().RequestedTheme(m_cfg.theme == 1 ? ElementTheme::Light : (m_cfg.theme == 2 ? ElementTheme::Dark : ElementTheme::Default));
}
void MainWindow::show_toast(const std::string &msg, InfoBarSeverity sev) {
    ToastBar().Title(L""); ToastBar().ActionButton(nullptr);
    ToastBar().Severity(sev); ToastBar().Message(to_hstr(msg)); ToastBar().IsOpen(true);
}
void MainWindow::show_error_toast(const std::string &summary, const std::string &details) {
    ToastBar().Severity(InfoBarSeverity::Error); ToastBar().Title(L"Transfer Failed"); ToastBar().Message(to_hstr(summary));
    Button btn; btn.Content(box_value(L"Copy Log"));
    auto weak = get_weak();
    btn.Click([weak, details](IInspectable const&, RoutedEventArgs const&) {
        DataPackage dp; dp.SetText(to_hstr(details)); Clipboard::SetContent(dp);
        if (auto self = weak.get()) {
            self->show_toast("Error log copied to clipboard (also saved to %LOCALAPPDATA%\\XFER\\last_error.log).", InfoBarSeverity::Informational);
        }
    });
    ToastBar().ActionButton(btn); ToastBar().IsOpen(true);
}
void MainWindow::start_timers() {
    if (!m_dispatcher) return;
    m_poll_timer = m_dispatcher.CreateTimer(); m_poll_timer.Interval(std::chrono::milliseconds(500));
    m_poll_timer.Tick([this](IInspectable const&, IInspectable const&) {
        if (m_closing.load(std::memory_order_acquire) || !m_host.is_active()) return;
        ::XferStats s{};
        if (m_host.get_stats(s)) {
            if (s.state == XFER_STATE_TRANSFERRING) m_speeds.push(s.net_bps);
            if (TransferOverlay().Visibility() == Visibility::Visible) update_transfer_overlay(s);
        }
    });
    m_poll_timer.Start();
    m_disc_timer = m_dispatcher.CreateTimer(); m_disc_timer.Interval(std::chrono::milliseconds(1500));
    m_disc_timer.Tick([this](IInspectable const&, IInspectable const&) { if (!m_closing.load(std::memory_order_acquire)) refresh_peers_ui(); });
    m_disc_timer.Start();
}
void MainWindow::stop_timers() {
    if (m_poll_timer) { m_poll_timer.Stop(); m_poll_timer = nullptr; }
    if (m_disc_timer) { m_disc_timer.Stop(); m_disc_timer = nullptr; }
}
void MainWindow::NavView_SelectionChanged(NavigationView const&, NavigationViewSelectionChangedEventArgs const& args) {
    SendView().Visibility(Visibility::Collapsed); ReceiveView().Visibility(Visibility::Collapsed);
    VaultView().Visibility(Visibility::Collapsed); SettingsView().Visibility(Visibility::Collapsed);
    if (args.IsSettingsSelected()) { SettingsView().Visibility(Visibility::Visible); return; }
    auto item = args.SelectedItemContainer(); if (!item) return;
    auto tag = unbox_value_or<hstring>(item.Tag(), L"send");
    if (tag == L"receive") ReceiveView().Visibility(Visibility::Visible);
    else if (tag == L"vault") VaultView().Visibility(Visibility::Visible);
    else SendView().Visibility(Visibility::Visible);
}
void MainWindow::add_queue_path(const std::string &path) {
    if (path.empty()) return;
    for (const auto &ex : m_queue) if (ex == path) return;
    if (m_queue.size() >= xfer_win::kMaxQueueItems) { show_toast("Maximum 64 top-level items per transfer.", InfoBarSeverity::Warning); return; }
    m_queue.push_back(path);
}
void MainWindow::refresh_queue_ui() {
    auto panel = QueueListPanel(); panel.Children().Clear();
    if (m_queue.empty()) {
        QueueEmptyHint().Visibility(Visibility::Visible); QueueSummaryText().Text(L"No files queued");
        ClearQueueBtn().IsEnabled(false); SendNowBtn().IsEnabled(false); return;
    }
    QueueEmptyHint().Visibility(Visibility::Collapsed); std::uint64_t total_bytes = 0u;
    for (std::size_t i = 0u; i < m_queue.size(); ++i) {
        std::filesystem::path fp(xfer_win::utf8_to_wide(m_queue[i])); std::error_code ec;
        bool is_dir = std::filesystem::is_directory(fp, ec); std::string sub = is_dir ? "Folder" : "File";
        if (!is_dir) { auto sz = std::filesystem::file_size(fp, ec); if (!ec) { total_bytes += sz; sub = xfer_win::format_bytes(sz); } }
        Grid row; ColumnDefinition c0, c1, c2;
        c0.Width(GridLengthHelper::Auto()); c1.Width(GridLengthHelper::FromValueAndType(1.0, GridUnitType::Star)); c2.Width(GridLengthHelper::Auto());
        row.ColumnDefinitions().Append(c0); row.ColumnDefinitions().Append(c1); row.ColumnDefinitions().Append(c2); row.Padding({ 8, 6, 8, 6 });
        FontIcon icon; icon.Glyph(is_dir ? L"\uE8B7" : L"\uE7C3"); icon.FontSize(16); icon.VerticalAlignment(VerticalAlignment::Center); icon.Margin({ 0, 0, 12, 0 }); Grid::SetColumn(icon, 0);
        StackPanel tsp; tsp.VerticalAlignment(VerticalAlignment::Center);
        TextBlock title; title.Text(to_hstr(xfer_win::wide_to_utf8(fp.filename().wstring()))); title.TextTrimming(TextTrimming::CharacterEllipsis);
        TextBlock subtitle; subtitle.Text(to_hstr(sub)); subtitle.FontSize(12); subtitle.Opacity(0.7);
        tsp.Children().Append(title); tsp.Children().Append(subtitle); Grid::SetColumn(tsp, 1);
        Button rm; FontIcon ri; ri.Glyph(L"\uE711"); ri.FontSize(12); rm.Content(ri); rm.VerticalAlignment(VerticalAlignment::Center);
        rm.Click([this, i](IInspectable const&, RoutedEventArgs const&) {
            if (i < m_queue.size()) { m_queue.erase(m_queue.begin() + static_cast<std::ptrdiff_t>(i)); refresh_queue_ui(); }
        });
        Grid::SetColumn(rm, 2);
        row.Children().Append(icon); row.Children().Append(tsp); row.Children().Append(rm); panel.Children().Append(row);
    }
    char sum[128]; std::snprintf(sum, sizeof(sum), "%zu item(s) queued (%s + folders)", m_queue.size(), xfer_win::format_bytes(total_bytes).c_str());
    QueueSummaryText().Text(to_hstr(sum)); ClearQueueBtn().IsEnabled(true); SendNowBtn().IsEnabled(true);
}
fire_and_forget MainWindow::AddFiles_Click(IInspectable const&, RoutedEventArgs const&) {
    auto lt = get_strong(); FileOpenPicker picker; picker.as<::IInitializeWithWindow>()->Initialize(m_hwnd); picker.FileTypeFilter().Append(L"*");
    for (auto const &f : co_await picker.PickMultipleFilesAsync()) if (f) add_queue_path(to_u8(f.Path()));
    refresh_queue_ui();
}
fire_and_forget MainWindow::AddFolder_Click(IInspectable const&, RoutedEventArgs const&) {
    auto lt = get_strong(); FolderPicker picker; picker.as<::IInitializeWithWindow>()->Initialize(m_hwnd); picker.FileTypeFilter().Append(L"*");
    if (auto folder = co_await picker.PickSingleFolderAsync()) { add_queue_path(to_u8(folder.Path())); refresh_queue_ui(); }
}
void MainWindow::ClearQueue_Click(IInspectable const&, RoutedEventArgs const&) { m_queue.clear(); refresh_queue_ui(); }
void MainWindow::SendView_DragOver(IInspectable const&, DragEventArgs const& e) {
    if (e.DataView().Contains(StandardDataFormats::StorageItems())) e.AcceptedOperation(DataPackageOperation::Copy);
}
fire_and_forget MainWindow::SendView_Drop(IInspectable const&, DragEventArgs const& e) {
    auto lt = get_strong(); if (!e.DataView().Contains(StandardDataFormats::StorageItems())) co_return;
    auto def = e.GetDeferral();
    for (auto const &it : co_await e.DataView().GetStorageItemsAsync()) if (it) add_queue_path(to_u8(it.Path()));
    refresh_queue_ui(); def.Complete();
}
void MainWindow::refresh_peers_ui() {
    auto peers = m_host.snapshot_peers(); auto panel = PeersListPanel(); panel.Children().Clear();
    if (peers.empty()) { PeersEmptyHint().Visibility(Visibility::Visible); return; }
    PeersEmptyHint().Visibility(Visibility::Collapsed);
    for (const auto &p : peers) {
        char addr[80], sub[128];
        std::snprintf(addr, sizeof(addr), "%s:%u", p.ip_str, static_cast<unsigned>(p.tcp_port));
        std::snprintf(sub, sizeof(sub), "%s — %s", xfer_win::os_kind_name(p.os_kind), addr);
        std::string as(addr);
        Button btn; btn.HorizontalAlignment(HorizontalAlignment::Stretch); btn.HorizontalContentAlignment(HorizontalAlignment::Left); btn.Padding({ 12, 8, 12, 8 });
        StackPanel sp; sp.Orientation(Orientation::Horizontal); sp.Spacing(12);
        FontIcon ic; ic.Glyph(to_hstr(xfer_win::os_kind_glyph(p.os_kind))); ic.FontSize(16); ic.VerticalAlignment(VerticalAlignment::Center);
        StackPanel tx;
        TextBlock nm; nm.Text(to_hstr(p.device_name[0] ? p.device_name : "XFER Device"));
        TextBlock sb; sb.Text(to_hstr(sub)); sb.FontSize(12); sb.Opacity(0.7);
        tx.Children().Append(nm); tx.Children().Append(sb); sp.Children().Append(ic); sp.Children().Append(tx);
        btn.Content(sp); btn.Click([this, as](IInspectable const&, RoutedEventArgs const&) { TargetTextBox().Text(to_hstr(as)); });
        panel.Children().Append(btn);
    }
}
void MainWindow::RefreshPeers_Click(IInspectable const&, RoutedEventArgs const&) { m_host.probe_discovery(); }
void MainWindow::SendNow_Click(IInspectable const&, RoutedEventArgs const&) {
    if (m_cfg.crypto_mode == static_cast<int>(XFER_CRYPTO_AT_REST)) { ModalRequest r; r.kind = ModalKind::AtRestPass; enqueue_modal(std::move(r)); return; }
    begin_send_with_pass(nullptr);
}
void MainWindow::begin_send_with_pass(const xfer_win::SecureString *pass) {
    m_speeds.clear(); m_is_paused = false;
    std::string err = m_host.start_send(m_cfg, to_u8(TargetTextBox().Text()), m_queue, pass);
    if (!err.empty()) { show_toast(err, InfoBarSeverity::Error); return; }
    XferTitleText().Text(L"Connecting..."); TransferOverlay().Visibility(Visibility::Visible);
}
void MainWindow::refresh_receive_ui(const xfer_win::ReceiveInfo *info) {
    RecvDestText().Text(to_hstr(m_cfg.recv_dir));
    bool listening = (m_host.is_active() && m_host.is_receiving());
    if (listening && info) {
        RecvStatusTitle().Text(L"Receiving"); RecvStatusSubtitle().Text(to_hstr("Listening on " + info->listen_addr));
        RecvToggleBtn().Content(box_value(L"Stop Receiving")); m_pairing_uri = info->pairing_uri; RecvUriText().Text(to_hstr(m_pairing_uri));
        if (info->qr.size > 0 && !info->qr.pixels.empty()) {
            WriteableBitmap bmp(info->qr.size, info->qr.size); auto buf = bmp.PixelBuffer();
            std::memcpy(buf.data(), info->qr.pixels.data(), std::min<std::size_t>(buf.Length(), info->qr.pixels.size()));
            bmp.Invalidate(); RecvQrImage().Source(bmp); RecvQrCard().Visibility(Visibility::Visible);
        }
    } else if (!listening) {
        RecvStatusTitle().Text(L"Standby"); RecvStatusSubtitle().Text(L"Start receiving to announce this device on the local network.");
        RecvToggleBtn().Content(box_value(L"Start Receiving")); RecvQrCard().Visibility(Visibility::Collapsed); m_pairing_uri.clear();
    }
}
void MainWindow::RecvToggle_Click(IInspectable const&, RoutedEventArgs const&) {
    if (m_host.is_active() && m_host.is_receiving()) { m_host.cancel(false); return; }
    std::error_code ec; std::filesystem::create_directories(std::filesystem::path(xfer_win::utf8_to_wide(m_cfg.recv_dir)), ec);
    m_speeds.clear(); m_is_paused = false; xfer_win::ReceiveInfo info;
    std::string err = m_host.start_receive(m_cfg, info);
    if (!err.empty()) { show_toast(err, InfoBarSeverity::Error); return; }
    refresh_receive_ui(&info);
}
fire_and_forget MainWindow::ChangeRecvDir_Click(IInspectable const&, RoutedEventArgs const&) {
    auto lt = get_strong(); FolderPicker picker; picker.as<::IInitializeWithWindow>()->Initialize(m_hwnd); picker.FileTypeFilter().Append(L"*");
    if (auto folder = co_await picker.PickSingleFolderAsync()) { m_cfg.recv_dir = to_u8(folder.Path()); save_config(); RecvDestText().Text(to_hstr(m_cfg.recv_dir)); }
}
void MainWindow::CopyUri_Click(IInspectable const&, RoutedEventArgs const&) {
    if (m_pairing_uri.empty()) return;
    DataPackage dp; dp.SetText(to_hstr(m_pairing_uri)); Clipboard::SetContent(dp);
    show_toast("Pairing URI copied to clipboard.", InfoBarSeverity::Success);
}
void MainWindow::VaultMode_SelectionChanged(IInspectable const&, SelectionChangedEventArgs const&) {
    if (!VaultConfirmBox() || !VaultRunBtn()) return;
    m_vault_encrypt = (VaultModeRadio().SelectedIndex() == 0);
    VaultConfirmBox().Visibility(m_vault_encrypt ? Visibility::Visible : Visibility::Collapsed);
    VaultRunBtn().Content(box_value(m_vault_encrypt ? L"Encrypt File" : L"Decrypt File"));
    if (!m_vault_src.empty()) { m_vault_dst = xfer_win::derive_vault_output_path(m_vault_src, m_vault_encrypt); VaultDstText().Text(to_hstr(m_vault_dst)); }
}
fire_and_forget MainWindow::VaultBrowse_Click(IInspectable const&, RoutedEventArgs const&) {
    auto lt = get_strong(); FileOpenPicker picker; picker.as<::IInitializeWithWindow>()->Initialize(m_hwnd); picker.FileTypeFilter().Append(L"*");
    if (auto f = co_await picker.PickSingleFileAsync()) {
        m_vault_src = to_u8(f.Path()); m_vault_dst = xfer_win::derive_vault_output_path(m_vault_src, m_vault_encrypt);
        VaultSrcText().Text(to_hstr(m_vault_src)); VaultDstText().Text(to_hstr(m_vault_dst));
    }
}
void MainWindow::VaultRun_Click(IInspectable const&, RoutedEventArgs const&) {
    if (m_vault_running.load(std::memory_order_acquire)) return;
    if (m_vault_src.empty() || m_vault_dst.empty()) { show_toast("Select a source file first.", InfoBarSeverity::Warning); return; }
    auto p1 = std::make_shared<xfer_win::SecureString>(to_u8(VaultPassBox().Password()));
    xfer_win::SecureString p2(to_u8(VaultConfirmBox().Password()));
    VaultPassBox().Password(L""); VaultConfirmBox().Password(L"");
    if (p1->value.empty()) { show_toast("Enter a passphrase.", InfoBarSeverity::Warning); return; }
    if (m_vault_encrypt && p1->value != p2.value) { show_toast("Passphrases do not match.", InfoBarSeverity::Error); return; }
    p2.wipe();
    if (m_vault_thread.joinable()) m_vault_thread.join();
    m_vault_cancel = 0; m_vault_running.store(true, std::memory_order_release);
    VaultRunBtn().IsEnabled(false); VaultProgressBar().Visibility(Visibility::Visible); VaultStatusText().Text(L"Deriving key (Argon2id)...");
    std::string src = m_vault_src, dst = m_vault_dst;
    XferVaultMode mode = m_vault_encrypt ? XFER_VAULT_ENCRYPT : XFER_VAULT_DECRYPT; auto weak = get_weak();
    m_vault_thread = std::thread([this, weak, mode, src, dst, p1]() {
        XferVaultOpts opts{}; xferVaultOptsInit(&opts); opts.cancel_flag = &m_vault_cancel;
        XferStatus rc = xferVaultRun(mode, src.c_str(), dst.c_str(), reinterpret_cast<const uint8_t *>(p1->value.data()), p1->value.size(), &opts);
        p1->wipe(); m_vault_running.store(false, std::memory_order_release);
        if (!m_closing.load(std::memory_order_acquire) && m_dispatcher) {
            m_dispatcher.TryEnqueue([weak, rc, dst]() {
                if (auto self = weak.get()) {
                    self->VaultRunBtn().IsEnabled(true); self->VaultProgressBar().Visibility(Visibility::Collapsed);
                    if (rc == XFER_OK) { self->VaultStatusText().Text(to_hstr("Vault complete: " + dst)); self->show_toast("Vault operation completed.", InfoBarSeverity::Success); }
                    else { std::string msg = std::string("Vault failed: ") + xferStatusHint(rc); self->VaultStatusText().Text(to_hstr(msg)); self->show_toast(msg, InfoBarSeverity::Error); }
                }
            });
        }
    });
}
static void save_from_settings_controls(MainWindow *self, xfer_win::WinConfig &cfg) {
    static constexpr int kPools[4] = { 32, 64, 128, 256 };
    cfg.device_name = to_u8(self->SetDeviceName().Text()); cfg.theme = self->SetTheme().SelectedIndex();
    double pv = self->SetTcpPort().Value(); if (!std::isnan(pv)) cfg.tcp_port = static_cast<int>(pv);
    cfg.crypto_mode = self->SetCrypto().SelectedIndex(); cfg.integrity_mode = self->SetIntegrity().SelectedIndex();
    cfg.conflict_policy = self->SetConflict().SelectedIndex();
    int pi = self->SetPoolMib().SelectedIndex(); if (pi >= 0 && pi < 4) cfg.pool_mib = kPools[pi];
    double cv = self->SetChannels().Value(); if (!std::isnan(cv)) cfg.max_channels = static_cast<int>(cv);
    cfg.enable_lz4 = self->SetLz4().IsOn(); cfg.enable_resume = self->SetResume().IsOn(); cfg.enable_async_finalize = self->SetAsyncFin().IsOn();
}
void MainWindow::Settings_TextChanged(IInspectable const&, TextChangedEventArgs const&) { if (m_loading_settings) return; save_from_settings_controls(this, m_cfg); save_config(); }
void MainWindow::Settings_SelectionChanged(IInspectable const&, SelectionChangedEventArgs const&) { if (m_loading_settings) return; save_from_settings_controls(this, m_cfg); apply_theme(); save_config(); }
void MainWindow::Settings_Toggled(IInspectable const&, RoutedEventArgs const&) { if (m_loading_settings) return; save_from_settings_controls(this, m_cfg); save_config(); }
void MainWindow::Settings_NumberChanged(NumberBox const&, NumberBoxValueChangedEventArgs const&) { if (m_loading_settings) return; save_from_settings_controls(this, m_cfg); save_config(); }
void MainWindow::XferPause_Click(IInspectable const&, RoutedEventArgs const&) { if (m_is_paused) m_host.resume(); else m_host.pause(); }
void MainWindow::XferCancel_Click(IInspectable const&, RoutedEventArgs const&) { m_host.cancel(true); }

void MainWindow::on_xfer_event(xfer_win::UiEvent ev) {
    if (m_closing.load(std::memory_order_acquire) || !m_dispatcher) return;
    auto weak = get_weak();
    m_dispatcher.TryEnqueue([weak, ev = std::move(ev)]() {
        if (auto self = weak.get()) if (!self->m_closing.load(std::memory_order_acquire)) self->handle_event_ui(ev);
    });
}
void MainWindow::handle_event_ui(const xfer_win::UiEvent &ev) {
    switch (ev.type) {
        case XFER_EVT_AUTH_SAS_READY:
            if (!ev.peer_fp_hex.empty() && is_trusted(ev.peer_fp_hex)) {
                m_host.confirm_auth(true); show_toast("Trusted device verified automatically.", InfoBarSeverity::Success);
            } else { ModalRequest r; r.kind = ModalKind::Sas; r.sas_code = ev.sas_code; r.fp_hex = ev.peer_fp_hex; enqueue_modal(std::move(r)); }
            break;
        case XFER_EVT_CONFLICT_PROMPT: {
            ModalRequest r; r.kind = ModalKind::Conflict; r.file_id = ev.file_id; r.rel_path = ev.path_utf8; enqueue_modal(std::move(r)); break;
        }
        case XFER_EVT_STATE_CHANGED:
            m_is_paused = (ev.state == XFER_STATE_PAUSED);
            if (ev.state == XFER_STATE_MANIFEST_SYNC || ev.state == XFER_STATE_TRANSFERRING) TransferOverlay().Visibility(Visibility::Visible);
            break;
        case XFER_EVT_SESSION_ENDED: {
            ::XferStats fs{}; bool have = m_host.get_stats(fs);
            std::string logs = (ev.state != XFER_STATE_COMPLETED && ev.state != XFER_STATE_CANCELLED) ? m_host.drain_logs() : std::string{};
            bool was_recv = m_host.is_receiving();
            force_close_active_modal(); m_host.finish_and_destroy_session();
            m_is_paused = false; m_speeds.clear(); TransferOverlay().Visibility(Visibility::Collapsed); refresh_receive_ui(nullptr);
            if (ev.state == XFER_STATE_COMPLETED) {
                char msg[192]; std::snprintf(msg, sizeof(msg), "Transfer complete (%s, %u files).", xfer_win::format_bytes(have ? fs.disk_bytes_done : 0u).c_str(), have ? fs.files_done : 0u);
                show_toast(msg, InfoBarSeverity::Success);
            } else if (ev.state == XFER_STATE_CANCELLED) {
                show_toast("Transfer cancelled.", InfoBarSeverity::Informational);
            } else {
                char hdr[256];
                std::snprintf(hdr, sizeof(hdr), "%s (%d): %s", xferStatusString(ev.status), static_cast<int>(ev.status), xferStatusHint(ev.status));
                std::ostringstream rep;
                rep << "XFER Windows Error Report\nRole: " << (was_recv ? "receiver" : "sender")
                    << "\nStatus: " << xferStatusString(ev.status) << " (" << static_cast<int>(ev.status) << ")"
                    << "\nHint: " << xferStatusHint(ev.status)
                    << "\nCrypto mode: " << m_cfg.crypto_mode << ", Integrity: " << m_cfg.integrity_mode
                    << "\n--- Session Log ---\n" << (logs.empty() ? "(no internal log entries)\n" : logs);
                std::string details = rep.str();
                write_text_file(m_config_dir + "\\last_error.log", details);
                show_error_toast(hdr, details);
            }
            break;
        }
        default: break;
    }
}
void MainWindow::update_transfer_overlay(const ::XferStats &s) {
    XferTitleText().Text(to_hstr(xferStateString(s.state)));
    double bp = s.total_bytes ? (static_cast<double>(s.disk_bytes_done) * 100.0 / static_cast<double>(s.total_bytes)) : 0.0;
    double fp = s.total_files ? (static_cast<double>(s.files_done) * 100.0 / static_cast<double>(s.total_files)) : 0.0;
    XferBytesBar().Value(std::min(100.0, bp)); XferFilesBar().Value(std::min(100.0, fp));
    XferBytesLabel().Text(to_hstr(xfer_win::format_bytes(s.disk_bytes_done) + " / " + xfer_win::format_bytes(s.total_bytes)));
    XferSpeedLabel().Text(to_hstr(xfer_win::format_bytes(s.net_bps) + "/s"));
    XferFilesLabel().Text(to_hstr(std::to_string(s.files_done) + " / " + std::to_string(s.total_files) + " files"));
    XferEtaLabel().Text(to_hstr("ETA " + xfer_win::format_eta(s.eta_seconds)));
    char meta[96]; std::snprintf(meta, sizeof(meta), "%u channel(s) · %s", static_cast<unsigned>(s.active_channels), s.is_at_rest ? "At-Rest (.xferenc)" : (s.is_encrypted ? "Encrypted" : "Plaintext"));
    XferMetaLabel().Text(to_hstr(meta));
    XferPauseBtn().Content(box_value(s.state == XFER_STATE_PAUSED ? L"Resume" : L"Pause"));
    update_sparkline();
}
void MainWindow::update_sparkline() {
    PointCollection pts;
    if (m_speeds.count >= 2u) {
        constexpr float w = 380.0f, h = 68.0f; double mx = static_cast<double>(m_speeds.max_value());
        for (std::size_t i = 0u; i < m_speeds.count; ++i) {
            pts.Append({ (static_cast<float>(i) / static_cast<float>(m_speeds.count - 1u)) * w,
                         h - static_cast<float>(static_cast<double>(m_speeds.data[i]) / mx) * (h - 8.0f) - 4.0f });
        }
    }
    XferSparkline().Points(pts);
}
}
