# Homebrew integration

Target: NUPlay 0.7.0. Preserve existing UI and main NRO.

## External applications
Use an explicit user-curated library. Never automatically register discovered NROs. A Search homebrews action opens an SD directory browser, allowing navigation and explicit selection of a valid NRO anywhere on the SD. Register only the selected path, without copying or moving the executable. Parse NACP/icon metadata with bounds checks, persist selected paths and favorites, reject duplicate registrations, and allow removal from the library without deleting the original file. Missing files remain identifiable and can be relinked or removed. Recursive discovery must never populate the library automatically. Reuse multimedia release download, ZIP extraction and update services. Require confirmation before installation or deletion; restrict archive extraction to destination. Launch using existing platform launcher, with return behavior verified on hardware.

## Independent Superdream port
DreamNX2 will be developed in a separate repository and distributed as an external NRO. Reuse NUPlay GBA code where compatible with upstream licenses. NUPlay must not embed the Superdream engine or add DreamNX2 automatically. Offer it as an optional catalog entry once an official compatible release exists.

## Acceptance
English, Spanish and Japanese; existing visual style; no new embedded emulator; no regression in existing sections; test external launch on Switch 2. No functionality is claimed implemented by this document.

## Official repository resolution and updates
After explicit NRO registration, extract NACP title, publisher and display version. Resolve upstream using a curated official-project mapping first, then GitHub repository search. Validate candidate identity against publisher, project documentation and release asset names; never silently associate ambiguous candidates. Allow user confirmation or manual official URL entry and persist the repository identity, asset selection and installed version. Check stable releases at startup and on manual refresh using the existing multimedia updater. Compare versions conservatively; unknown or incomparable versions require user review. Offer updates only for compatible NRO assets or ZIP archives containing the intended NRO. Stage and validate downloads, preserve the original installation path and adjacent user data, and retain the previous executable until replacement succeeds. Never install without explicit consent. Offline or unresolved repositories must not prevent launching local NROs. DreamNX2 updates use the same external official-repository update mechanism.
