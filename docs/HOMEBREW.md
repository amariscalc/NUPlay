# Homebrew integration

Target: NUPlay 0.7.0. Preserve existing UI and main NRO.

## External applications
Use an explicit user-curated library. Never automatically register discovered NROs. A Search homebrews action opens an SD directory browser, allowing navigation and explicit selection of a valid NRO anywhere on the SD. Register only the selected path, without copying or moving the executable. Parse NACP/icon metadata with bounds checks, persist selected paths and favorites, reject duplicate registrations, and allow removal from the library without deleting the original file. Missing files remain identifiable and can be relinked or removed. Recursive discovery must never populate the library automatically. Reuse multimedia release download, ZIP extraction and update services. Require confirmation before installation or deletion; restrict archive extraction to destination. Launch using existing platform launcher, with return behavior verified on hardware.

## Native integrations
Superdream is a built-in module, not a separate NRO. Share the existing GBA core, ROM/save handling, input and audio. Audit upstream core hooks and licenses before importing code. Port rendering and game-state enhancements only; preserve classic GBA operation. Keep optional asset packs separate and require user-owned ROMs.

## Acceptance
English, Spanish and Japanese; existing visual style; no duplicate emulator; no regression in existing sections; test external launch and native rendering on Switch 2. No functionality is claimed implemented by this document.
