# Third-party software in Toccata

| Item | Licence | Where |
|---|---|---|
| [Qt 6](https://www.qt.io) | LGPL-3.0 | Separate DLLs, unmodified, from [conda-forge](https://github.com/conda-forge/qt-main-feedstock). You may replace them with your own build. Source: <https://download.qt.io/official_releases/qt/> |
| [TinySoundFont](https://github.com/schellingb/TinySoundFont) | MIT | `third_party/tsf` |
| [stb_vorbis](https://github.com/nothings/stb) | MIT or public domain | `third_party/stb` (licence at the end of the file) |
| [miniaudio](https://github.com/mackron/miniaudio) | MIT-0 or public domain | `third_party/miniaudio` |
| [JSON for Modern C++](https://github.com/nlohmann/json) | MIT, © Niels Lohmann | Compiled in |
| [Bravura](https://github.com/steinbergmedia/bravura) | SIL OFL 1.1 | `resources/fonts` |
| Instrument sounds from MuseScore_General_Full 0.2.1 | MIT | `resources/sounds`, except the piano. Cut down from the Debian/Ubuntu package with `tools/subset_soundfont.py`; the sounds themselves are unchanged. |
| Piano sound from FluidR3Mono_GM 2.315 | MIT | `resources/sounds/gm0.sf3`. Cut down in the same way. |

The Windows download also contains libraries that Qt depends on. Their licences are in its `licenses` folder.

Qt modules that are only available under the GPL (such as Graphs, Virtual Keyboard, Quick 3D and
Lottie) must not be added while Toccata's own licence is undecided.
