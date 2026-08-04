# Release, startup, updates, and rollback

## Distribution model

CF-Clock publishes native x64 and ARM64 artifacts in two forms:

- a self-contained MSIX with an opt-in Windows startup task;
- a self-contained portable ZIP that keeps settings in `%LOCALAPPDATA%\CF-Clock`.

Both contain the Windows App SDK runtime needed by the selected architecture. Package raster assets are regenerated from `assets/brand/cfclock.svg`; generated PNGs are not the identity source of truth.

## Startup registration

The MSIX manifest declares `CFClockBrokerStartup` disabled by default. The Advanced page uses `Windows.ApplicationModel.StartupTask` to request or revoke that permission. Windows can retain control when the user or an administrator blocks the task, and CF-Clock reports that state rather than bypassing it.

Portable builds cannot use the package startup-task contract. They explain how to create a shortcut to `CFClock.Broker.exe` in `shell:startup`. CF-Clock never writes an automatic Run registry entry.

## Update strategy

Signed MSIX releases may generate an `.appinstaller` feed by passing an HTTPS `-BaseUri`. The feed checks at launch and through the automatic background task, with a 24-hour interval and a visible prompt. Publish the signed MSIX before its `.appinstaller` file so clients never observe a feed that references a missing package.

Portable updates are deliberate replacements: stop CF-Clock, extract the new architecture-matching ZIP into a new directory, verify checksums, and start it. User settings remain outside the application directory and survive replacement. Portable builds do not self-modify.

## Production release checklist

1. Use a clean, reviewed commit and a four-part monotonically increasing MSIX version.
2. Complete x64, ARM64, Windows 11, Windows 10 1809, localization, Narrator, high-contrast, and startup-task smoke tests.
3. Set `CFCLOCK_CERT_PASSWORD` only in the protected release environment. Never pass or log the password as a command argument.
4. Run the release script once per architecture with a trusted PFX whose subject exactly matches `-Publisher`. Add `-BaseUri` only for the final HTTPS publication location.
5. Run `Test-ReleaseArtifacts.ps1` without `-AllowUnsigned`, then verify the MSIX signature and every line of `SHA256SUMS.txt` on a second machine.
6. Confirm the SPDX document, source archive, GPL license, package-derived third-party license files, release metadata, and portable README are present.
7. Install the signed MSIX in a clean standard-user VM; validate install, launch, update, uninstall, settings preservation, startup enable/disable, and broker recovery after Explorer restart.
8. Publish artifacts and checksums together. Publish the `.appinstaller` file last.

Example:

```powershell
$env:CFCLOCK_CERT_PASSWORD = '<provided by the release secret store>'
pwsh -NoProfile -File tools\New-CFClockRelease.ps1 `
  -Version 1.0.0.0 -Architecture x64 `
  -Publisher 'CN=Publisher from signing certificate' `
  -CertificatePath C:\secure\CF-Clock.pfx `
  -BaseUri https://downloads.example.org/cf-clock/1.0.0.0/x64
```

## Rollback

MSIX does not permit an ordinary downgrade to a lower version. To roll back, rebuild the last known-good commit with a new version higher than the faulty release, sign it with the same identity, publish it first, and then update the App Installer feed. This preserves package identity and user data while reverting code.

For portable builds, stop the exact CF-Clock and broker processes, move the faulty application directory aside, restore the previously verified directory, and relaunch it. Do not delete `%LOCALAPPDATA%\CF-Clock`; if a settings migration is implicated, preserve `settings.json` and `settings.json.bak` before restoring the backup through CF-Clock's validated import path.

If signing credentials may be compromised, stop publication, remove the App Installer feed, revoke the certificate through its issuer, retain evidence and hashes, and issue a new release identity only after documenting the migration impact.
