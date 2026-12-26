# Ultrahand Theme Studio for Switch

Make and edit Ultrahand Overlay themes right on your modded Nintendo Switch. This is the console version of the [web Ultrahand Theme Studio](https://zain-abbar.github.io/Ultrahand-Theme-Studio/).

![Ultrahand Theme Studio on Switch](../docs/switch-app.png)

## Install

1. Download [`UltrahandThemeStudio.nro`](https://zain-abbar.github.io/Ultrahand-Theme-Studio/downloads/UltrahandThemeStudio.nro) from the website. It's rebuilt automatically whenever the app changes.
2. Copy it to `/switch/` on your SD card.
3. Open it from the Homebrew Menu. Launching through a game (holding R) gives it the most memory, but album mode works too.

## What it does

- **Every theme setting:** all 109 colours and transparency values that Ultrahand reads, in 12 groups. That includes the Switch 2 style colours and notifications.
- **Live preview:** a full-size (448×720) copy of the Ultrahand overlay. Whatever you're editing is outlined, so you can see exactly what changes. Tap anything in the preview to jump to its colour.
- **Colour editor:** hue, saturation and lightness sliders (or red, green and blue), opacity where Ultrahand supports it, and 14 quick colours.
  - Hold ZL or ZR for bigger steps.
  - Drag the sliders on the touchscreen.
  - A contrast check warns about hard-to-read text.
- **Presets:** Ultrahand default, Midnight Neon, Pure OLED, Sakura, Arctic, Ember, Sunset and Pocket Green.
- **Themes tab:**
  - **Apply to Ultrahand** saves your theme and makes it the active one.
  - Save, rename or save a copy (with the on-screen keyboard).
  - Open, apply or delete any theme in `/config/ultrahand/themes/`.
- **Undo and redo** for every change, and your work is kept as a draft if you exit.

## Controls

| Button | Action |
| --- | --- |
| L / R | Switch tab |
| D-pad / left stick | Move |
| A | Edit / select |
| B | Back / cancel |
| X | Reset to Ultrahand's default |
| Y | Apply the theme to Ultrahand |
| − or ZL | Undo |
| ZR | Redo |
| + | Exit |
| In the colour editor: ← → | Adjust (hold ZL/ZR for ×10) |
| In the colour editor: Y | Switch between HSL and RGB |

The touchscreen works too: tap tabs, rows and buttons, tap the preview to pick a colour, and drag sliders.

## Where files go

- Your themes: `/config/ultrahand/themes/<name>.ini`
- The active theme: `/config/ultrahand/theme.ini` (this is how Ultrahand applies a theme)
- The draft of your current work: `/config/ultrahand-theme-studio/draft.ini`

After applying a theme, reopen Ultrahand to see it. If the colours don't change, restart the console.

## Building

GitHub Actions builds the `.nro` automatically on every change (see `.github/workflows/switch-app.yml`). To build it yourself:

- **Switch:** install [devkitPro](https://devkitpro.org/wiki/Getting_Started) with `switch-dev` and `switch-sdl2`, then run `make` in this folder.
- **Desktop (for testing the interface):** install SDL2 development files, then run `make -f Makefile.pc` and `./uts_pc`. The desktop version uses `./sdmc/` as a pretend SD card. The keys are: arrows to move, Enter for A, Backspace for B, X, Y, Q/E for L/R, 1/3 for ZL/ZR, M for −, P for +.

Text is drawn with the Switch's built-in system font, using [stb_truetype](https://github.com/nothings/stb) (public domain).

## Credits

Made by **Claude Pro** and **[Zain Abbar](https://github.com/Zain-Abbar)**.

Fan-made. Not associated with, endorsed by, or affiliated with the developers of Ultrahand Overlay. Nintendo Switch is a trademark of Nintendo.
