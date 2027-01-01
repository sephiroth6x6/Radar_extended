# Radar extended – Windows x64 test build

Based on [POEFixer/Radar](https://github.com/POEFixer/Radar/tree/0bd6b2131df9942f7fcf140107138ad8afec5b00), Radar 1.1.0 / SDK v6 (headers from POEFixer 438), POE2Fixer 364+ (365+ recommended for wider scan). The build overlays the files in src and Radar.vcxproj on that revision. The original atlas and preset positions come from the supplied legacy plugin.

## Version 0.1.9 (Pathing & Diagnostics)

[Änderungen und Bedienung auf Deutsch](releases/v0.1.9.md) · [Data Explorer test instructions](releases/v0.1.2.md) · [Release history](CHANGELOG.md)

- **Multi-target rules**: enter semicolon-separated alternatives in Match (case-insensitive OR, Exact Match applies to each).
- **Targets**: category JSON files in targets/, containing display order, independent match priority, icon and path settings; categories and targets can be reordered by drag-and-drop.
- **Upstream 1.0.9 improvements retained**: crash-resistant settings writes, damaged/unreadable config protection, persisted terrain color, shared map projection and off-screen icon culling; friendly monsters use their separate Friendly category rather than hostile subtype/rarity icons.
- **Entity Scan**: entities (including optional wider sleeping scan), terrain TGT locations, generated area rooms, and JSON snapshot comparison. Optional wider scan needs host 365+ for full support. TGT and room markers are approximate static targets, not confirmed chests.
- **Supply Chest**: mapwide room marker, hidden after confirmed opening (position unchanged); completion is cached by area hash and generated room layout across hideout visits. Wider entity scan is automatically requested for active Supply Chest completion tracking. Existing broad room rules are retained.
- **Pathing**: routes to reachable nearby cells, including winding routes; no automatic movement. Optional distance labels in grid units and Overview filters (All / Visible / Pathing).
- **Icon Management → Custom → Categories & Entities** lets you drag entries to a category and rename them without changing detection. Previous settings are read with defaults for the additional fields.

## Install

In Plugins → Plugin Manager → Add from GitHub enter https://github.com/sephiroth6x6/Radar_extended. Alternatively extract the release ZIP in the POE2Fixer folder. Disable the original Radar to prevent duplicate markers. Enable Radar_extended and open the large map outside town.

## Smoke test

1. Open Icon Management → Overview. Set a new Rare Monster icon and change its size. Check that the Shrine icon stays unchanged.
2. Open Icon Management → Pathing. Rare Monster starts blue at 4 px and Shrine yellow at 3 px. Test nearest per type and all. Disable Use walkable terrain to draw direct lines. If no walkable route can be calculated, terrain mode omits the line.
3. In Custom, import a PNG up to 2 MB. Set a target name and a known metadata substring. Select add to overview and save. Choose a category and check its target list. The first matching custom rule overrides the built-in marker.
4. Restart and check targets/ and config/extended.json. The combined legacy config is backed up as config/extended.v0.1.6.backup.json before migration. General settings remain in config/.
5. Reorder categories and targets by dropping on the upper/lower half of a row. Check Overview and restart. Detection priority is unchanged.
6. Disable the plugin before copying/editing category JSON files in targets/. Use a unique category id (or intentionally replace the same category); copy custom images separately. Malformed files or conflicting IDs block target loading instead of silently resetting them. External edits while enabled are not overwritten.
7. Back up config/, targets/ and assets/custom/ before updates.

## Scope

Large map only. No movement automation. Name matching uses player name or the metadata basename. WIC image support depends on installed Windows codecs. Entity Scan includes Entities, TGT Locations, Area Rooms and Diagnostics; global filters are in General Settings. Legacy campaign and endgame POI editing, edge arrows, minimap and reward-specific Expedition detection are not implemented. The search uses four-way terrain cells, bounded by the validated grid size (up to 32 million cells). Not tested inside the game.

## Build

See .github/workflows/windows.yml for dependencies and build.ps1 for packaging. Push builds produce an Actions artifact. Adding a versioned release note on main or running the workflow manually publishes Radar_extended.zip after validation. The Windows release workflow also loads the packaged DLL and verifies its PluginSDK_GetInfo version against the release version. A successful build does not verify in-game behavior.

