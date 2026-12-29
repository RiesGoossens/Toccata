# Toccata interface design

## For Claude Code

This is a design direction, **not a priority**. Add it to the milestone plan and show me where you put it. Don't build it yet.
My suggestion is after the core version (milestone 5) unless you see a better slot. Written against commit f26ca22.

The pictures in this folder are mockups. Take layout and style from them. Behaviour stays as the app has it now.

## Changes wanted

1. **Look like standard notation software**: title bar, menu bar, file and playback toolbar, note toolbar, page view on a grey desk, status bar with mode, position and hints (`1-editor.png`).
2. **Keypad as a floating window** instead of the docked panel (`2-write-keypad.png`). Same number pad layout, both pages, labels, highlighting, screen reader names and `F2`. It can be dragged and closed, remembers its position, scales with the interface size and **never takes keyboard focus from the score**.
3. **Dark mode**: View > Theme with Light, Dark and Follow Windows, as a third palette in `Theme.qml`. High contrast stays and still works. Offer white or dark score paper. Print and PDF stay black on white. (`6-`, `7-`)
4. **Logo**: T-note on a keycap (indigo #24204a, cream #fdf6e8, orange #e4572e) for the app icon, title bar and start screen.
5. **Start screen** restyled (`4-start.png`). Palette and key settings (`3-`, `5-`) are rough style references for screens that already exist.

## Keep

- Everything works by keyboard alone, including the new menus and toolbars.
- Blue edit mode and orange write mode.
- The full set of key hints. The mockup shortens them; wrap to a second line if needed.

## Not approved yet: ask before building

- Score tabs, rewind button, "Page view" selector and any menu items that need new features.
- Number keys for recent files.
- The mockups' score is an old screenshot, so its cursor stays blue in write mode. It should follow the mode colour.
