# Windows 10 1809 compatibility

CF-Clock targets Windows build 17763 and keeps Windows 11 as the primary visual experience. WinUI's Mica backdrop falls back to an opaque system surface when the composition effect is unavailable. All functional content uses normal WinUI controls and theme resources. High contrast always replaces the intentional dark clock-preview colors with Windows system colors.

The core support policy accepts build 17763 and rejects 17762. The native broker performs the same runtime check before creating its hidden window or notification icon. Build configuration restores `win10-x64` and `win10-arm64` assets, while Release artifacts are produced for both architectures.

Run the local compatibility audit after both Release builds:

```powershell
pwsh -NoProfile -File tools/Test-Windows10Compatibility.ps1
```

This verifies the minimum target, boundary tests, runtime identifiers, required artifacts, and PE architecture. It cannot emulate an older Windows compositor or shell. Before Phase 7 is closed, an actual Windows 10 1809 VM must launch the app and broker, exercise navigation and settings persistence, verify the opaque backdrop, and recreate the notification icon after Explorer restarts.
