# BeyGram branding assets

The Desktop images are generated from `app_logo.png`, the launcher artwork of
the BeyGram Android app (`Beykus-Y/BeyGram`, `app/src/main/res/drawable-nodpi/
app_logo.png`). No new logo was drawn for Desktop.

`generate_assets.py` writes:

* `Telegram/Resources/art/icon*.png` and `icon256.ico` - the application icon
  with the navy background, used by the executable, taskbar and installer.
* `Telegram/Resources/art/logo_256*.png` - the transparent B mark used for the
  window icon, tray and Linux icon.
* `Telegram/Resources/icons/intro_beygram_logo*.png` - the rounded app icon on
  the login cover.
* `Telegram/Resources/icons/intro_qr_plane*.png` - the white B mark shown in
  the centre of the QR login code.
* `Telegram/Resources/icons/tray_monochrome*.svg` - monochrome tray icons.

The mark is separated from the navy background by its blue channel: the
background stays below 90, the mark is above 250, so the source antialiasing is
preserved. The tray icons are white masks because the tray code recolours them
for light and dark taskbars.

Regenerate after changing the source artwork:

```powershell
python beygram/branding/generate_assets.py
```

The generated PNGs are embedded by the style codegen (login cover, QR centre)
or by the resource file (application icon), so a rebuild is required after
regeneration.