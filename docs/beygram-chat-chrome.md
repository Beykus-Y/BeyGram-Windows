# BeyGram chat chrome

This is the first BeyGram visual identity slice: the dialog header and the
message composer. It changes only what those two surfaces paint behind their
existing content. No control, hit target, keyboard shortcut, text style or
layout constant moves.

## Tokens

| Token | Value |
| --- | --- |
| Accent, light surface | `#2A7F76` |
| Accent, dark surface | `#56C0B5` |
| Surface wash, light | 7% accent over the existing surface |
| Surface wash, dark | 12% accent over the existing surface |
| Accent line | 96 x 2 dp, centered, both ends rounded |
| Accent inset | 4 dp from the inner edge of the surface |
| Aura | 3 layers, 3 dp step, 9% light / 14% dark total opacity, clipped to the surface |

The accent line sits at the bottom of the dialog header and at the top of the
composer. The header wash is strongest at the header's bottom edge; the
composer wash is strongest at its top edge, so the two surfaces frame the
message list with the same quiet jade thread. Both surfaces use the same
helper (`Ui::BeyGram` in `ui/chat/beygram_chat_chrome`) and the same style
tokens (`beygramChromeAccent*` in `ui/chat/chat.style`).

## Fitting the existing UI

* The light or dark accent is chosen from the lightness of each surface's
  existing background, so a theme change is picked up at paint time.
* The composer accent is enabled only for chat sections, where the dialog
  header and the field form one pair. The stories reply field and the settings
  shortcut composer keep their existing background.
* The wash keeps the original background alpha; wallpaper and rounded
  composer modes keep their current shape.
* Accent geometry is centered, shrinks on narrow windows, and uses style
  pixels, so it scales with the interface scale and high DPI.
* The aura reaches 9 dp past a line inset 4 dp, so it is clipped to the
  surface: the header rectangle, or the composer's rounded rectangle at the
  radius the composer paints. Pen, brush, clip and transform are saved before
  the accent and restored afterwards, leaving the rest of the painter intact.
* Text, icons and controls keep their existing colours and positions. The
  accent is decorative and is not part of the accessibility tree.
* On the default light and dark palettes, contrast of the accent against its
  surface stays above 3:1 and text contrast stays above 12:1. The wash is
  limited so the surface keeps its quiet, low-chroma character.

## Verification status

Only a static token, contrast, painter-state, clip and geometry check was run
locally (`python3 tools/beygram/check_chat_chrome.py`). It verifies that the
aura is clipped to the rounded surface and that the painter state is saved
before the clip and restored afterwards. No Qt or Windows build was run, no
application was launched, and no visual state was verified. The repository CI
was not polled.

## Future Windows verification

1. Build a Debug tree from the PR head with the repository's normal Windows
   prerequisites: run the build-reservation wait, then
   `cmake --build out --config Debug --target Telegram`.
2. Launch `out\Debug\Telegram.exe` with a test account and confirm the
   transport profile and credentials are untouched.
3. Check light theme, dark theme and one custom cloud theme.
4. Check window widths around 380, 800 and 1440 logical pixels and interface
   scales of 100%, 150% and 200%.
5. Check normal chat, selected messages, in-chat search, reply, edit, forward,
   voice recording, write restriction, and wallpaper on and off.
6. Confirm the header and composer accent lines are centered and crisp at each
   scale, the aura stays inside the header and the rounded composer, the
   composer keeps its rounded shape, no button or field moved, tab order and
   shortcuts are unchanged, and text and icon contrast still pass the existing
   manual checks.
7. Save light and dark captures at 100% and 200%; record logical size, device
   pixel ratio and the exact commit under test.
8. The C++ geometry assertions in `beygram_chat_chrome.cpp` run as part of the
   Debug build; rerun the Python check after any token or helper change.

## Scoped painter regression

Run `python3 tools/beygram/check_chat_chrome.py` for the default token/contrast
and call-site checks. Run `python3 tools/beygram/run_chat_chrome_painter_test.py`
with a C++20 compiler, pkg-config and Qt 6 Gui for real offscreen pixels at
1x, 1.5x and 2x. The fixture derives its test token declarations from
`chat.style`. It compiles the real painter and verifies both orientations,
default palette colors, clipping, transparent and narrow surfaces, gradient
direction and preservation of the caller's paint state.

Jade is opt-in in the conversation, replies/saved sublists and scheduled
messages. The welcome-message editor, stories and settings composers and
non-conversation headers keep their existing paint. The separate comment
button keeps its original fill. Transparent surfaces do not get an opaque
accent. This focused test does not compile or launch the desktop app.
