#include "pch.h"
#include "App.xaml.h"
#include "MainWindow.xaml.h"
using namespace winrt;
using namespace Microsoft::UI::Xaml;
namespace winrt::XferWindows::implementation {
    App::App() { UnhandledException([](IInspectable const&, UnhandledExceptionEventArgs const& e) { e.Handled(true); }); }
    void App::OnLaunched(LaunchActivatedEventArgs const&) { m_window = make<MainWindow>(); m_window.Activate(); }
}
