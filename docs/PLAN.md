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
| Later | **Later list:** linked parts, multi-edit, MIDI input, snapshots, templates, drums and tabs, AI and MCP, video, ideas shelf, MuseScore files | |

Each milestone starts only after your go-ahead.

# How versions work

1. Each version has its own branch from `main`, such as `version/0.5.0`. A milestone raises the middle number, fixes raise the last one.
2. Every push there is built and tested on Linux and Windows, and gives a zip to try.
3. A finished version gets one pull request, with what is new, test results and screenshots. It always has:
   - **A list of changes** in [`CHANGELOG.md`](../CHANGELOG.md), written for people who use the app. The build fails if the version has no entry.
   - **A test scenario** as a checklist: which keys to press and what should happen. I go through it in the real app first. It ends with a short check that older things still work, and with what only you can judge.
4. You try it, tick the steps that work and write remarks in a comment. Fixes go to the same branch.
5. You merge, so `main` always holds the newest version you approved.
6. GitHub then tests `main` once more and gives it a tag, such as `v1.0.0`, and prepares a draft release. You press Publish.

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

## Not approved: ask before building

- **Menu items that need new features**, and a "Change its key" shortcut (`Ctrl+Enter`) in the palette.
- **Instrument names under recent files.** The app shows the folder now.
- **Table layout for key settings** with a column per mode, as in the mockup. The app now groups by mode.

Two points from this list in `DESIGN.md` are already settled:
- **Number keys for recent files** exist since milestone 2. They stay unless you want them removed.
- **The cursor follows the mode colour** already.

## Questions for when it starts

1. Should page view replace the continuous view, or be a choice next to it?
2. Should Dark start with dark or white score paper? Default: dark, as in the mockups.
3. Should new installations follow Windows or start in Light? Default: follow Windows.
