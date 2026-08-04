# Third-party notices

CF-Clock is GPL-3.0-only. Its self-contained distributions include Microsoft runtime and SDK components restored from NuGet. Exact versions and content hashes are recorded in `packages.lock.json` and in each release SPDX document.

Direct dependencies:

- Microsoft.Windows.CppWinRT — MIT license.
- Microsoft.WindowsAppSDK — Microsoft software license terms.

Transitive packages currently include Microsoft.Web.WebView2, Microsoft.Windows.AI.MachineLearning, Microsoft.Windows.SDK.BuildTools, Microsoft.Windows.SDK.BuildTools.MSIX, and the Windows App SDK AI, Base, DWrite, Foundation, InteractiveExperiences, ML, Runtime, Widgets, and WinUI packages.

Release archives contain a `ThirdPartyLicenses` directory populated from the exact restored package versions. Those files are authoritative for the redistributed third-party binaries. Build-only packages are retained in the SBOM even when their binaries are not shipped.
