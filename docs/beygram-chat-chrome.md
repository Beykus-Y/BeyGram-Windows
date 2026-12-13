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
| Decorative wash, light | 7% accent over the existing surface |
| Decorative wash, dark | 12% accent over the existing surface |
| Accent line | 96 x 2 dp, centered, both ends rounded |
| Accent inset | 4 dp from the inner edge of the surface |
| Aura | 3 layers, 3 dp step, 9% light / 14% dark total opacity, clipped to the surface |

The accent line sits at the bottom of the dialog header and at the top of the
composer. The header wash and aura stay below the status row and a guard
pixel; while search or selection moves that row, the header uses the upstream
background. The composer wash is strongest at its top edge, so the two
surfaces frame the message list with the same quiet jade thread. Both surfaces use the same
helper (`Ui::BeyGram` in `ui/chat/beygram_chat_chrome`) and the same style
tokens (`beygramChromeAccent*` in `ui/chat/chat.style`).

## Fitting the existing UI

* The light or dark accent is chosen from the lightness of each surface's
  existing background, so a theme change is picked up at paint time.
* The composer accent is enabled only for chat sections, where the dialog
  header and the field form one pair. The welcome-message editor, stories
  reply field and settings shortcut composer keep their existing background.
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
* The header keeps the existing colors and their background. The pinned
  light palette's normal and active/typing status contrast remains at the
  upstream baseline (about 2.85:1 and 3.78:1); this is not an accessibility
  conformance claim. The wash no longer sits beneath this text.

## Verification boundary

The focused token, contrast, integration and offscreen Qt painter checks
are described below. They do not prove the integrated Windows UI, keyboard
interaction or appearance with a custom theme. Those require the full app.

## Future Windows verification

1. Build a Debug tree from the PR head with the repository's normal Windows
   prerequisites: run the build-reservation wait, then
   `cmake --build out --config Debug --target Telegram`.
2. Launch `out\Debug\BeyGram.exe` with a disposable profile. Use only a
   separately authorized QA account for states that need a login.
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
with a C++20 compiler, pkg-config, Qt 6 Gui and the `Telegram/lib_ui`
submodule checked out for real offscreen pixels at 1x, 1.5x and 2x. The
fixture derives token declarations from the actual styles and pinned palette.
It compiles the real painter and verifies both orientations, clipping,
transparent and narrow surfaces, gradient direction, and painter state. It
compares the old washed background with the preserved background at every
sampled header status row using the real normal/active/typing colors.

Jade is opt-in in the conversation, replies/saved sublists and scheduled
messages. The welcome-message editor, stories and settings composers and
non-conversation headers keep their existing paint. The separate comment
button keeps its original fill. Transparent surfaces do not get an opaque
accent. This focused test does not compile or launch the desktop app.
