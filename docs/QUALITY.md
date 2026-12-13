# Quality gates

## Accessibility

CF-Clock uses native WinUI controls and default focus visuals. All commands remain reachable by Tab and activatable with Space or Enter. Localized access keys are available for primary page commands. NavigationView provides arrow-key navigation, and page titles are exposed as level-one UI Automation headings.

The live clock preview has a localized automation name but is not an assertive live region, preventing a screen reader announcement every second. High contrast replaces the intentional preview and native clock-surface colors with system foreground and background colors. The clock overlay never activates or takes keyboard focus; its accessible interaction paths remain the notification-area icon and WinUI settings application, while a single click invokes the underlying Windows clock through UI Automation. Text scaling remains enabled, long descriptions wrap, the token editor wraps commands onto additional lines, and no decorative animation is present. The runtime also reports whether high contrast and reduced motion are active.

Automated structural check:

```powershell
pwsh -NoProfile -File tools/Test-Accessibility.ps1
```

Before release, manually exercise Narrator scan mode, keyboard-only navigation, 200% text size, Windows high-contrast themes, and reduced animation on both Windows 10 1809 and the current Windows 11 release.

## Performance and resources

The reproducible idle audit enforces these development-build ceilings after stabilization:

- settings app: window available within 3 seconds, working set at most 150 MB, normalized idle CPU at most 1%;
- native broker: working set at most 25 MB, normalized idle CPU at most 0.5%;
- periodic work remains on the one-second clock boundary and settings writes occur only after user changes.

Run:

```powershell
pwsh -NoProfile -File tools/Measure-QualityBudgets.ps1
```

Release builds should remain below these ceilings. Measurements are host-sensitive and should be retained as CI artifacts rather than compared for exact equality.
