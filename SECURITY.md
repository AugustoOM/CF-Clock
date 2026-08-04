# Security policy

CF-Clock is pre-release software and currently has no supported public release.

Security-sensitive design rules:

- Native taskbar integration must run behind a broker boundary.
- Unsupported Explorer versions must fail without altering the system clock.
- The application must not automatically terminate or restart Explorer.
- Imported settings are untrusted input and require bounded parsing.
- Diagnostics remain local until the user explicitly exports them.
- Update metadata and release artifacts require authenticated transport and signatures.

