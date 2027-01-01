# What's new in Toccata

The newest version is at the top. The keys are the standard ones; the toolbars and `F1` show yours.

## 1.2.0: The missing signs, and text in the score

**New**
- **Type where the text goes.** Lyrics, chord symbols, tempos, the title and the composer no longer open a small window: you type them in the score. A space or `-` goes on to the next note, `Backspace` at the start of a word goes back, `↓` starts the next verse, `Enter` is done and `Esc` changes nothing. You can still type or paste many words at once.
- **Text above the staff.** `,` `T` is for one instrument, such as *pizz.*, and `,` `E` is for everybody. Texts snap into place and move like the other markings.
- **A new group of keys, `,`** for lines, playing signs and text. Wait a moment after the `,` and a card shows them all. They are also in the Add menu and the search.
- **8va and 8vb lines** (`,` `8` and `,` `9`), **15ma and 15mb**, and **pedal marks** (`,` `P`). They go over what you selected. The notes keep their sound.
- **Tremolos** with one, two or three strokes, **arpeggios**, **glissandos**, **breath marks** and **caesuras**, which you also hear in playback.
- **Playing techniques**: down bow, up bow, harmonic, stopped and snap pizzicato. And **fingerings** with `,` `F`.
- **Accidentals on ornaments**: `,` `=`, `,` `-` and `,` `0` after you added a trill, turn or mordent.
- **More verses**, up to eight.
- **Quintuplets** with `Ctrl+5`, just like triplets with `Ctrl+3`.

**Changed**
- MusicXML files keep all of this, both ways. Opening one from another program leaves out much less.
- Scores you save with 1.2.0 do not open in older versions of Toccata. Older scores open as always.

## 1.1.0: Looks like sheet music, and markings that snap

**New**
- **The fonts of MuseScore's standard style**: Leland for the music and Edwin for all text in the score. Every score, print and part uses them, also the ones you already have.
- **Markings snap into place.** Dynamics, crescendos, chord symbols, lyrics, tempos and rehearsal marks have one standard height each, the same in the whole score. Where notes are in the way, all markings of that kind on that line move out together.
- **Drag a marking.** To the side it jumps from note to note, and playback follows. Up and down it goes in steps of half a space, and near its standard height it snaps back. `Esc` while you drag leaves it where it was. Articulations and ornaments stay near their note, but you can move them too.
- **With the keys:** `M` chooses a marking near you, and `M` again the next one. Then the arrows move it, `Delete` removes it and `Esc` lets go.
- `;` `B` **puts a marking back** at its standard height, or everything you selected.

**Changed**
- Text has other widths now, so lines can break at other bars than before.
- Scores you save with 1.1.0 do not open in older versions of Toccata. Older scores open as always.
- MusicXML files do not keep how far you moved a marking up or down. Its note is kept.

## 1.0.0: The first release

**New**
- **An installer.** It puts Toccata in the Start menu and needs no administrator password. A newer version installs over the old one. Your scores, settings and unsaved work stay where they are, also if you uninstall.
- **Double-click a score** to open it in Toccata.
- **What's new** shows once after an update, with everything since the version you had. Find it again under Help or with `Ctrl+K`.
- Each version has its own page on GitHub, with the installer, a zip file that needs no installation, and this list.

## 0.8.0: A calmer window

**New**
- **Every button shows its key**, just below it. You can turn this off in the Preferences: **Keys on the toolbars**.
- **A card with the next keys.** After a key that waits for another one, such as `;`, `/` or `D`, a card shows what can follow. It appears after a moment, so you don't see it when you know the keys, and it keeps away from the note you are on.
- New buttons at the top: select, copy, paste, delete, repeat, do again, send, transpose, go to, triplet, markings, repeats, key, time, lyrics and all keys.
- **One switch for Edit and Write**, at the left of the notes, with the key for the other mode beside it.

**Changed**
- The bottom of the window is one line. It tells what your keys did, what you will write and where you are. The list of keys that was there has moved to the buttons and the card.
- New, rounded icons, all in one style. The heads of the notes in the toolbar and on the Keypad stand on one line.
- Keys are drawn in a simpler way, with their text exactly in the middle.

## 0.7.0: Several scores at once, repeats and ornaments

**New**
- **Several open scores**, each in its own tab above the page. `Ctrl+Tab` and `Ctrl+Shift+Tab` go to the next and the previous one, and a click works too. Each score keeps its own undo history, place and unsaved changes, and you can copy from one to another. A dot marks a score that is not saved.
- **Close a score** with `Ctrl+W`, the × on its tab or the middle mouse button. After the last one you are back at the start screen.
- After a crash, **Recover all scores** opens everything that was not saved, each in its own tab.
- **Repeats**: `/` `R` around the selected bars, or `/` `[` and `/` `]` for the start and the end. `/` `X` plays them more than twice. First, second and third endings are `/` `1`, `/` `2` and `/` `3`.
- **Segno, coda, Fine** and the jumps that go with them, such as D.C. al Fine and D.S. al Coda. They are all under `/`, then the key shown at the bottom.
- **Pickup bar**: `/` `P`, then the number of beats, such as `1`. The bar after it is bar 1.
- **Clef changes** anywhere in a bar: `/`, then `T` treble, `B` bass, `A` alto or `N` tenor. `/` `0` removes one.
- **Grace notes** before a note: `;` `G`, then for example `D E`. `;` `H` turns the slash on or off.
- **Ornaments**: `;`, then `W` trill, `P` short trill, `O` mordent, `N` turn or `I` inverted turn.
- You hear all of this when you play the score, and it goes in and out of MusicXML files, which left it out until now.

**Changed**
- New score, opening a file and importing no longer ask to save first, because the score you were in stays open.
- When you leave Toccata, it asks about each score with unsaved changes. Cancel keeps everything open.
- Scores saved with this version do not open in older versions of Toccata. Your older files open as before.

## 0.6.0: A new look

**New**
- A menu bar in the title bar, next to the buttons for minimize and close: File, Edit, View, Add, Format, Tools and Help. `Alt` or `F10` opens it, and so does `Alt` with an underlined letter, such as `Alt+F`. Every item shows your own key for it.
- Two toolbars, for files and playback and for notes. They never take the keyboard away from the score.
- Page view: you see the pages as they will be printed, with the paper and staff size from the print page.
- **Preferences** (`Ctrl+,`, or in the Edit menu): the theme, score paper, high contrast, size of the interface, key map and Keypad in one window.
- A dark theme. It keeps white score paper, unless you choose dark paper in the Preferences. Prints and PDF files stay black on white.
- **Go to the start** with `Ctrl+Home` or the button next to play. While the music plays, it starts again from bar 1.
- Toccata has a logo, on the start screen, in the title bar and as the program's icon.

**Changed**
- Page view replaces the long score that wrapped to the width of the window. If you zoom in, the view follows the cursor from left to right too. `Shift` with the wheel scrolls sideways.
- Questions, the search for commands, all keys, changing keys and printing are windows of their own, in the style of Windows 11. You can move them, and the larger ones can change size.
- **Change keys** moved from `Ctrl+,` to `Ctrl+F1`, because `Ctrl+,` opens the Preferences.
- The Keypad (`F2`) is a small window that you can drag anywhere. It remembers its place. **Move the Keypad to another corner** (`Ctrl+K`) does it without a mouse.
- The start screen has a new style.
- The **Menu** button at the bottom is gone, because the menu bar has everything that was in it.

## 0.5.0: Exchange and print

**New**
- Print the score or save it as a PDF with `Ctrl+P`, with a preview. Choose the paper, orientation, staff size, printer and copies.
- Parts: print or save one instrument's part, or all parts at once, each in its own PDF file. Empty bars are joined into one long rest, and transposing instruments get the notes they read.
- Export as MusicXML with `Ctrl+Shift+E`, for MuseScore, Sibelius, Finale, Dorico and others.
- Open MusicXML files from other programs with `Ctrl+O`. Toccata tells you what it can't show yet and left out, such as repeats and grace notes.
- Change the title with `Ctrl+T` and the composer with `Ctrl+Shift+T`.

**Fixed**
- A tempo's name, such as Allegro, no longer gets lost when you insert bars before it or remove bars.
- The **Change keys** button on the cheat sheet works.

## 0.4.1

**New**
- The start screen shows the version you are using.
- Toccata is now free software under the GNU GPL 3.0. The licence and this list are in the download.

**Changed**
- The Windows download has the version in its name, such as `Toccata-0.4.1-Windows`.

## 0.4.0: Real scores

**New**
- Add an instrument with `Ctrl+I` and remove it with `Ctrl+Shift+I`. New: clarinet, alto and tenor saxophone, horn, trumpet, trombone and tuba.
- Up to four voices on a staff, each in its own colour: `Alt+1` – `Alt+4`.
- Triplets with `Ctrl+3`.
- Slurs: `S` while writing, or `;` `L` on a selection.
- Dynamics, crescendo and diminuendo, articulations and rehearsal marks: `;`, then the key shown at the bottom. You hear dynamics and articulations when you play. A fermata is only shown.
- Lyrics for many notes at once: `Ctrl+L`, then for example `Glo-ri-a`. One verse for now.
- Chord symbols: `Ctrl+Shift+K`, then for example `Am D7 | G`.
- Tempo changes at the start of any bar: `Shift+M`, then for example `Allegro 120`.
- Clarinet, horn and other transposing instruments show the notes the player reads. `Ctrl+Shift+C` shows concert pitch.
- Notes that an instrument can't play are coloured. **Next note out of range** in `Ctrl+K` finds them.
- Transpose to a key: `T`, then for example `D`.
- `G` also goes to an instrument or a rehearsal mark.

**Changed**
- Scores saved in this version don't open in older versions. Older scores still open here.

## 0.3.0: Keyboard complete

**New**
- Find any command by name with `Ctrl+K`.
- Change every key with `Ctrl+,`, or start from keys that resemble MuseScore's or Sibelius's. You can take your keys to another computer.
- All keys on one page with `F1`, also as a PDF to print.
- A Keypad on the screen with `F2`.
- Zoom, a larger interface and high contrast.
- Screen readers are told the note you are on and the result of each action.

## 0.2.0: Safe to use

**New**
- Save and open scores. After a crash, Toccata offers your unsaved work the next time you start it.
- A start screen with recent files, and a page to set up a new score.
- Strings, flute, oboe, bassoon, piano and voices.
- Key signatures with `Shift+K` and time signatures with `Shift+T`.
- Select, copy, cut and paste. Insert bars with `Ctrl+B` and remove them with `Ctrl+Delete`.
- Ties, double dots, double sharps and double flats.
- Do the last action again with `.`.
- The mouse: click a note to select it, drag to select more, and click to write.

## 0.1.0: First melody

**New**
- Write notes, rests and chords from the keyboard or the number pad.
- Repeat bars, send them to another instrument and transpose them.
- Listen with `Space`. Undo and redo everything.
