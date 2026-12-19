# Radar extended – Windows x64 test build

Based on [POEFixer/Radar](https://github.com/POEFixer/Radar/tree/34f735f71e7864c2d4892dfe3e5a93492242e456), SDK v6, POE2Fixer 364+. The build overlays the files in src and Radar.vcxproj on that revision. The original atlas and preset positions come from the supplied legacy plugin.

## Install

In Plugins → Plugin Manager → Add from GitHub enter https://github.com/sephiroth6x6/Radar_extended after the first published release. Alternatively extract the release ZIP in the POE2Fixer folder. Disable the original Radar to prevent duplicate markers. Enable Radar_extended and open the large map outside town.

## Smoke test

1. Open Icon Management → Overview. Set a new Rare Monster icon and change its size. Check that the Shrine icon stays unchanged.
2. Open Pathing. Rare Monster starts blue at 4 px and Shrine yellow at 3 px. Test nearest per type and all. Disable Use walkable terrain to draw direct lines. If no walkable route can be calculated, terrain mode omits the line.
3. In Custom, import a PNG up to 2 MB. Set a target name and a known metadata substring. Select add to overview and save. Check the Custom Icons group. The first matching custom rule overrides the built-in marker.
4. Restart and check config/extended.json. Back up this file and assets/custom before updates.

## Scope

Large map only. No movement automation. Name matching uses player name or the metadata basename. WIC image support depends on installed Windows codecs. The Objects tab currently filters entity types. Legacy campaign and endgame POI editing, edge arrows, minimap and reward-specific Expedition detection are not implemented. The search uses four-way terrain cells with a 900,000-cell exploration limit. Not tested inside the game.

## Build

See .github/workflows/windows.yml for dependencies and build.ps1 for packaging. Push builds produce an Actions artifact. Manual runs publish the tested build layout as Radar_extended.zip. A successful build verifies compilation and package structure only.
