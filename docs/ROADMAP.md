# Eight-phase implementation roadmap

## Phase 1 — Foundation

- [x] Separate clean-room repository scaffold
- [x] GPL-3.0-only source headers and complete verbatim license text
- [x] Windows 10 1809 support policy
- [x] WinUI 3 navigation shell
- [x] Platform-independent core and smoke tests
- [x] Debug and Release x64 WinUI builds on Visual Studio 2026
- [x] Original vector application identity source
- [ ] Confirm the workflow on a clean GitHub-hosted runner

## Phase 2 — Settings and deterministic contracts

- [x] Versioned JSON settings model and migrations
- [x] Atomic settings storage and backup recovery
- [x] Deterministic clock, timezone, and locale abstractions
- [x] Structured settings diagnostics
- [x] Unit tests for valid, invalid, future, and recovered settings

## Phase 3 — Independent formatting engine

- [x] Independently specified format grammar
- [x] Lexer, parser, and immutable syntax tree
- [x] Deterministic evaluator with injected time and locale
- [x] Structured diagnostics and safety limits
- [x] Unit, property, and deterministic mutation fuzz tests

## Phase 4 — Clock experience

- [x] Windows 11, Windows 11 with seconds, compact, stacked, and ISO presets
- [x] Basic format builder
- [x] Advanced editor with token insertion and diagnostics
- [x] DPI-aware taskbar preview
- [x] Light, dark, high-contrast, and reduced-motion behavior

## Phase 5 — Productivity features

- [x] Interactions and command editor
- [x] Calendar
- [x] Background alarms and system notifications
- [x] Timers and stopwatch
- [x] Import, export, backup, and reset

## Phase 6 — Native integration

- [x] Research and document supported taskbar approaches
- [x] Broker protocol and health model
- [x] Version-gated x64 native integration
- [x] Borderless, non-activating overlay for the Windows clock rectangle
- [x] Explorer restart and failure-loop tests
- [x] ARM64 feasibility and implementation

## Phase 7 — Quality and localization

- [x] English and Spanish localization
- [x] Keyboard, screen-reader, contrast, text-scaling, and motion audit
- [x] Performance and resource-usage budgets
- [x] Security and dependency provenance audits
- [x] Windows 10 1809 compile-time and binary fallback verification
- [ ] Windows 10 1809 on-device smoke verification

## Phase 8 — Packaging and release

- [ ] Signed MSIX
- [x] Self-contained portable package
- [x] Startup registration and update strategy
- [x] SBOM, source archive, checksums, and third-party notices
- [x] Release checklist and rollback procedure
