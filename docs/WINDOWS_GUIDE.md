# XFER Windows Guide (WinUI 3 / C++/WinRT)

## Prerequisites

- Visual Studio 2022/2026 with **Desktop development with C++**, **MSVC v143 build tools**, and **Windows App SDK C++ Templates**
- CMake, Ninja, and `nuget.exe` in `PATH`

## Building (Developer PowerShell / Command Prompt)

```powershell
.\scripts\bootstrap_deps.ps1
cmake --preset win-core-static
cmake --build --preset win-core-static
nuget restore apps\windows\packages.config -PackagesDirectory apps\windows\packages
msbuild apps\windows\XferWindows.sln /p:Configuration=Release /p:Platform=x64 /m
```

Output is an unpackaged, self-contained executable under `apps\windows\bin\x64\Release\xfer-gui.exe` (keep all accompanying DLLs and `resources.pri` in the same folder when distributing).

Configuration and TOFU fingerprints are stored in `%LOCALAPPDATA%\XFER\config.ini` and `trusted.ini`. Passphrases are never persisted.

## Notes on NuGet Dependencies

`apps/windows/packages.config` includes `Microsoft.Web.WebView2` (`1.0.2792.45`) alongside `Microsoft.WindowsAppSDK` (`1.6.241114003`), `Microsoft.Windows.CppWinRT` (`2.0.240405.15`), and `Microsoft.Windows.SDK.BuildTools` (`10.0.22621.3233`). XFER does **not** use WebView2 for rendering; `Microsoft.Web.WebView2` is only required so `cppwinrt` can resolve `Microsoft.Web.WebView2.Core.CoreWebView2` metadata referenced by `Microsoft.UI.Xaml.winmd`.
