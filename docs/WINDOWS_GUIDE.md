# XFER Windows Guide (WinUI 3 / C++/WinRT)

## Prerequisites

- Visual Studio 2022/2026 with **Desktop development with C++** and **Windows App SDK C++ Templates**
- CMake, Ninja, and `nuget.exe` in `PATH`

## Building (Developer PowerShell / Command Prompt)

```powershell
.\scripts\bootstrap_deps.ps1
cmake --preset win-core-static
cmake --build --preset win-core-static
nuget restore apps\windows\packages.config -PackagesDirectory apps\windows\packages
msbuild apps\windows\XferWindows.sln /p:Configuration=Release /p:Platform=x64 /m
```

Output is an unpackaged, self-contained executable under `apps/windows/bin/x64/Release/xfer-gui.exe`. Config and TOFU files are stored in `%LOCALAPPDATA%\XFER\`.
