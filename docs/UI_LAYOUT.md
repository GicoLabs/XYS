# XYS Interface Layout — Forest Grid Specification v0.3

## Visual language
- XYS forest-green system field (#005C2A), dark-green panels (#003A1D) and emerald bars (#007E3A).
- White primary text, pale-green secondary text and leaf-green active-state accents (#96FF70).
- Heavy 3-pixel silver-gray panel outlines and separators.
- Internal inspector dividers: 2 px.
- Square geometry; no rounded-card UI.
- 16-pixel low-contrast emerald construction grid.
- All geometry is defined in integer framebuffer pixel coordinates.
- Temporary 5x7 bitmap glyphs rasterized at 2x scale (10x14 glyph, 12x20 cell).

## Main regions

Coordinates are relative to the framebuffer origin (0,0).

| Region | Geometry |
|---|---|
| System bar | x=0, y=0, width=W, height=34 px |
| Top navigation | x=0, y=34, width=W, height=27 px |
| Workspace start | y=61 px |
| Bottom status strip | x=0, y=H-22, width=W, height=22 px |
| Workspace height | H-61-22 px |
| Left navigation | x=0, width=clamp(W/6,176,240) px when visible |
| Right inspector | width=clamp(W/5,190,270) px when visible |
| Center workspace | Remaining width between visible side panels |
| Panel outlines | 3 px |
| Construction grid | 16 px pitch |

## Current 1280x800 QEMU mode
- System bar: 1280x34.
- Top navigation: 1280x27 at y=34.
- Workspace: y=61 through y=777.
- Status strip: 1280x22 at y=778.
- Left rail: 213 px.
- Right inspector: 256 px.
- Center workspace: 811 px.
- Center console inset: 14 px horizontally and 12 px vertically.
- Center workspace outline: 3 px.

## Interaction

- F1 — SYSTEM / overview.
- F2 — DEVICES.
- F3 — MEMORY.
- F4 — TOOLS / diagnostics.
- F5 — SETTINGS.
- Arrow Up/Down — change active navigation section.
- Arrow Left/Right — switch top-level sections.
- F6 — toggle right inspector visibility.
- F7 — toggle left navigation visibility.
- F8 — cycle focus between visible panels.
- F10 — open BROWZER.
- BROWZER: type a hostname (for example `example.com`) or an `http://host/path` URL, then press Enter to request a live HTTP page.
- BROWZER: local catalog search remains available; Up/Down selects local results, Enter opens the selected entry, Escape returns/back.
- BROWZER remote navigation currently supports plain HTTP only; HTTPS/TLS and full HTML/CSS rendering are not implemented.
- Console input uses a 64-byte command buffer, backspace handling and a visible cursor.
- Enter executes the current built-in command.

## Layout invariants
- Regions are computed from framebuffer dimensions, not hardcoded to 1280x800.
- Panel boundaries are integer-aligned.
- Center workspace receives all remaining width.
- Left and right sidebars have explicit min/max width clamps when visible.
- Hiding a side panel recalculates the center workspace width.
- No overlap between top bar, navigation, workspace and status strip.
- Text is rasterized into the GOP framebuffer, not firmware text mode.

## Current interaction scope
- PS/2 Set-1 keyboard polling is implemented; IRQ-driven input is not yet enabled.
- Navigation, section switching, console input and panel visibility/focus are functional.
- Mouse, USB HID, movable/resizable windows, dirty rectangles and redraw scheduling remain future work.
- XYS SHRIPT replaces the temporary bitmap font only after the user provides its design requirements.