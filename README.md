# Toccata

A music notation program that you can run entirely from the keyboard. Write music as fast as you can think it.

You can write for strings, woodwinds, brass, piano and voices, with several
voices on a staff, triplets and quintuplets, slurs, dynamics, ornaments, tremolos, 8va lines, pedal marks, grace notes, repeats, clef changes, lyrics in several verses, chord symbols and other text. Several scores can be open at once, each in its own tab. You can copy, repeat, send to another
instrument, transpose and listen, then print the score and its parts or exchange it with other programs. If the app or the computer crashes, it offers your
unsaved work the next time you start it.

![Two open scores in tabs, and a page with a pickup bar, repeats, endings, grace notes and ornaments](docs/screenshot.png)

## Install it on Windows

1. Open the [newest release](https://github.com/RiesGoossens/Toccata/releases/latest) and download **Toccata-…-Setup.exe** (with the version number).
2. Run it. It needs no administrator password. You need 64-bit Windows 10 (1809 or newer) or Windows 11.
3. Start Toccata from the Start menu, or double-click a `.toccata` file.

Windows may show "Windows protected your PC", because Toccata is not signed with a paid certificate. If you downloaded it from
the page above, choose **More info** and then **Run anyway**.

To update, install the newer version over the old one. Your scores, settings and unsaved work stay where they are, also if you
uninstall. If you would rather not install anything, take the zip file from the same page.

What changed in each version is in the [list of changes](CHANGELOG.md), and in the app under **Help**.

## First melody

1. `N` for a new score, then `Ctrl+Enter` to take violin and viola
2. `I`, then `5 C D E F 6 G G` and so on for 8 bars, then `Esc`
3. `G` `1` `Enter` goes back to bar 1
4. `R` `8` `M` repeats the 8 bars
5. `S` `8` `M`, type `vio`, `Enter` sends a copy to the viola
6. `T`, type `-8`, `Enter` moves it down an octave
7. `Space` plays
8. `Ctrl+S` saves

Each button at the top has its key below it. After a key that waits for another one, such as `;`, a card shows
what can follow, and you can click those too. The line at the bottom tells what your keys did.

## Keys

`F1` shows every key, and saves the list as a PDF to print. `Ctrl+K` finds any command by name and runs it.

**Preferences** are under `Ctrl+,`: the theme, score paper, size of the interface and more.

**Change keys** with `Ctrl+F1`: choose an action, press `Enter`, press the new key, press `Enter`. Toccata tells you
when a key is already used. You can start from keys that resemble MuseScore's or Sibelius's (there `Ctrl+Shift+P`
finds commands, because `Ctrl+K` is taken), reset one action or all, and export your keys to another computer.

These are the standard keys, from [`default.json`](resources/keymaps/default.json):

| Both modes | |
|---|---|
| `Space` / `Ctrl+Home` | Play or stop / go to the start |
| `Alt` or `F10` | Open the menu bar; `Alt+F`, `Alt+E` and so on open one menu |
| `Ctrl+K` / `F1` / `Ctrl+F1` | Find a command / show all keys / change keys |
| `Ctrl+,` | Preferences |
| `F2` | Show or hide the Keypad |
| `Ctrl+=` / `Ctrl+-` / `Ctrl+0` | Zoom in, out, back to normal |
| `Ctrl+Z` / `Ctrl+Y` | Undo / redo |
| `Ctrl+N` / `Ctrl+O` / `Ctrl+S` / `Ctrl+Shift+S` | New, open, save, save as |
| `Ctrl+Tab` / `Ctrl+Shift+Tab` | Next / previous open score |
| `Ctrl+W` | Close the score |
| `Ctrl+P` | Print, or save as PDF: the full score, all parts or one part |
| `Ctrl+Shift+E` | Export as MusicXML |
| `Ctrl+T` / `Ctrl+Shift+T` | Title / composer |
| `Shift+K` / `Shift+T` | Key signature (`D`, `Bb`, `F#m`), time signature (`3/4`) |
| `Shift+M` | Tempo from this bar on (`120`, `Allegro 120`; empty removes it) |
| `Alt+1` – `Alt+4` | Voice |
| `;` then a key | Markings, see below |
| `/` then a key | Repeats, clefs and the pickup bar, see below |
| `,` then a key | Lines, playing signs and text, see below |
| `Ctrl+L` / `Ctrl+Shift+K` | Lyrics / chord symbols |
| `Ctrl+I` / `Ctrl+Shift+I` | Add / remove an instrument |
| `Ctrl+Shift+C` | Concert pitch on or off |
| `Ctrl+A` | Select everything |
| `Ctrl+C` / `Ctrl+X` / `Ctrl+V` / `Delete` | Copy, cut, paste, delete the selection or note |
| `Ctrl+B` / `Ctrl+Delete` | Insert / remove bars on every staff |
| `←` / `→` | Previous / next note |
| `↑` / `↓`, with `Shift`, with `Ctrl` | Pitch by a step, a semitone, an octave |
| `Ctrl+←` / `Ctrl+→` | Previous / next bar |
| `Alt+↑` / `Alt+↓` | Staff above / below |
| `Shift` with `←` `→`, `Ctrl+←` `→` or `Alt+↑` `↓` | Select |

| Write mode (`I`) | |
|---|---|
| `A`–`G`, with `Shift` | Enter a note, add a note to the chord |
| `2`–`7` | 32nd, 16th, 8th, quarter, half, whole |
| `R` / `.` | Rest / dot, twice for a double dot (press the dot before the note) |
| `T` | The same note again, tied |
| `Ctrl+3` / `Ctrl+5` | Triplets / quintuplets on or off |
| `S` | Start a slur at the next note, and end it at the last one |
| `-` `=` `0` | Flat, sharp, natural for the next note; twice for double flat or sharp |
| `H` / `L`, `J` / `K` | Previous / next note, octave down / up |
| `Esc` | Back to edit mode |

| Edit mode | |
|---|---|
| `H` / `L`, `B` / `W`, `J` / `K` | Move by note, bar, staff |
| `G` | Go to a bar, an instrument or a rehearsal mark |
| `M` | Choose a marking to move it; again for the next one |
| `Ctrl+3` / `Ctrl+5` | Make a triplet / a quintuplet, or undo it |
| `V` | Select: every movement extends the selection until `Esc` |
| `Y`, `P`, `D` | Copy, paste, delete |
| `R`, `S`, `T` | Repeat, send to an instrument, transpose |
| `.` | Do the last action again |
| `Q` then `2`–`7`, `.` or `T` | Change the length of a note, dot it, tie it to the next |
| `-` `=` `0` | Flat, sharp, natural |

After `Y`, `D`, `R`, `S` or `T`, type a count and then `N` (notes), `M` (bars) or `A` (whole staff). With a
selection they act at once.

**Markings** go on the selection, or else on the current note. Press the same one again to remove it.

| `;` then | |
|---|---|
| `1`–`8`, `9`, `0` | *ppp* to *fff*, *sfz*, no dynamic |
| `C` / `D` | Crescendo, diminuendo |
| `S` `T` `A` `M` `F` | Staccato, tenuto, accent, marcato, fermata |
| `L` | Slur |
| `W` `P` `O` `N` `I` | Trill, short trill, mordent, turn, inverted turn |
| `G` / `H` | Grace notes before the note / with a slash or without |
| `R` | Rehearsal mark |
| `B` | Put markings back at their standard height |
| `X` | Remove dynamics, lines, slurs and signs |

| `,` then | |
|---|---|
| `8` `9` / `5` `6` | 8va, 8vb / 15ma, 15mb line |
| `P` | Pedal |
| `1` `2` `3` | Tremolo with so many strokes, on one note |
| `A` `U` `N` | Arpeggio, with an arrow up, with an arrow down |
| `G` | Glissando to the next note |
| `,` `/` | Breath mark, caesura |
| `D` `V` `H` `S` `Z` | Down bow, up bow, harmonic, stopped, snap pizzicato |
| `=` `-` `0` | Sharp, flat, natural on an ornament |
| `F` | Fingerings |
| `T` / `E` | Text above this staff / for everybody |
| `L` | Lyrics, second verse |

Lines go over the selection, or else to the end of the bar.

![The new signs, from an 8va line to a quintuplet](docs/signs.png)

**Moving a marking:** click it, or press `M`. `←` and `→` move it from note to note, `↑` and `↓` half a space up or down,
`Delete` removes it and `Esc` lets go. With the mouse, drag it. Near a note and near its standard height it snaps. Every kind
has one standard height in the whole score, and moves out only on a line where notes are in the way. `;` `B` puts the chosen
marking back, or everything in the selection.

![A dynamic is dragged below its standard height, which a dashed line shows](docs/moving-a-marking.png)

**Repeats, clefs and the pickup bar** go on the selected bars, or else on the current one. A clef starts at the current note.

| `/` then | |
|---|---|
| `R` | Repeat the selected bars |
| `[` / `]` | Start / end of a repeat |
| `X` | How often it is played |
| `1` `2` `3` / `E` | Ending / another one, such as `1, 2` |
| `S` / `O` | Segno / coda, at the start of the bar |
| `U` / `F` | To Coda / Fine, at the end of the bar |
| `D` `C` / `G` `H` | D.C. al Fine, al Coda / D.S. al Fine, al Coda |
| `T` `B` `A` `N` / `0` | Treble, bass, alto or tenor clef / no clef change |
| `P` | Pickup bar: `1` for one beat, or a length such as `3/8` |

**Grace notes:** `D E` puts two before the note, and `D+F` one with two notes. Leave it empty to remove them.

**Text** is typed in the score itself: lyrics, chord symbols, fingerings, tempos, other texts, the title and the composer.
`Enter` is done, `Esc` leaves everything as it was, and `Tab` or the arrow keys go to the next word. An empty word removes what was there.

- **Lyrics:** a space goes to the next note, `-` too but inside a word, and `_` holds a syllable for one more note. `↓` starts the next verse. `Glo-ri-a` at once, or pasted, works as well.
- **Chord symbols:** a space goes to the next beat and `|` to the next bar.
- **Fingerings:** `0`–`5`, or `p` `i` `m` `a` and `T`. A space goes to the next note, and `1+3` is for a chord.

![Lyrics typed below the notes](docs/typing-in-the-score.png)

**Transpose** (`T`) takes an interval such as `-8`, or a key such as `D` or `F#m`.

**8va lines** change what is on the page and not what sounds: the notes under an 8va line stand an octave lower.

**Transposing instruments** such as clarinet and horn show the notes that the player reads. Key signatures are typed at
concert pitch. Notes that an instrument cannot play are coloured, and **Next note out of range** (`Ctrl+K`) finds them.

Number pad, in both modes: `2`–`7` note length, `8` flat, `9` sharp, `1` natural, `0` rest, `.` dot, `Enter` tie.
The Keypad (`F2`) shows this on the screen. While it is open, `+` and `-` on the number pad turn to a second page
for moving around the score. Drag it by its top, or find **Move the Keypad to another corner** with `Ctrl+K`.

Mouse: click a note to select it, and drag or `Shift`+click to select more. In write mode, click to write a note. `Ctrl` with the wheel zooms,
and `Shift` with the wheel scrolls sideways. Everything in the toolbars is in the menus too.

## Print and exchange

**Print and PDF** (`Ctrl+P`) shows a preview. Choose with `↑` `↓` and change with `←` `→`: the full score, all parts or one
part, paper, orientation, staff size, printer and copies. `Page Up` and `Page Down` turn the page, `S` saves a PDF file and `P`
prints. All parts together become one PDF file for each instrument, in a folder you choose. A part always shows the notes its
player reads, and joins empty bars into one long rest.

**MusicXML** is how notation programs exchange scores. `Ctrl+Shift+E` exports, and `Ctrl+O` also opens `.musicxml`, `.xml`
and `.mxl` files. Toccata cannot show everything other programs can, such as drums, tremolos between two notes and septuplets. It then tells you
what it left out or changed. The other program's file is never changed.

## Easier to see and hear

**View > Theme** has Light, Dark and Follow Windows. The dark theme can show the score on dark or white paper; prints are always black on white.

Find these with `Ctrl+K`: **Larger interface** and **Smaller interface** (up to twice the size), and **High contrast**, which
follows your system until you choose. A screen reader is told the note you are on and the result of each action.

## Build it yourself

Install [pixi](https://pixi.sh), which fetches Qt and everything else. On Windows you also need the C++
tools from [Visual Studio 2022](https://visualstudio.microsoft.com/downloads/) (the free Build Tools are enough).

```bash
pixi run build
```

```bash
pixi run test
```

`pixi run start` opens the app.

## How it is organised

`src/model` holds the score, `src/files` reads and writes it, `src/commands` everything you can do to it, `src/input` lists the actions and turns keys into
commands, `src/layout` places the symbols, `src/render` paints them, `src/playback` plays, `src/platform`
hides differences between systems, and `src/app` is the window. The first five do not use Qt.

An edit never changes a score in place: it makes a new one that shares every untouched bar with the old
one. Undo simply goes back to the earlier score.

## Versions

`main` holds the newest approved version. Work on the next one happens on a branch of its own, such as `version/0.5.0`:
a milestone raises the middle number, fixes raise the last one. Each push is tested on Linux and Windows and gives a
Windows download to try, under [Actions](https://github.com/RiesGoossens/Toccata/actions/workflows/build.yml). When a version is
finished, it goes into `main` through one pull request. GitHub then gives it a tag such as `v1.0.0` and prepares a draft release
with the installer and the zip file, which the owner publishes. See the [plan](docs/PLAN.md).

## Licence

Copyright © 2026 Ries Goossens

Toccata is free software: you can redistribute it and change it under the terms of the
[GNU General Public License, version 3](LICENSE). It comes without any warranty.

The software, font and sounds that it contains have their own licences: [THIRD_PARTY.md](THIRD_PARTY.md).
