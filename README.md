# Ultrahand Theme Studio
(To install download the index.html file raw and open it)
A visual theme maker for the **Ultrahand Overlay** on a modded Nintendo Switch. Click any part of a live preview to change its colour, then export a theme that's ready to copy to your SD card.

It runs in your browser, so it works on Windows, macOS, Linux, ChromeOS, and even phones and tablets. Nothing to install.

**▶ Try it:** https://zain-abbar.github.io/Ultrahand-Theme-Studio/

![Ultrahand Theme Studio](docs/screenshot.png)

## Now on your Switch too

There's also a **Switch app** that edits every Ultrahand theme setting right on the console and applies it with one button. Download `UltrahandThemeStudio.nro` [straight from the website](https://zain-abbar.github.io/Ultrahand-Theme-Studio/downloads/UltrahandThemeStudio.nro) (there's also a **Get the Switch app** button in the studio), and see [switch-app/](switch-app/) for details.

## Features

- **Live, clickable preview.** Click the logo, a menu row, a slider, the clock or anything else, and its colours open in the editor. You can also move through the preview with the arrow keys, Enter and Esc, just like on the Switch.
- **Three preview screens:** main menu, a package page and the settings page. You can also change the backdrop, zoom in, and hold the click state on screen.
- **Full colour editor:**
  - HEX, RGB and HSL inputs, plus opacity.
  - An eyedropper, in browsers that support it.
  - Recently used colours and your own saved palette.
- **Colour harmonies and contrast checks:**
  - Complementary, analogous and triadic suggestions.
  - Contrast warnings, with a "Make readable" fix.
  - **Generate matching palette**, which builds a whole theme from one colour.
- **Eight presets:** Midnight Neon, Default, Pure OLED, Sakura, Arctic, Ember, Sunset and Pocket Green.
- **Every theme setting Ultrahand reads:** all 109, in 12 groups (including notifications and the Switch 2 style colours), taken from Ultrahand's own source. Exported themes match the Switch app exactly.
- **Undo/redo with full history:** reset a single setting, revert to your last save, or duplicate a theme to make variations.
- **Auto-save:** your work is kept in the browser. **Save** (Ctrl+S) stores themes under "My themes".
- **Import:** open or paste an existing `theme.ini` to keep editing it. Settings the studio doesn't recognise are kept.
- **Light and dark mode.**

## Installing a theme on your Switch

1. Click **Export theme**. You get a `.zip` file.
2. Extract it to the **root of your SD card**. It places the theme in `/config/ultrahand/themes/`.
3. On the Switch, open Ultrahand → **Settings (+)** → **Theme**, and pick your theme.

No zip tool handy? Click **Copy INI**, paste it into a text file, and save it as `/config/ultrahand/themes/<your_theme>.ini`.

## Keyboard shortcuts

| Keys | Action |
| --- | --- |
| Ctrl/⌘ + Z | Undo |
| Ctrl/⌘ + Shift + Z, Ctrl + Y | Redo |
| Ctrl/⌘ + S | Save theme |
| ↑ ↓ | Move in the preview (click the preview first) |
| ← → | Adjust a slider in the preview |
| Enter / Esc | Select / go back in the preview |

## Running it yourself

The whole app is one file: `index.html`. Download it and open it in any modern browser. An internet connection is only used for the fonts; without one, it falls back to system fonts.

### Hosting on GitHub Pages

1. Put `index.html`, `README.md` and the `docs` folder in the repository root.
2. Go to **Settings → Pages**.
3. Under **Build and deployment**, choose **Deploy from a branch**, then pick `main` and `/ (root)`. Save.
4. After a minute your site is live at `https://<your-username>.github.io/<repo-name>/`.

## Notes

- Theme setting names follow recent Ultrahand releases. If your version doesn't recognise a setting, Ultrahand uses its own default for that one, so nothing breaks.
- The preview is a close approximation. Fonts and spacing on the Switch will look slightly different.
- Saved themes live in your browser's local storage on that device. Export a theme to keep a copy for good.

## Also by us

- [Sphaira Theme Studio](https://zain-abbar.github.io/Sphaira-Theme-Studio/): the same kind of tool for the Sphaira homebrew menu.

## Credits

Made by **Claude Pro** and **[Zain Abbar](https://github.com/Zain-Abbar)**.

## Disclaimer

This is a fan-made tool. It is not associated with, endorsed by, or affiliated with the developers of Ultrahand Overlay or Tesla Menu. Nintendo Switch is a trademark of Nintendo.
