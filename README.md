# CF-Clock

CF-Clock is a new native Windows clock application focused on Windows 11 and
compatible with Windows 10 version 1809 (build 17763) and later.

This repository is an independently authored project. It does not contain code,
assets, documentation, or resources copied from the legacy T-Clock repositories.
See [docs/LEGACY_BOUNDARY.md](docs/LEGACY_BOUNDARY.md).

## Technology

- C++20 and C++/WinRT
- WinUI 3 through Windows App SDK 2.3.1
- Windows SDK 10.0.26100.0
- Minimum OS build 10.0.17763.0
- x64 first; ARM64 is planned after the native integration boundary is stable
- GPL-3.0-only

## Current implementation

- `src/CFClock.App`: unpackaged WinUI 3 clock editor and live preview
- `src/CFClock.Core`: settings, formatting, diagnostics, and deterministic contracts
- `src/CFClock.Platform.Windows`: atomic Windows settings-file adapter
- `tests/CFClock.Core.Tests`: native unit, recovery, property, and mutation-fuzz tests
- `docs`: architecture, clean-room boundary, roadmap, and contribution policy

The WinUI app includes five presets, a token-based format builder, advanced
diagnostics, a locale-aware live clock, theme selection, and atomically persisted
settings with backup recovery. Native taskbar integration and scheduling remain
isolated future phases.

## Prerequisites

- Visual Studio 2022 17.14 or newer, or equivalent Build Tools
- Desktop development with C++ workload
- Windows App SDK C++ development components
- Windows SDK 10.0.26100.0 or newer
- NuGet access for dependency restore

## Build

```powershell
msbuild CF-Clock.sln /restore /m /p:Configuration=Debug /p:Platform=x64
```

Run the core tests:

```powershell
msbuild tests\CFClock.Core.Tests\CFClock.Core.Tests.vcxproj /m /p:Configuration=Debug /p:Platform=x64
artifacts\bin\x64\Debug\CFClock.Core.Tests.exe
```

The WinUI application is currently configured as an unpackaged app for local
development. MSIX packaging is a separate release milestone.

## License

CF-Clock is licensed under the GNU General Public License version 3 only.
Contributions must be original or come from a dependency with a documented,
compatible license.
