# Localization

CF-Clock ships complete `en-US` and `es-ES` string resources through the Windows App SDK MRT Core resource system. English is the default language; Windows selects Spanish when it is the highest-ranked supported language in the user's language preferences.

Static XAML text uses stable `x:Uid` identifiers. Runtime status, validation, notification, and accessibility text is loaded from the same `Resources` map. Format grammar, percentages, DPI values, product names, and time values remain language-neutral; rendered date and time names continue to use the current Windows regional settings.

Run the deterministic resource audit before release:

```powershell
pwsh -NoProfile -File tools/Test-Localization.ps1
```

The audit rejects duplicate keys, mismatched English and Spanish key sets, and XAML resource identifiers without a matching resource entry. A WinUI build additionally compiles both qualifier sets into `resources.pri` and reports invalid resource properties.
