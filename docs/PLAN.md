# Toccata: milestone plan

| | Milestone | State |
|---|---|---|
| 1 | First melody: write, repeat, send, transpose, play | Done |
| 2 | Safe to use: saving, recovery, instruments, signatures, mouse | Done |
| 3 | Keyboard complete: palette, changeable keys, Keypad, cheat sheet, accessibility | Done (f26ca22) |
| 4 | **Real scores:** adding and removing instruments, voices, triplets, slurs, dynamics, articulations, lyrics, chord symbols, tempo changes, transposing instruments, concert pitch, range warnings | Done, version 0.4.0 (fed885c) |
| 5 | **Exchange and print:** MusicXML, PDF, printing, parts. Completes the core version | Done, version 0.5.0 |
| 6 | **Interface redesign** (below) | Done, version 0.6.0 |
| 7 | **Several scores and more notation:** score tabs, repeats, pickup bars, clef changes, grace notes and ornaments | Done, version 0.7.0 |
| 8 | **Polish before 1.0:** a clean bottom line, keys on the buttons, new icons, a switch for Edit and Write | Done, version 0.8.0 |
| 1.0 | **Installer and releases** (below) | Done, version 1.0.0 |
| 1.1 | **New score fonts and marks that snap** (below) | In progress |
| 1.2 | **Missing signs and text in the score** (below) | |
| 1.3 | **Better sounds:** your own SoundFonts, and a free orchestra to download (below) | |
| 1.4 | **Faster writing:** MIDI keyboard, editing several places at once, templates, tabs that you can drag, and small wishes (below) | |
| 1.5 | **Linked parts:** change a part and the score follows, and the other way round | |
| 1.6 | **Versions and ideas:** snapshots of a score, and a shelf for loose fragments | |
| 1.7 | **Drums and guitar tabs**, with chord diagrams, bends, capo and other tunings | |
| 1.8 | **MuseScore files, first version:** open them with their fonts, and a list of what was left out | |
| 1.9 | **Instrument plug-ins:** play through VST3 instruments that you own | |
| 1.10 | **AI and MCP:** an assistant can work on your score | |
| 1.11 | **Video:** write music to a film | |
| 1.12–1.17 | **Closer to MuseScore** (below) | Proposed |
| 2.0 | **MuseScore files, complete:** they open with nothing missing (below) | Proposed |

Each milestone starts only after your go-ahead. The order can change. "Proposed" means that you have not decided yet.

# How versions work

1. Each version has its own branch from `main`, such as `version/0.5.0`. A milestone raises the middle number, fixes raise the last one.
2. Every push there is built and tested on Linux and Windows, and gives a zip to try.
3. A finished version gets one pull request, with what is new, test results and screenshots. It always has:
   - **A list of changes** in [`CHANGELOG.md`](../CHANGELOG.md), written for people who use the app. The build fails if the version has no entry.
   - **A test scenario** as a checklist: which keys to press and what should happen. I go through it in the real app first. It ends with a short check that older things still work, and with what only you can judge.
4. You try it, tick the steps that work and write remarks in a comment. Fixes go to the same branch.
5. You merge, so `main` always holds the newest version you approved.
6. GitHub then tests `main` once more and gives it a tag, such as `v1.0.0`, and prepares a draft release. You press Publish.

# After 1.0

You asked for this order on 31 December 2026. Your goal is that a MuseScore file opens in Toccata with nothing missing.

## 1.1: New score fonts and marks that snap

- **Fonts first,** because the heights for snapping depend on them. The score gets the fonts of MuseScore's standard theme: Leland for the music and Edwin for the text, both under the SIL Open Font License. Until 1.0 the text used the system's font. The sizes in `layout.cpp` are Bravura's and have to be measured again. The rest of the app keeps its own font.
- **Left and right:** a mark jumps from note to note and belongs to the note it lands on, so playback follows.
- **Height:** each kind of mark has one standard height for the whole score. Where notes are in the way, all marks of that kind on that line move out together.
- **Dragging away:** up or down in small, even steps, and pulled back close to the standard height. This is how I read your "incremental".
- **After moving,** a mark keeps its distance from the standard height. One command puts it back.
- Everything works from the keyboard too. Staccato dots, accents and ornaments stay close to their note, but can be moved.

## 1.2: Missing signs and text in the score

- **Signs:** 8va lines, tremolos, arpeggios, glissandos, accidentals on ornaments, breath marks, second verses, fingerings, playing techniques, pedal marks and quintuplets.
- **Proposed: typing in the score** instead of in a pop-up, for lyrics, chord symbols, title, composer, tempos and free text. Key, time, transpose and go to keep their window. Typing many words at once stays possible.
- **Proposed: text that snaps above bars,** for one instrument or for everybody.
- You asked for the two text features after the other updates. I suggest them here, because free text is new in 1.2 and would otherwise get a pop-up that is replaced later. If 1.2 gets too large to test at once, it becomes two versions.

## 1.3: Better sounds

- **Muse Sounds are not possible** without permission from Muse Group. Its help page says that they [cannot be loaded in other programs](https://support.musehub.com/en/articles/15070615-what-are-musesounds).
- **Possible instead:** SoundFonts that you have, and a smaller version of [VSCO 2 Community Edition](https://versilian-studios.com/vsco-community/) and [VCSL](https://github.com/sgossner/VCSL), both CC0, as an optional download. We compare them by ear first.

## 1.4: Small wishes

- **`Ctrl+Enter` in the command search** changes the key of a command.
- **Instrument names under recent files,** with the folder when two scores have the same name.
- **Key settings as a table,** with a column for each mode.
- **A double-click on a second score** opens it in a new tab. In 1.0 it opens a second window.

## 1.12 to 1.17: closer to MuseScore (proposed)

This compares Toccata 1.0 with the [MuseScore handbook](https://handbook.musescore.org/llms.txt). The lists that 1.8 gives for your own scores can change the order.

- **1.12 Score themes and big band:** themes with their own fonts, such as Finale Broadway for big band and Petaluma for jazz, both under the Open Font License. Also falls, doits, scoops and plops, slash notation and swing.
- **1.13 Page layout:** line and page breaks, spacing, headers and footers, text blocks, pictures, several movements, hidden empty staves, brackets, small staves, bar number settings, hidden and coloured items.
- **1.14 Rhythm and bars:** all tuplets, very short and very long notes, combined time signatures or one per staff, bars without metre, all barlines, repeated bars, beams and stems of your choice, gradual tempo changes.
- **1.15 Pitch and expression:** quarter tones, noteheads, unusual key signatures, the remaining clefs, articulations and dynamics, trill lines and free lines, *laissez vibrer*, cue notes, notes that cross between staves, brackets around notes, loose symbols, a player who changes instrument.
- **1.16 All instruments:** 1.0 has 19. Also signs for harp, accordion and bagpipe, figured bass and vocal range.
- **1.17 Playback and mixer:** volume, balance, reverb, mute and solo for each instrument, and sounds that change during the score.

## 2.0: MuseScore files, complete (proposed)

Ready when a set of real MuseScore files opens with an empty list of things left out. Three limits remain:

- Muse Sounds do not come along.
- Toccata draws the page itself, so spacing can differ slightly.
- MuseScore can change its file format without warning, so new versions of it need updates here.

## Not in a version yet

- **The Windows warning** (see version 1.0).

# Version 1.0: installer and releases

This comes after milestone 8.

- **`Toccata-1.0.0-Setup.exe`**, made with Inno Setup: free, and already on GitHub's Windows machines. It packs the same folder as the zip.
- Installs for the current user, so no administrator password is needed. Start menu entry, optional desktop icon, uninstaller.
- Double-clicking a `.toccata` file opens it. The app already accepts a file when it starts.
- A newer version installs over the old one. Updating and uninstalling leave scores, settings and recovery copies alone.
- **Releases:** a version tag builds everything and prepares a draft release with the installer, the zip and release notes. You press Publish.
- **What's new on GitHub:** each release shows that version's part of `CHANGELOG.md`.
- **What's new in the app:** shown once, the first time you open the app after an update, with every version since the one you had. Not after a first install. It closes with `Esc`, a screen reader reads it, and `Ctrl+K` opens it again.
- **Check in the build:** install silently, start the app, install over it, uninstall, and confirm that settings are still there.
- **Windows warning:** you decided on 31 December 2026 to leave 1.0 unsigned. The README and the release page explain the warning. What was found then:
  - Only an install from the Microsoft Store never warns. It is free, and needs an account with an identity check.
  - Any certificate still warns until many people have installed the app. Certum's for open source starts at €49. SignPath's is free, but the app must have a public release first.
- **Open Toccata first closes:** setup and uninstall ask you to close it, and never do so themselves.

# Milestone 8: polish before 1.0

You asked for this on 30 December 2026, after trying 0.7.0.

- **Only feedback at the bottom:** what your keys did, what you will write and where you are.
- **Keys are where the buttons are**, at the top. This replaces "the full set of key hints stays" in milestone 6. Moving through the score with the letter keys is in `F1` only.
- **A card with the next keys** appears a quarter of a second after a key that waits for another one. It goes to the top of the score, or to the bottom if it would cover the cursor.
- **Edit and Write** are one switch. If the window is too low for the note toolbar, the bottom line names the mode.
- **Icons** come from Lucide, under a free licence. Nothing comes from MuseScore's code or pictures.

# Milestone 7: several scores and more notation

You decided on 30 December 2026 to do both parts in one version, 0.7.0, before 1.0.

- **Tabs.** Every open score has its own undo history, place, file and recovery copy. Copied music, note length and zoom are shared.
- **No question when you open or start another score**, because nothing closes. Closing a score asks, and leaving the app asks about each unsaved score in turn.
- **A file is open in one tab only.** Opening it again goes to that tab, and saving another score over it is refused.
- **Crash recovery** offers all scores at once, or one by one.
- **File format 3.** Older versions of the app refuse these files and say so, instead of losing the repeats.
- **Left for later:** glissandos, arpeggios, tremolos, accidentals on ornaments, percussion, 8va lines, and moving tabs by dragging.

# Milestone 6: interface redesign

Source: [`design/DESIGN.md`](design/DESIGN.md) and the seven mockups next to it, written against commit f26ca22. Layout and style come from the mockups; behaviour stays as it is in the app.

## Why after milestone 5

- **Page view needs real pages.** The score now wraps to the window width. Milestone 5 has to build pages anyway for PDF and printing, so page view can reuse them.
- **The menus need contents.** Most of what belongs in Add and Format arrives in milestone 4.
- **"Print stays black on white"** can only be tested once printing exists.

Until then, milestones 4 and 5 add their commands to the action catalogue as usual. The menus and toolbars can then be built from it.

## Order of work

1. **Theme.** Dark becomes a third palette in `Theme.qml`. View > Theme offers Light, Dark and Follow Windows, and score paper can be white or dark. High contrast stays a separate switch that overrides the theme. New colours: desk, toolbar and score paper, separate from the interface's own background.
2. **Logo.** Redrawn as a vector from the mockup, in the three given colours. Used for the Windows app icon, title bar and start screen.
3. **Window layout.** The normal Windows title bar, a menu bar, a file and playback toolbar, a note toolbar, pages on a grey desk, and a status bar with a line in the mode colour. The full set of key hints stays and wraps to a second line.
4. **Floating Keypad.** Replaces the docked panel, with the same keys, pages, labels, highlighting, screen reader names and `F2`. It can be dragged and closed, remembers its position, scales with the interface and never takes keyboard focus.
5. **Restyling.** Start screen as in the mockup; palette and key settings loosely after theirs.

## How it fits the code

- Menus, toolbars and tooltips use the action catalogue and the user's own keys, so a changed key shows everywhere.
- `Theme.qml` holds all colours, and `Appearance` remembers theme, paper and Keypad position.
- `ScoreView` already takes its colours from outside. Print and PDF will always use black on white.
- The Keypad becomes its own window that refuses focus. If its remembered position is on a screen that is no longer there, it moves back into view.

## Points to watch

- **`Alt` opens menus** (`Alt+F`), but `Alt+Up`/`Alt+Down` change staff and `Alt+1` to `Alt+4` are proposed for voices. Pressing and releasing `Alt` after those must not open the menu bar.
- **Toolbars must not take focus** from the score when clicked. Every button also has a menu item, so nothing depends on reaching a toolbar by keyboard.
- **A window without focus** may be read differently by screen readers. This needs a check with Narrator.
- **Font:** the mockups seem to use Inter. I would keep the system font unless you want Inter added, after a licence check.
- **The mockups show some actions that don't exist yet**, such as "Transpose to key" and "Concert pitch". Those belong to milestone 4. I treat them as examples.

## Checks

- Every menu item, theme choice and the Keypad by keyboard alone, and by mouse.
- Typing notes still reaches the score after dragging, clicking and closing the Keypad.
- Text contrast in all palettes: at least 4.5 to 1, and 7 to 1 in high contrast.
- Interface at 100% and 200%, and in a narrow window: nothing cut off.
- PDF output is the same in every theme.
- All earlier tests on Linux and Windows, plus screenshots next to the mockups.

## What you decided (30 December 2026)

- Page view replaces the continuous view, so there is no selector.
- The rewind button is in 0.6.0.
- Score tabs are not in 0.6.0. They came in 0.7.0.
- New installations follow Windows (the default below).

After trying 0.6.0 you also decided:

- Dark keeps white score paper, with a setting for dark paper.
- A Preferences window, opened from the top menu, holds all settings, now and later.
- Every pop-up is a real window in the style of Windows 11.
- The menu bar sits inside the title bar. This replaces the normal Windows title bar in part 3 above.

## Decided later

On 31 December 2026 you approved the last three ideas from the mockups. They are in version 1.4, above. No other idea in the mockups is open.

Two other points from the list in `DESIGN.md` were settled before:
- **Number keys for recent files** exist since milestone 2. They stay unless you want them removed.
- **The cursor follows the mode colour** already.

## Questions for when it starts

1. Should page view replace the continuous view, or be a choice next to it?
2. Should Dark start with dark or white score paper? Default: dark, as in the mockups.
3. Should new installations follow Windows or start in Light? Default: follow Windows.
