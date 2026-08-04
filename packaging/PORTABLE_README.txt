CF-Clock portable package
=========================

Run CFClock.exe to open settings. Enable the notification-area companion from
the Advanced page, or run CFClock.Broker.exe directly.

The package is self-contained and does not require installation of the Windows
App Runtime. Settings remain in %LOCALAPPDATA%\CF-Clock, so replacing this
directory with a newer release preserves configuration.

Portable startup is intentionally opt-in. To start the broker at sign-in,
create a shortcut to CFClock.Broker.exe in the folder opened by shell:startup.
Remove that shortcut to disable startup. The portable package never writes a
Run registry entry automatically.

Verify the archive against SHA256SUMS.txt from the same release before use.
This software is licensed under GPL-3.0-only; see LICENSE and
THIRD_PARTY_NOTICES.md.
