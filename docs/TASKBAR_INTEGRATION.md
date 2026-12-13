# Taskbar integration support decision

## Supported public surfaces

CF-Clock uses only documented Windows desktop surfaces:

- `Shell_NotifyIcon` for notification-area presence and callback messages.
- UI Automation to obtain the Windows clock's accessibility rectangle and preserve its normal single-click action.
- A separate top-level window positioned over that rectangle with documented windowing APIs.
- A separate broker process communicating over a versioned, bounded protocol.

Windows does not publish an API that replaces or extends the Windows 11 system clock. Taskbar pins, taskbar-button APIs, notification-area icons, and ordinary application windows do not grant ownership of the system clock area.

## Explicitly unsupported

CF-Clock will not inject into Explorer, patch Explorer memory, install hooks, load an Explorer extension, depend on undocumented registry values, or enumerate internal taskbar XAML. It queries the public accessibility tree for the clock rectangle and invokes the accessible clock button on a normal single click. Windows still owns the underlying clock and reserves notification-icon visibility for the user.

## Selected architecture

The WinUI application owns configuration. `CFClock.Broker` owns native shell integration. The broker remains independently restartable, performs no Explorer injection, and stops rendering when protocol validation, platform gating, or health checks fail.

The supported integration consists of a notification-area companion and CF-Clock's own visual overlay for the primary Windows clock. The surface is borderless, topmost, non-activating, DPI-aware, and right-aligned to the clock's accessibility rectangle. The Windows clock remains underneath and returns immediately when the broker exits. Wide one-line formats grow leftward and can cover nearby tray icons; compact or stacked formats remain within the original slot. The overlay follows the saved format and theme, reloads settings atomically, moves when display or taskbar geometry changes, hides during full-screen or presentation mode, and recovers after Explorer restarts. Native modes are gated by architecture and Windows build; unsupported systems retain the WinUI preview and productivity features.

Both x64 and ARM64 use the same documented broker implementation. ARM64 Release outputs for the WinUI app, broker, platform library, and tests are cross-built with the MSVC ARM64 toolchain; PE headers are verified as `AA64`. Runtime smoke testing still requires ARM64 Windows hardware or an ARM64 CI runner.

## Failure policy

- Protocol messages have a fixed header, explicit version, payload limit, and checksum.
- Three missed heartbeats move the broker to exponential backoff.
- Explorer restart, broker exit, and protocol errors never trigger Explorer termination or modification.
- Retry delay is capped at 60 seconds.
- Native integration can be disabled without restarting Explorer.

## Primary references

- Microsoft, `Shell_NotifyIcon`: https://learn.microsoft.com/windows/win32/api/shellapi/nf-shellapi-shell_notifyiconw
- Microsoft, taskbar extensions: https://learn.microsoft.com/windows/win32/shell/taskbar-extensions
- Microsoft, Windows App SDK window management: https://learn.microsoft.com/windows/apps/develop/ui/manage-app-windows
- Microsoft, Windows 11 taskbar customization: https://learn.microsoft.com/windows-hardware/customize/desktop/customize-the-windows-11-taskbar
