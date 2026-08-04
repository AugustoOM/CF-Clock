# CF-Clock architecture

## Principles

1. The WinUI process never runs inside Windows Explorer.
2. Taskbar integration is optional, isolated, version-gated, and fail-safe.
3. UI code does not read the registry or legacy configuration directly.
4. Format evaluation accepts an injected time and locale for deterministic tests.
5. Windows 11 receives the primary design; Windows 10 1809 receives functional fallbacks.
6. All persisted data is schema-versioned and written atomically.

## Component boundaries

- `CFClock.App`: WinUI presentation and accessibility.
- `CFClock.Core`: portable contracts, formatting, validation, and settings models.
- `CFClock.Platform.Windows`: Win32 adapters, including write-through atomic settings replacement.
- `CFClock.Scheduling` (planned): alarms, timers, and stopwatch state.
- `CFClock.Integration.Broker` (planned): IPC and native-host health monitoring.
- `CFClock.Taskbar.Native` (planned): minimal independently implemented Win32 integration.
- `CFClock.Package` (planned): MSIX packaging and startup registration.

## Supported platforms

- Minimum: Windows 10 1809, build 17763.
- Primary: supported Windows 11 releases.
- Initial CPU architecture: x64.
- Planned CPU architecture: ARM64.
- Windows 11-only visual APIs must have runtime availability checks and Windows 10 fallbacks.
