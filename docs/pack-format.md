# Asset pack format

The game's pictures and text live in one asset pack file on the SD card, not in the app. The app refers to assets only by their index in the pack. All numbers are little-endian. Format version 1.

## Layout

| Offset | Size | Field |
| --- | --- | --- |
| 0 | 4 | Magic: `F` `M` `P` `K` |
| 4 | 1 | Version: 1 |
| 5 | 1 | Reserved: 0 |
| 6 | 2 | Entry count |
| 8 | 4 | Total file size in bytes |
| 12 | 4 | CRC-32 (IEEE 802.3, as in zlib) of every byte from offset 16 to the end |
| 16 | 16 × count | Directory: one entry per asset |
| … | … | Asset data |

### Directory entry

| Offset | Size | Field |
| --- | --- | --- |
| 0 | 1 | Type (below) |
| 1 | 1 | Reserved: 0 |
| 2 | 2 | Width in pixels (0 if not a picture) |
| 4 | 2 | Height in pixels (0 if not a picture) |
| 6 | 2 | Reserved: 0 |
| 8 | 4 | Offset of the data from the start of the file |
| 12 | 4 | Length of the data in bytes |

## Asset types

| Type | Name | Data |
| --- | --- | --- |
| 1 | Figure | Two 1-bit bitmaps, ink then halo, each `ceil(w / 8) × h` bytes |
| 2 | Scene | 2 bits per pixel, `ceil(w / 4) × h` bytes |
| 3 | Script | Scenes: pictures, text boxes and cues |
| 4 | Flight | Which scenes open and close the flight, the hero's portrait, and each fight's intro, enemy and background |

A pack holds exactly one script and one flight entry.

### Figure

Rows top to bottom, each padded to whole bytes, bit 0 of each byte is the leftmost pixel (the XBM bit order used by `u8g2_DrawXBMP`). In the ink bitmap, 1 = ink. In the halo bitmap, 1 = the figure's outline grown by one pixel. A figure is drawn by clearing the halo to paper, then setting the ink.

### Scene

Rows top to bottom, each padded to whole bytes, 4 pixels per byte, the leftmost pixel in bits 0–1. Each pixel is a level from 0 (darkest) to 3 (lightest). Scenes are shown with an ordered dither (Bayer 8×8), so they can be faded by scaling their levels.

### Script

| Field | Size |
| --- | --- |
| Scene count | 1 |
| Scene offsets, from the start of the script data | 2 × count |
| Scenes | … |

Each scene:

| Field | Size | Meaning |
| --- | --- | --- |
| Art | 1 | Entry index of the picture (a scene asset) |
| Figure | 1 | Entry index of a figure shown over it, or 255 for none |
| Light start, light end | 2 + 2 | Scene brightness in percent; 100 = as drawn |
| Backlight start, backlight end | 1 + 1 | Screen backlight in percent |
| LED color | 1 | 0 off, 1 red, 2 cyan, 3 amber, 4 white |
| LED mode | 1 | 0 steady, 1 pulse, 2 fast pulse |
| Pan start, pan end | 2 + 2 | Left edge of the visible window in the picture, in pixels |
| Effects | 1 | Bit 0 shake, bit 1 flash, bit 2 flicker |
| Box count | 1 | Text boxes, shown one after another |
| Boxes | … | Each: line count (1 or 2), then per line its length (at most 21) and its ASCII bytes (32–126) |

### Flight

| Field | Size |
| --- | --- |
| Opening scene | 1 |
| Ending scene | 1 |
| Portrait (figure entry, or 255 for none) | 1 |
| Fight count | 1 |
| Per fight: intro scene, enemy (figure entry), background (scene entry), reserved | 4 |

Scene numbers index the script's scenes. A fight's role and level come from the game's balance tables, in the same order.

## Checks

A reader rejects a pack whose magic, version, size or CRC is wrong, or whose directory, script or flight points outside the file or at an entry of the wrong type.
