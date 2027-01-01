# Third-party software in Toccata

| Item | Licence | Where |
|---|---|---|
| [Qt 6](https://www.qt.io) | LGPL-3.0 | Separate DLLs, unmodified, from [conda-forge](https://github.com/conda-forge/qt-main-feedstock). You may replace them with your own build. Source: <https://download.qt.io/official_releases/qt/> |
| [TinySoundFont](https://github.com/schellingb/TinySoundFont) | MIT | `third_party/tsf` |
| [stb_vorbis](https://github.com/nothings/stb) | MIT or public domain | `third_party/stb` (licence at the end of the file) |
| [miniaudio](https://github.com/mackron/miniaudio) | MIT-0 or public domain | `third_party/miniaudio` |
| [JSON for Modern C++](https://github.com/nlohmann/json) | MIT, © Niels Lohmann | Compiled in |
| [pugixml](https://pugixml.org) | MIT, © Arseny Kapoulkine | Reads and writes XML |
| [zlib](https://zlib.net) | zlib licence, © Jean-loup Gailly and Mark Adler | Opens compressed MusicXML |
| [Leland](https://github.com/MuseScoreFonts/Leland) 0.80 | SIL OFL 1.1, © MuseScore BVBA | The notes and signs, in `resources/fonts` |
| [Edwin](https://github.com/MuseScoreFonts/Edwin) | SIL OFL 1.1, © MuseScore BVBA | The text in the score, in `resources/fonts` |
| [Lucide](https://lucide.dev) 1.97.0 | ISC, partly MIT | The icons of the toolbars, in `src/app/iconpaths.h`. Made with `tools/make_icons.py`; licence in `third_party/lucide`. |
| Instrument sounds from MuseScore_General_Full 0.2.1 | MIT | `resources/sounds`, except the piano. Cut down from the Debian/Ubuntu package with `tools/subset_soundfont.py`; the sounds themselves are unchanged. |
| Piano sound from FluidR3Mono_GM 2.315 | MIT | `resources/sounds/gm0.sf3`. Cut down in the same way. |

The Windows download also contains libraries that Qt depends on. Their licences are in its `licenses` folder.

Toccata itself is under the [GNU General Public License 3.0](https://github.com/RiesGoossens/Toccata/blob/main/LICENSE).
Its source is at <https://github.com/RiesGoossens/Toccata>, with a tag for each version. Everything above may be combined with it.

Before adding anything else, check that its licence fits with the GPL 3.0, and list it here. Code from MuseScore Studio
(GPL-3.0) may be used only after asking the owner of this project, and has to be named here too.
