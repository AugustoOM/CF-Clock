# Security and dependency provenance

## Trust boundaries

The WinUI settings process owns configuration and preview state. The notification-area broker is a separate, least-functionality process with a versioned, checksummed, size-limited protocol. It uses documented Shell APIs and never injects into Explorer. Broker launch resolves only the colocated `CFClock.Broker.exe`; stored interaction definitions are validated and are not executed by the settings process.

Imported settings pass through the versioned JSON decoder before atomic replacement. The previous settings file is retained as a backup. Format input is bounded by parser depth, node count, output length, and structured diagnostics. App notifications XML-escapes user alarm labels.

## Build and dependencies

All C++ projects enable warnings-as-errors, `/SDL`, DEP, ASLR, C++20 conformance, and UTF-8 source handling. NuGet versions are centrally pinned, restore produces a content-hash lock file, CI uses locked restore, vulnerability auditing includes transitive dependencies, and `nuget.config` clears inherited feeds before enabling only the HTTPS nuget.org v3 source.

Direct dependencies are limited to Microsoft Windows App SDK and Microsoft Windows C++/WinRT. Transitive packages and hashes are recorded in `packages.lock.json`; Phase 8 will additionally publish an SBOM and third-party notices.

Run the local policy audit with:

```powershell
pwsh -NoProfile -File tools/Test-SecurityPolicy.ps1
```

The script checks hardening properties, exact central versions, feed policy, and banned unsafe or process-injection API patterns. It complements compiler diagnostics, NuGet vulnerability results, and human review; it is not a substitute for release signing or malware scanning.
