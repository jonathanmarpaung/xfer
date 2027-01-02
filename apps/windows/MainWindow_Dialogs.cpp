#include "pch.h"
#include "MainWindow.xaml.h"
using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;

namespace winrt::XferWindows::implementation {
void MainWindow::enqueue_modal(ModalRequest req) {
    m_modal_queue.push(std::move(req)); if (!m_modal_open) pump_modal_queue();
}
void MainWindow::force_close_active_modal() {
    while (!m_modal_queue.empty()) m_modal_queue.pop();
    if (m_active_dialog) { m_force_close_modal = true; m_active_dialog.Hide(); m_active_dialog = nullptr; }
}
fire_and_forget MainWindow::pump_modal_queue() {
    auto lt = get_strong(); if (m_modal_open) co_return; m_modal_open = true;
    while (!m_modal_queue.empty() && !m_closing.load(std::memory_order_acquire)) {
        ModalRequest req = std::move(m_modal_queue.front()); m_modal_queue.pop();
        auto xr = RootGrid().XamlRoot(); if (!xr) continue;
        ContentDialog dlg; dlg.XamlRoot(xr); dlg.DefaultButton(ContentDialogButton::Primary);
        m_force_close_modal = false; m_active_dialog = dlg;

        if (req.kind == ModalKind::Sas) {
            dlg.Title(box_value(L"Verify Pairing Code"));
            StackPanel sp; sp.Spacing(12);
            TextBlock desc; desc.Text(L"Confirm this 6-digit code matches on both screens."); desc.TextWrapping(TextWrapping::Wrap); sp.Children().Append(desc);
            TextBlock code; code.Text(hstring(xfer_win::utf8_to_wide(xfer_win::format_sas(req.sas_code))));
            code.FontSize(34); code.FontWeight(Microsoft::UI::Text::FontWeights::Bold()); code.HorizontalAlignment(HorizontalAlignment::Center); code.CharacterSpacing(180); sp.Children().Append(code);
            CheckBox trust_chk;
            if (!req.fp_hex.empty()) {
                TextBlock fpl; fpl.Text(hstring(xfer_win::utf8_to_wide("Key: " + req.fp_hex.substr(0u, 16u) + "...")));
                fpl.FontFamily(Media::FontFamily(L"Consolas")); fpl.FontSize(11); fpl.Opacity(0.7); fpl.HorizontalAlignment(HorizontalAlignment::Center); sp.Children().Append(fpl);
                trust_chk.Content(box_value(L"Remember this device fingerprint (TOFU)")); trust_chk.HorizontalAlignment(HorizontalAlignment::Center); sp.Children().Append(trust_chk);
            }
            dlg.Content(sp); dlg.PrimaryButtonText(L"Match & Continue"); dlg.SecondaryButtonText(L"Reject");
            dlg.Closing([this](ContentDialog const&, ContentDialogClosingEventArgs const& a) {
                if (!m_force_close_modal && a.Result() == ContentDialogResult::None) a.Cancel(true);
            });
            auto res = co_await dlg.ShowAsync(); m_active_dialog = nullptr;
            if (!m_force_close_modal) {
                bool acc = (res == ContentDialogResult::Primary);
                if (acc && !req.fp_hex.empty() && trust_chk.IsChecked() && trust_chk.IsChecked().Value()) save_trusted(req.fp_hex, "Verified peer");
                m_host.confirm_auth(acc);
            }
        } else if (req.kind == ModalKind::Conflict) {
            dlg.Title(box_value(L"File Already Exists"));
            TextBlock desc; std::string body = "\"" + (req.rel_path.empty() ? std::string("File") : req.rel_path) + "\" already exists in the destination folder.";
            desc.Text(hstring(xfer_win::utf8_to_wide(body))); desc.TextWrapping(TextWrapping::Wrap);
            dlg.Content(desc); dlg.PrimaryButtonText(L"Keep Both"); dlg.SecondaryButtonText(L"Overwrite"); dlg.CloseButtonText(L"Skip");
            auto res = co_await dlg.ShowAsync(); m_active_dialog = nullptr;
            if (!m_force_close_modal) {
                XferConflictPolicy pol = (res == ContentDialogResult::Primary) ? XFER_CONFLICT_AUTO_RENAME : ((res == ContentDialogResult::Secondary) ? XFER_CONFLICT_OVERWRITE : XFER_CONFLICT_SKIP);
                m_host.resolve_conflict(req.file_id, pol);
            }
        } else if (req.kind == ModalKind::AtRestPass) {
            dlg.Title(box_value(L"At-Rest Encryption Passphrase"));
            StackPanel sp; sp.Spacing(10);
            TextBlock desc; desc.Text(L"Files will be encrypted as .xferenc before leaving this device."); desc.TextWrapping(TextWrapping::Wrap);
            PasswordBox e1; e1.Header(box_value(L"Passphrase")); e1.PlaceholderText(L"Enter passphrase");
            PasswordBox e2; e2.Header(box_value(L"Confirm Passphrase")); e2.PlaceholderText(L"Re-enter passphrase");
            sp.Children().Append(desc); sp.Children().Append(e1); sp.Children().Append(e2);
            dlg.Content(sp); dlg.PrimaryButtonText(L"Encrypt & Send"); dlg.CloseButtonText(L"Cancel");
            auto res = co_await dlg.ShowAsync(); m_active_dialog = nullptr;
            if (!m_force_close_modal && res == ContentDialogResult::Primary) {
                xfer_win::SecureString p1(xfer_win::wide_to_utf8(std::wstring(e1.Password().c_str(), e1.Password().size())));
                xfer_win::SecureString p2(xfer_win::wide_to_utf8(std::wstring(e2.Password().c_str(), e2.Password().size())));
                e1.Password(L""); e2.Password(L"");
                if (p1.value.empty() || p1.value != p2.value) show_toast("Passphrases are empty or do not match.", InfoBarSeverity::Error);
                else begin_send_with_pass(&p1);
            } else { e1.Password(L""); e2.Password(L""); }
        }
    }
    m_modal_open = false; m_force_close_modal = false;
}
}
