# Homebrew integration

Target: NUPlay 0.7.0. Preserve existing UI and main NRO.

## External applications
Use an explicit user-curated library. Never automatically register discovered NROs. A Search homebrews action opens an SD directory browser, allowing navigation and explicit selection of a valid NRO anywhere on the SD. Register only the selected path, without copying or moving the executable. Parse NACP/icon metadata with bounds checks, persist selected paths and favorites, reject duplicate registrations, and allow removal from the library without deleting the original file. Missing files remain identifiable and can be relinked or removed. Recursive discovery must never populate the library automatically. Reuse multimedia release download, ZIP extraction and update services. Require confirmation before installation or deletion; restrict archive extraction to destination. Launch using existing platform launcher, with return behavior verified on hardware.

## Native integrations
Superdream is a built-in module, not a separate NRO. Share the existing GBA core, ROM/save handling, input and audio. Audit upstream core hooks and licenses before importing code. Port rendering and game-state enhancements only; preserve classic GBA operation. Keep optional asset packs separate and require user-owned ROMs.

## Acceptance
English, Spanish and Japanese; existing visual style; no duplicate emulator; no regression in existing sections; test external launch and native rendering on Switch 2. No functionality is claimed implemented by this document.

## Official repository resolution and updates
After explicit NRO registration, extract NACP title, publisher and display version. Resolve upstream using a curated official-project mapping first, then GitHub repository search. Validate candidate identity against publisher, project documentation and release asset names; never silently associate ambiguous candidates. Allow user confirmation or manual official URL entry and persist the repository identity, asset selection and installed version. Check stable releases at startup and on manual refresh using the existing multimedia updater. Compare versions conservatively; unknown or incomparable versions require user review. Offer updates only for compatible NRO assets or ZIP archives containing the intended NRO. Stage and validate downloads, preserve the original installation path and adjacent user data, and retain the previous executable until replacement succeeds. Never install without explicit consent. Offline or unresolved repositories must not prevent launching local NROs. Native Superdream updates remain part of NUPlay releases.
