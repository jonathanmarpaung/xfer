#pragma once
#include "MainWindow.g.h"
#include "xfer_core_bridge.h"
#include "xfer_session_host.h"
namespace winrt::XferWindows::implementation {
    struct MainWindow : MainWindowT<MainWindow>, xfer_win::IXferUiSink {
        MainWindow(); ~MainWindow();
        void on_xfer_event(xfer_win::UiEvent ev) override;
        void NavView_SelectionChanged(Microsoft::UI::Xaml::Controls::NavigationView const&, Microsoft::UI::Xaml::Controls::NavigationViewSelectionChangedEventArgs const&);
        winrt::fire_and_forget AddFiles_Click(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        winrt::fire_and_forget AddFolder_Click(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void ClearQueue_Click(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void SendView_DragOver(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::DragEventArgs const&);
        winrt::fire_and_forget SendView_Drop(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::DragEventArgs const&);
        void RefreshPeers_Click(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void SendNow_Click(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void RecvToggle_Click(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        winrt::fire_and_forget ChangeRecvDir_Click(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void CopyUri_Click(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void VaultMode_SelectionChanged(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const&);
        winrt::fire_and_forget VaultBrowse_Click(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void VaultRun_Click(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void Settings_TextChanged(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::Controls::TextChangedEventArgs const&);
        void Settings_SelectionChanged(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const&);
        void Settings_Toggled(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void Settings_NumberChanged(Microsoft::UI::Xaml::Controls::NumberBox const&, Microsoft::UI::Xaml::Controls::NumberBoxValueChangedEventArgs const&);
        void XferPause_Click(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void XferCancel_Click(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
    private:
        enum class ModalKind { Sas, Conflict, AtRestPass };
        struct ModalRequest { ModalKind kind = ModalKind::Sas; std::string sas_code, fp_hex, rel_path; std::uint32_t file_id = 0u; };
        void load_config(); void save_config(); void populate_settings_ui(); void apply_theme();
        bool is_trusted(const std::string &fp_hex); void save_trusted(const std::string &fp_hex, const std::string &label);
        void show_toast(const std::string &msg, Microsoft::UI::Xaml::Controls::InfoBarSeverity sev = Microsoft::UI::Xaml::Controls::InfoBarSeverity::Informational);
        void show_error_toast(const std::string &summary, const std::string &details);
        void add_queue_path(const std::string &path); void refresh_queue_ui(); void refresh_peers_ui();
        void refresh_receive_ui(const xfer_win::ReceiveInfo *info);
        void begin_send_with_pass(const xfer_win::SecureString *pass);
        void handle_event_ui(const xfer_win::UiEvent &ev);
        void update_transfer_overlay(const ::XferStats &s); void update_sparkline();
        void start_timers(); void stop_timers();
        void enqueue_modal(ModalRequest req); void force_close_active_modal(); winrt::fire_and_forget pump_modal_queue();
        HWND m_hwnd{ nullptr };
        Microsoft::UI::Dispatching::DispatcherQueue m_dispatcher{ nullptr };
        Microsoft::UI::Dispatching::DispatcherQueueTimer m_poll_timer{ nullptr }, m_disc_timer{ nullptr };
        std::atomic<bool> m_closing{ false }, m_vault_running{ false };
        bool m_loading_settings{ true }, m_is_paused{ false }, m_vault_encrypt{ true }, m_modal_open{ false }, m_force_close_modal{ false };
        volatile int m_vault_cancel{ 0 };
        std::thread m_vault_thread;
        std::string m_config_dir, m_pairing_uri, m_vault_src, m_vault_dst;
        xfer_win::WinConfig m_cfg; xfer_win::SessionHost m_host; xfer_win::SpeedRing m_speeds;
        std::vector<std::string> m_queue; std::queue<ModalRequest> m_modal_queue;
        Microsoft::UI::Xaml::Controls::ContentDialog m_active_dialog{ nullptr };
    };
}
namespace winrt::XferWindows::factory_implementation {
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow> { };
}
