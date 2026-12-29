# Embedded DeathNotice atlas

The native OpenGL kill feed uses the supplied plugin's colors, gradient, spacing,
six-slot queue and six-second lifetime. The three newest entries are displayed
using the original iRx anchor (right margin 18, y = VIRTH/2 - 125). The independent native MI mini-scoreboard replaces the former iRx logo.
All four supplied text faces and the icon face are embedded as zlib-compressed
alpha bitmap atlases in `source/src/killfeed_atlas.h`. No TTF, PNG, web engine
or Noesis dependency is needed at runtime.

Regenerate from the original supplied font directory:

    python -m pip install Pillow fonttools
    python tools/generate_killfeed_atlas.py /path/to/deathnotice/noesis/fonts

Verify the atlas with any C++ compiler and zlib:

    g++ -std=c++98 tools/test_killfeed_atlas.cpp -lz -o atlas-test
    ./atlas-test

Console settings: `killfeedfont 0..3` (Bicubik, Spielarcade, Zvezda, Uncage (default));
`killfeedscale 50..150` (percent, default 80). Verdana is not included in the
provided bundle. Weapon names are intentionally hidden;
the supplied icon face contains category silhouettes, not unique iRx models.
The generator trims transparent glyph margins and the renderer aspect-fits
weapon and headshot silhouettes independently inside each larger panel.
Unknown/death and suicide use the world glyph. The victim is shown once for
suicide. Multiplayer death packets provide a gib flag, not independent
headshot/smoke/noscope/penetration/blind flags; grenade and self-kill do not
display headshot. Shotgun gib is ambiguous under the existing protocol.
