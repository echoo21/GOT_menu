# Field Notes — map tracker for Ghost of Tsushima Director’s Cut

Windows 11, x64. Start the game (borderless recommended), then launch `build/FieldNotes.exe` with the DLLs and `data` folder beside it. Return to the game, open the map, and press **F4** or **Ctrl+M** to toggle the menu open or closed. On keyboards that have an **Insert** key, Insert works as an optional alternate. Press F4 again (or Insert again) to return control to the game. On media keyboards, use **Fn+F4** if F4 controls volume or another function. **F5** moves the panel between the left and right edges. Exit closes the companion only. The game folder is never modified.

**Calibration build, not a pre-mapped atlas.** The 597 checklist entries include regions and landmarks, not just objectives. None has verified coordinates yet. The checklist works before calibration; pins require coordinates. See `data/SOURCES.md` for guide numbers and gaps. This is not the game's completion percentage.

## Place and track a location

1. On the widest useful map view, select the correct island in Field Notes. Keep the game map still. Hover over one corner of a distinctive, fixed **active Map tab** (include its text and selected styling), press **F6**, then hover over the opposite corner and press **F7**. F7 saves a single full game-window reference locally. Do this once per island. Don't include moving icons or the map itself in the small rectangle.
2. Wait for **aligned**. Choose an entry by category or name, hover over the actual site in the game map, then press **F8**. This places or moves its pin. The point must fall inside the reference extent. Click pins to select; click a group repeatedly to cycle. `?` means unknown, `+` complete, `-` incomplete. Use **Complete**, **Incomplete**, or **Reset** (return to automatic). Manual choices take priority. Hide completed and category filters apply to both pins and list.
3. Close the panel with **F4** (or **Insert** if your keyboard has it) before panning. Pins hide when the reference cannot be matched. One reference per island is supported: large zoom changes, revealed terrain, fog, overlays, or limited overlap may prevent tracking. The panel remains available for calibration and checklist use when pins are hidden. No player marker is inferred.
4. Optional experimental completion detection: for a mapped site with a known completed icon, move the cursor away and press **F9**. Select another mapped site of the same activity and guide group with a known incomplete icon and press **F10**. Use the same zoom and ensure the icons are unobscured. Only teach visually distinct states. Both samples are required and are held in memory for this run only. After three matching observations the tracker can record completion; this may be wrong on similar icons. Missing icons never mark completion. Use manual checks for collectibles without visible state. Reset restores any previously detected completion, not necessarily unknown.

## Local data and troubleshooting

`%LOCALAPPDATA%\GOT_menu` holds `progress.txt` (IDs, status and reference-pixel positions), `Tsushima.ref` and `Iki.ref` (uncompressed game-window references including visible game UI). Other frames are processed in memory. No uploads or game memory reads. Use one instance and one profile. Keep UI scaling fixed when possible. Resizing clears the session’s icon samples because their pixel dimensions may change; progress and saved pins are retained. For a fresh calibration, exit and **move the whole profile folder to a backup**; old coordinates are not portable across reference views. Restore the backup as a unit.

## Display modes

- **Windowed:** the tracker crops the captured title bar and borders and follows the game client. During resize or uncertain alignment, pins hide.
- **Borderless and desktop-composited fullscreen:** the overlay follows the client, including changes in resolution. A centered letterboxed or pillarboxed viewport is supported when the map UI scales with the image. If the game rearranges the UI or changes its zoom, alignment may fail safely. Try the original resolution or a new calibration.
- **True exclusive fullscreen:** Windows can prevent desktop overlays from appearing or capturing the game. Ctrl+M or F4 requests focus for the tracker. If this minimizes the game and activates the tracker, it shows a desktop checklist instead, with no pins or automatic updates. If the game is already minimized, **Ctrl+Alt+M** opens the desktop checklist when that shortcut is available. Toggle again to request game restoration. This is not simultaneous in-game rendering. If Windows blocks the switch, use borderless mode.

For a local 1920x1080 reference, run `build/display_test.exe "$LOCALAPPDATA/GOT_menu/Tsushima.ref"` from Git Bash to test simulated resolutions. This does not change game settings.

## Build from this workspace

Use Git Bash with CMake, Ninja, MinGW-w64 UCRT x64 GCC 16.2. Dependencies already reside under `deps/`. For a **fresh** checkout only, with Node 24+ and GNU tar:

```sh
git clone --depth 1 --branch v1.91.9b https://github.com/ocornut/imgui.git deps/imgui
bash package.sh opencv 4.13.0-7
bash package.sh tbb 2023.2.0-1
bash package.sh zlib 1.4-3
bash package.sh openblas 0.3.34-1
```

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 3
ctest --test-dir build --output-on-failure
```

Reconfigure after editing `data/locations.csv`. Coordinates supplied there must be pixels in the corresponding saved reference; local placements override them. Tests use synthetic images and a temporary progress file, not the game. Live validation still needs real views of both islands, known completed/open markers, pan/zoom, map exit, focus changes, and restart checks.
