# Toccata

A music notation program that you can run entirely from the keyboard. Write music as fast as you can think it.

This is an early version: you can write notes, repeat them, send them to another instrument, transpose
and listen. **It cannot save yet, so closing it loses your music.**

![A melody for violin, copied to viola an octave lower](docs/screenshot.png)

## Try it on Windows

1. Open the newest successful run under [Actions](https://github.com/RiesGoossens/Toccata/actions/workflows/build.yml) (sign in to GitHub first).
2. Download **Toccata-Windows** at the bottom of the page and unzip it.
3. Run `Toccata.exe`. Windows may warn that the publisher is unknown, because the app is not signed.

## First melody

1. `I`, then `5 C D E F 6 G G` and so on for 8 bars, then `Esc`
2. `G` `1` `Enter` goes back to bar 1
3. `R` `8` `M` repeats the 8 bars
4. `S` `8` `M`, type `vio`, `Enter` sends a copy to the viola
5. `T`, type `-8`, `Enter` moves it down an octave
6. `Space` plays

The bar at the bottom of the window shows which keys you can press next.

## Keys

The full list is in [`resources/keymaps/default.json`](resources/keymaps/default.json).

| Both modes | |
|---|---|
| `Space` | Play / stop |
| `Ctrl+Z` / `Ctrl+Y` | Undo / redo |
| `←` / `→` | Previous / next note |
| `↑` / `↓`, with `Ctrl` | Pitch by a step, by an octave |
| `Ctrl+←` / `Ctrl+→` | Previous / next bar |
| `Alt+↑` / `Alt+↓` | Staff above / below |

| Write mode (`I`) | |
|---|---|
| `A`–`G`, with `Shift` | Enter a note, add a note to the chord |
| `2`–`7` | 32nd, 16th, 8th, quarter, half, whole |
| `R` / `.` | Rest / dot (press the dot before the note) |
| `-` `=` `0` | Flat, sharp, natural for the next note |
| `H` / `L`, `J` / `K` | Previous / next note, octave down / up |
| `Esc` | Back to edit mode |

| Edit mode | |
|---|---|
| `H` / `L`, `B` / `W`, `J` / `K` | Move by note, bar, staff |
| `G` | Go to bar |
| `R`, `S`, `T` | Repeat, send to an instrument, transpose |
| `Q` then `2`–`7` or `.` | Change the length of a note |
| `-` `=` `0` | Flat, sharp, natural |

After `R`, `S` or `T`, type a count and then `N` (notes), `M` (bars) or `A` (whole staff). With a
selection they act at once.

Number pad, in both modes: `2`–`7` note length, `8` flat, `9` sharp, `1` natural, `0` rest, `.` dot.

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

`src/model` holds the score, `src/commands` everything you can do to it, `src/input` turns keys into
commands, `src/layout` places the symbols, `src/render` paints them, `src/playback` plays, `src/platform`
hides differences between systems, and `src/app` is the window. The first four do not use Qt.

An edit never changes a score in place: it makes a new one that shares every untouched bar with the old
one. Undo simply goes back to the earlier score.

Third-party software and licences: [THIRD_PARTY.md](THIRD_PARTY.md).
