# iRx native Mini Scoreboard (MI)

Ported from the supplied MI plugin by clivebublik. It replaces the former center-top iRx text logo. The C++ HUD renders the original StratumNo2 typefaces, person glyph, team portraits, scoreboard background and three voice frames. These are embedded in `source/src/miniscoreboard_assets.h` as zlib-compressed bitmap data, with no external PNG, TTF, XAML or JavaScript runtime dependency.

The roster uses iRx's actual player state and scoreboard rules: blue RVSF on the left, red CLA on the right, kill totals or flag scores as appropriate, alive counts, real local wall clock, white border for local player, faded dead players, muted tint/icon and live voice animation. Names are truncated if necessary; larger teams collapse names, sort alive before dead and display up to ten avatars plus an overflow indicator. Free-for-all has neutral borders and local frags/alive count rather than fictitious team scores. The original money, bomb, and defuser features are not included because iRx has no corresponding gameplay. iRx has no per-player online avatar API, so the supplied default team portraits are used.

Console controls:
- `miniscoreboard 0/1`: visibility (enabled by default).
- `miniscoreboardscale 50..150`: size (default 100).
- `miniscoreboardx`, `miniscoreboardy`: safe offset from the selected anchor.
- `miniscoreboardalign 0..8`: top-left to bottom-right, row-major (default 1, top-center).

Regenerate with the user-supplied MI/noesis folder:
```
python -m pip install Pillow fonttools
python tools/generate_miniscoreboard_assets.py /path/to/MI/noesis
g++ -std=c++98 tools/test_miniscoreboard_assets.cpp -lz -o test_mi
./test_mi
```
