# Legacy-source boundary

CF-Clock is a new implementation. The historical T-Clock repositories have an
unresolved license and are not dependencies of this project.

## Prohibited inputs

- Source code, comments, identifiers, resource scripts, or build files from a legacy repository.
- Legacy icons, bitmaps, audio, fonts, help files, or screenshots used as distributable assets.
- Transcribed algorithms or internal implementation descriptions.
- Copy-pasted interface text or dialog layouts.

## Permitted inputs

- Independently written product requirements.
- Public Microsoft API documentation.
- Black-box behavior recorded as inputs and outputs by a specification reviewer.
- Original designs and assets created specifically for CF-Clock.
- Third-party dependencies with documented GPL-compatible licenses.

## Contribution attestation

Every contribution certifies that it is original or that its source and license
are documented in `THIRD_PARTY_NOTICES.md`. Contributors must not consult the
legacy source while implementing CF-Clock.

The initial scaffold deliberately implements no legacy formatting grammar and no
taskbar injection behavior. Those components require separately reviewed,
independently authored specifications before implementation.

