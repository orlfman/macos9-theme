# Verified platform findings

What Plasma 6.8.3, KWin, Union, Aurorae, and Qt 6.12 can and can't draw, as
verified in this project. Each entry says how it was checked. The user's
windows2000-union `docs/DEVELOPMENT.md` has more Union 6.8.2 facts (no
outlines or box-shadows in Qt Widgets, no dotted lines, stretched
`background-image`, no `:not()`, ...).

## Step 3 spikes (2026-11-20, Claude Code)

### Union can't draw scroll bar arrows in Qt Widgets apps

Checked with `spikes/scrollbar/probe.cpp`, which asks the active style for
the rectangles of a vertical scroll bar's parts, run in the sandbox:

| Style | Extent | Up arrow | Down arrow | Groove |
|-------|--------|----------|------------|--------|
| Union (breeze, 6.8.3) | 20 | 0×0 | 0×0 | 0×0 |
| Qt Windows | 16 | 16×16 at the top | 16×16 at the bottom | 16×268 |
| Qt Fusion | 14 | 16×14 at the top | 16×14 at the bottom | 16×272 |

Union's widget style gives the arrow areas no size at all, and its CSS has
only a `scrollbar > handle` element. Platinum scroll bars need two arrow
boxes at the bottom (Smart Scrolling), so Union alone can't do them.

### A C++ QStyle draws the Platinum scroll bar pixel for pixel

`spikes/scrollbar/platinum.cpp`: a QProxyStyle over Fusion that handles
vertical scroll bars (layout in `subControlRect`, drawing in
`drawComplexControl`), with the measured colors. Compared with
`tools/compare.py diff`:

- System Folder list (`scroll-vertical-inactive.png`, bar 16×347, thumb at
  the top): **0 of 5536 px differ**.
- Applications list (`disclosure-triangles.png`, bar 16×323, thumb partway
  down): **0 of 5152 px differ**.

The top row of each bar was left out: in the Finder it's the list header's
bottom line. Getting there took three fixes, all now in the code: the
thumb's right shadow starts one row below its top, every grip highlight
line starts with an `#EEEEEE` pixel, and the track (with its two shadow
rows) starts one row below the bar's own top edge.

Not checked yet: pressed arrow and dragged thumb against their captures
(colors are in the code from REFERENCE.md), horizontal bars, the inactive
bar, and real widgets in a running app.

### Aurorae can't do Platinum title bars

Read in `/usr/share/kwin/aurorae/aurorae.qml` (KWin 6.8.3): the title is a
`Text` item with `elide: Text.ElideRight` drawn over a fixed `FrameSvg`
background. So an Aurorae theme can't stop the pinstripes around the title,
squeeze a long title, or drop the title when it doesn't fit (all captured in
group 1); it would run the stripes under the text or show "…".

### A C++ title bar is pixel exact

`spikes/titlebar/titlebar.cpp` draws the frame, the 1 px drop shadow, the
close / zoom / collapse boxes (13×13, etched, 9×9 diagonal gradient
`#99`→`#FF` in 2 px steps) and the etched pinstripes with plain QPainter, as
a KDecoration3 plugin would. Title text and icon left out (no Charcoal).

- Mac OS window (`window-document-active.png`, 417 px wide): left of the
  title **0 of 3440 px**, right of it **0 of 3500 px** differ.
- Narrow long-title window (`window-long-title.png`, 289 px wide): left
  **0 of 920 px**; right **2 of 980 px**, both at the top of the drop-shadow
  column, where whatever is behind the window shows (white there, desktop
  in the spike). Same layout rules, so they aren't tuned to one width.

Layout rules found: boxes 4 px in from the left/right window edges and 4 px
down; pinstripes 6 white + 6 `#777777` rows, each gray row shifted 1 px
right; stripes start 5 px after the close box and end 5 px before the zoom
box; zoom and collapse boxes 3 px apart.

Not checked yet: the inactive title bar, pressed boxes, the title text
(font, condensing, dropping), the collapsed window, and the KDecoration3
plugin itself (the windows2000-union decoration shows the plugin side
works on 6.8).

### Not evaluated

Kvantum isn't installed here; it wasn't tested.

## Decoration plugin (2026-11-20, Claude Code)

### Wayland windows can't be shaded, so the collapse box is the minimize button

A probe in the plugin logged `window()->isShadeable()` as `0` for a Wayland
window in the nested KWin 6.8.3, so KDecoration never shows a Shade button
(layout letter `L`) there; the collapse box was missing in both the test
window and KWrite. The plugin draws both the Shade and the Minimize button
as the collapse box, and the Mac layout is `ButtonsOnLeft=X`,
`ButtonsOnRight=AI` (zoom, collapse). It looks identical; clicking it
minimizes instead of rolling the window up. Not checked: X11 apps, where
shading works.

### KWin's decoration preview: no button layout, no shadow, 1 px smaller

`org.kde.kwin.private.kdecoration` (used by `dev/decoration.qml`) has no
button layout setting (the `Settings` type exposes only `bridge`, `settings`,
`borderSizesIndex`) and ignores the sandbox kwinrc, so previews use KDE's
default buttons. It doesn't draw the drop shadow (the compositor does), and
a 416×246 item came out 415×245. Use it for inactive and pressed states;
check layout and shadow in the nested KWin (`dev/kwin-test.sh`,
`dev/app-test.sh` with `M9_DECORATION=platinum`).

## Menus in the Qt style (2026-11-21, Claude Code)

### QMenu honors contents margins, combo popups fill their items

- `QMenu` lays its items inside `PM_MenuPanelWidth` plus the widget's
  contents margins, so `setContentsMargins(0, 0, 1, 1)` makes room for the
  1 px drop shadow, and `WA_TranslucentBackground` keeps the shadow's two
  outer corners see-through. Forcing a QMenu narrower than its items with
  `setFixedWidth` does not relayout them (they overflow the frame); natural
  width is correct.
- `QComboBox`'s popup list (`QComboBoxPrivateContainer`, with
  `SH_ComboBox_Popup`) paints each item through a delegate that first fills
  it with the palette's window color, then calls `CE_MenuItem` with the
  combo box as the widget. A frame painted behind the list gets covered, so
  the style draws each item's slice of the bevel itself, knowing first and
  last item from the list's viewport height. The list view is created after
  its container is polished.
- Qt hides shortcuts in context menus by default on this platform
  (`QAction::isShortcutVisibleInContextMenu`); tests set it per action.

### Qt Quick apps follow the widget style (2026-11-21, Claude Code)

- KDE's platform theme picks the Qt Quick Controls style from
  `kdeglobals` `[KDE] widgetStyle`: `org.kde.union` when it is Union,
  otherwise `org.kde.desktop` (qqc2-desktop-style), which draws buttons,
  check boxes, radios, sliders, progress bars, fields, spin boxes, combo
  boxes, tabs, scroll bars and tool buttons through the application's
  QStyle. With `widgetStyle=Platinum`, System Settings and other Kirigami
  apps get the Platinum controls (checked in the sandbox: `kcm_mouse`,
  `kcm_style`, `dev/kirigami.qml`, `dev/gallery.qml`).
- Not drawn through the QStyle there: Qt Quick menus and tooltips (their
  own rounded panels with shadows), switches, Kirigami cards and the
  inline message's frame. `dev/run.sh` used to write `widgetStyle=Union`
  even with `QSTYLE=Platinum`, so Qt Quick apps in the sandbox and in the
  first live tests used Union; fixed 2026-11-21.
- Qt tooltips (`QTipLabel`) take `WA_TranslucentBackground` from
  `polish()`, and `SH_ToolTip_Mask` = 0 keeps the window unmasked, so a
  rounded balloon's corners stay see-through.

## Plasma (2026-11-21, Claude Code)

### What a top panel, the global menu and a global theme do

- A top panel touching the screen edges loses its top, left and right
  borders, so a panel background can't draw a white top row or rounded
  ends: the white row lives in the center piece (exact only at 20 px), and
  the ends are drawn by our own plasmoid (`platinum.menubarpiece`).
  On taller bars the widget widens both corners, anchors their bottom two
  rows to the bevel and repeats the divider grip. The desktop shell adds
  end padding to thick panels even when theme margins are zero. The end
  pieces offset their artwork into that padding (finding 23).
- Plasma gives panel applets the panel's full height; the panel
  background's margin hints didn't move them off the bottom rows. An open
  global menu title therefore draws the bar's black line itself.
- The global menu (`org.kde.plasma.appmenu`) draws titles with
  `widgets/menubaritem` and colors non-resting titles with the theme's
  highlighted text color; apps only hand their menus over while `kded6`'s
  appmenu module runs. A Plasma style's own `colors` file changes Plasma's
  colors without touching apps (used for white-on-`#333399` titles while
  apps keep the `#CCCCFF` text selection).
- Applying a global theme (`plasma-apply-lookandfeel`) writes its values
  into `~/.config/kdedefaults/` and clears the user's own overrides;
  startplasma puts that folder on `XDG_CONFIG_DIRS`. Of the decoration
  group only `library`, `theme` and `NoPlugin` are applied: the button
  order (`ButtonsOnLeft` / `ButtonsOnRight`) must be written by the
  installer. `xrdb` fails without X11 (harmless).
- Menus opened from the global menu sit 1 px below the bar's black line and
  1 px right of the title (Mac OS 9: on the black line, aligned); placed by
  Plasma, not reachable from the style.
- A bottom panel picks the `south-` elements of `widgets/panel-background`
  (falling back to the unprefixed ones), so the menu bar and the dock can
  look different with one Plasma style. The dock's apps (icontasks) also
  get the panel's full thickness, so the task frames carry their own inset
  (transparent margins inside the frame) to stay off the dock's border.
- `plasma-apply-lookandfeel` only sets a widget style Qt can find: on a
  first install the login script that adds our plugin folder hasn't run
  yet, so `install.sh --apply` passes `QT_PLUGIN_PATH` to it. Without a
  display it aborts (the install test uses `QT_QPA_PLATFORM=offscreen`).
- `systemctl --user` reaches the real user session even inside a private
  D-Bus session; tests need their own `XDG_RUNTIME_DIR` and a stand-in.


## Installing and undoing (2026-11-21, Claude Code, from Codex's audit)

- Applying a global theme with kded6 running makes Plasma's GTK sync
  (kded `gtkconfig`) rewrite `~/.config/gtk-3.0/{gtk.css,colors.css}`,
  `gtk-4.0/colors.css` (and `gtk.css`, `window_decorations.css`,
  `assets/` where present), `xsettingsd/xsettingsd.conf` and
  `~/.gtkrc-2.0`. Seen in `dev/test-install-live.sh`. Copying the files
  back doesn't make it sync again (no KConfig change notification); a
  re-login does.
- plasmashell writes its panel layout
  (`plasma-org.kde.plasma.desktop-appletsrc`) from memory, including when
  it quits. A layout file restored while it runs can be overwritten, so it
  has to be stopped first. `kquitapp6 plasmashell` stops it over the
  session bus. Restarting it rebuilds the restored panels on their
  screens, two screens included (live test).
- Plasma's scripting API puts a `new Panel` on screen 0. Moving it to
  another screen means setting `lastScreen` in the layout file while the
  shell is stopped.
- `libkdecorations3.so.6` keeps its soname across 6.x releases, so a
  decoration built for one version would still load into another. The
  login script compares the resolved library files with the ones it was
  built against and leaves the decoration off the plugin path when they
  differ.
- Qt's own styles don't swap a scroll bar's page and arrow parts when it's
  reversed (`invertedAppearance`, `upsideDown` in the option): clicking
  the track moves the thumb away from the click. Right-to-left horizontal
  bars aren't `upsideDown` at all; Qt mirrors them with `visualRect`.
- Qt sets `State_KeyboardFocusChange` only when focus moves by a real Tab
  key event (or a shortcut), not on `setFocus(Qt::TabFocusReason)` alone.
  Fusion draws no `PE_FrameFocusRect` for push buttons (its bevel does
  that), so a style that replaces the bevel has to draw it in
  `CE_PushButton`.

## Qt Quick style spike (2026-11-21, Claude Code)

Step 1 of PLAN.md "Plan: Qt Quick menus, tooltips and switches", in
`spikes/qtquick/`, sandbox only (`dev/run.sh`, software Qt Quick renderer,
and System Settings in the nested KWin). Qt 6.12, qqc2-desktop-style and
Kirigami 6.32.

- **Loading.** A style module with `import org.kde.desktop 1.0` in its
  `qmldir` and four overrides (`ToolTip`, `Menu`, `MenuItem`,
  `MenuSeparator`) loads; every other control is KDE's (a button's
  background is KDE's `KQuickStyleItem`). KDE's platform theme leaves an
  already-set `QT_QUICK_CONTROLS_STYLE` alone. System Settings runs with
  it (module loaded, no QML errors).
- **Kirigami needs the link.** Kirigami looks for
  `kf6/kirigami/platform/<style name>.so`. Without one it falls back to
  its basic theme: the colors come from the palette, but link, negative,
  positive, focus and hover colors are Breeze's, and the Complementary set
  is wrong (white instead of #333333). With `Platinum.so` linked to
  `org.kde.desktop.so`, all seven color sets and the units are identical
  to KDE's style.
- **Menus match the widget menus pixel for pixel.** A Qt Quick menu drawn
  through our C++ item (QQuickPaintedItem calling the QStyle) equals a
  widget `QMenu` with the same rows in 16,376 of 16,380 pixels, with the
  first and with the last row selected; the other 4 are see-through
  shadow corners in both. What it took:
  - the row's place passed to the style on `QStyleOption::styleObject`
    (`_platinum_first`, `_platinum_last`, `_platinum_combo`,
    `_platinum_shortcuts`), read only when there's no widget;
  - the menu's shortcut column (its widest shortcut) added to every row,
    as `QMenu` does;
  - each row painting its slice of the menu panel first, so text blends
    with the same pixels (on a transparent item it's antialiased
    differently);
  - `Menu.delegate` overridden too: KDE's `Menu` makes rows for actions
    and submenus with its own `MenuItem` (the same pattern as the combo
    box's pop-up);
  - the menu's height from its rows: KDE's list adds 1 px.
- **Following the app's style at run time** took two things:
  - `QApplication::setStyle()` tells only widgets (`QEvent::StyleChange`).
    One hidden, never shown `QWidget` hears it for all items.
  - KDE's parts are never replaced, only hidden with `opacity: 0` through
    a `Binding` (our item sits next to them). Qt hides an item it takes
    out of a control and doesn't show it again when it's put back. A
    `Binding` on `visible` doesn't work either: `visible` reads false
    while the pop-up is closed, and that's the value it restores.
  With both, switching to Fusion brings KDE's look back and switching back
  brings Platinum's, in a running app.
- **A plain Qt Quick app** (`QGuiApplication`, with or without KDE's
  platform theme) opens normally with the style set; it has no QStyle, so
  our items stay off and it looks as with KDE's style.
- **Captures.** Menus opened at the window's center whatever position was
  asked (`popupType` read back as 0), so the comparison finds the menu by
  its pixels in a window big enough to hold it.

## The Qt Quick Controls style (2026-11-21, Claude Code)

From building `style/quick` (PLAN.md "Plan: Qt Quick menus, tooltips and
switches", steps 2-5 and 7):

- **Inventory** (`dev/quick-inventory.qml`, before the style): wrong and
  visible were the menu bar, menus, the combo box's list, switches (also
  in list rows), the range slider, the dialog frame and the drawer edge.
  Already right: buttons, check boxes, radios, the closed combo box, group
  boxes, frames, and list selection (#CCCCFF with black text from the
  color scheme, as `dialog-file-open.png`). The busy indicator, page
  indicator and round button have no Mac OS 9 counterpart. Kirigami's own
  cards, inline messages and drawer highlight keep Kirigami's shapes.
- **KDE's ComboBox makes its list even when a derived type replaces
  `popup`**: both lists exist and the rows register with KDE's. So the
  style restyles KDE's list (as the Menu override does) and only replaces
  the rows (`delegate`).
- **Qt Quick menus size a row to the list only while the row has no width
  of its own**; binding a width stops that for good (and a Binding gives
  back a stale width when it ends).
- **A Binding element on a pop-up's `y` doesn't give the original binding
  back** when it ends (KDE's list stayed over the button after switching
  to Fusion); one `Qt.binding` that covers both looks does.
- **The widget tooltip's geometry** (`QTipLabel`): margin 1 +
  `PM_ToolTipLabelFrameWidth` on each side, a 1 px indent, and 1 px more
  width; text left-aligned in `QToolTip::font()` and `ToolTipText`. Drawn
  that way by our item, the Qt Quick tooltip equals the widget one. KDE's
  tooltip fades in (`enter` transition), so a shot right after opening it
  is still see-through.
- **quickshot's never-shown window has a 0x0 pop-up layer**, so menus and
  combo lists placed themselves at the window's center. Showing the window
  on the offscreen platform fixes it.
- **Pop-ups in a real session**: `popupType` reads 0 in a real Wayland
  window too, so Qt Quick menus, lists and tooltips are drawn inside the
  app's window unless an app asks for `Popup.Window`. A pop-up window gets
  its grab on Wayland only for an input event ("Failed to create grabbing
  popup ... has received input" otherwise, KDE's style as well), so tests
  open it from a real click (`dev/build/fakeinput`). Opened that way, a
  Platinum menu window draws its frame and shadow with see-through
  corners, but lands at the window's corner rather than where asked.
- **qInfo goes to the journal** when stderr isn't a terminal; tests that
  read Qt's own lines (`QtQuick style: ...`) set `QT_FORCE_STDERR_LOGGING=1`.
- **Switches stay switches**: with the Platinum style, Space still toggles
  `Switch` and `SwitchDelegate`, and screen readers get the same role and
  state as with KDE's style (`dev/quickkeys.cpp`).
- **Dialogs, drawers, range sliders** (2026-11-21): KDE's Qt Quick dialogs
  use the View colors, so their body is white, like the captured Mac OS 9
  dialogs; the plain modal frame (measured, `PE_PlatinumModalFrame`) fits
  them since an in-window dialog can't be dragged. The style draws the
  slider's groove and thumb only when `subControls` asks (QSlider asks for
  both), so a range slider gets one groove and two thumbs; KDE's hidden
  handles, given the thumb's size and the groove's 3 px inset as padding,
  sit exactly on the drawn thumbs. Qt's `RangeSlider` has a FINAL
  `horizontal` property (a derived type can't declare one). A drawer with
  its `enter` transition removed stays at position 0; tests set `position`.
- **The session keeps the login script's environment** (finding 49):
  Plasma's shell, KRunner and terminals started at login still name the
  Platinum Qt Quick style after uninstall, and a Qt Quick app started from
  them fails ("module Platinum is not installed") until the next login.
  uninstall.sh therefore leaves a pass-through module (just `import
  org.kde.desktop 1.0`) and Kirigami's link, removed by a one-shot login
  script at the next login.
- **A Binding element's `value` is evaluated even while `when` is false**;
  guard it, or it reads (and loops with) bindings of the look it isn't
  driving. While an app's style changes, our items flip one by one, so a
  value that reads rows also checks each row's own state. KDE's Menu still
  logs one binding loop of its own then (its list width), harmlessly.
- **sha256sum -c fails on an empty list**; a copy with no files has one
  (finding 50). The check compares the copy's files with the list instead,
  which also catches a list cut short.
- **Keyboard focus on sliders**: the Platinum slider showed none (widgets
  included), and a ring around the thumb would be cut off (the thumb fills
  the slider's height). Two #6666CC lines beside the focused thumb show it,
  also on Qt Quick sliders (KDE's bridge passes keyboard focus) and on each
  range slider handle (finding 52).
- **QComboBox's list width** (finding 53): the wider of the button and the
  combo box's width hint (its widest item text through `CT_ComboBox`), not
  the rows' own width. The Qt Quick list now asks the style the same way.
- **sha256sum escapes names** with a backslash or line break: a `\` before
  the line, `\\` and `\n` in the name (finding 57).
- **The pass-through after uninstall** (findings 54-56, 58) goes only where
  nothing is: not over a file or folder of the user's at the module's
  place, its login script under a free name, Kirigami's link only if none
  is there (and only a link it made is removed at the next login). A dry
  run counts what the real run will remove as free, unless something is put
  back there.

## GTK 3, GTK 4 and libadwaita discovery (2026-11-23, Antigravity / Gemini 4 Neon)

Verified in disposable `HOME` + `XDG_*` + private `dbus-run-session` runs via
`dev/gtk-discovery.sh broadway` (`dev/build/gtk-discovery-broadway.bT4yG8`) on
GTK 3.24.52, GTK 4.24.1, libadwaita 1.10.0, and `kde-gtk-config` 6.8.3.

- **Disposable isolation & `dconf`:** `HOME` and all `XDG_*` directories must
  be exported **before** launching `dbus-run-session` so `dconf-service` writes
  to `$XDG_CONFIG_HOME/dconf/user` instead of the user's real home. Verified
  write/readback (`DiscoveryDconf` -> reset `'Adwaita'`) inside the disposable
  home (`isolation.log`).
- **Named theme lookup & CSS precedence:**
  - Both GTK 3.24.52 and plain GTK 4.24.1 load named themes from
    `$XDG_DATA_HOME/themes/<Name>/gtk-{3,4}.0/gtk.css` via `gtk-theme-name` in
    `$XDG_CONFIG_HOME/gtk-{3,4}.0/settings.ini` (`DiscoveryIni` -> `#112233` /
    `#11aa33`), with zero CSS errors. (`$HOME/.themes/` also loads, though GTK
    4 logs a deprecation message.)
  - Unmodified libadwaita 1.10.0 (`AdwApplication`) forces `gtk-theme-name` to
    `Adwaita-empty` and ignores named themes completely (`#probe` and
    `#ind-theme` stay stock `#000006`).
  - Layer precedence verified on all three stacks with independent indicators
    (`#ind-theme`, `#ind-app`, `#ind-user`) and a competing `#probe` color:
    `user gtk.css` (`PRIORITY_USER` 800, `#abcdef`) > diagnostic app provider
    (`PRIORITY_APPLICATION` 600, `#654321`) > named theme (`PRIORITY_THEME`
    200, `#112233` on GTK 3 and plain GTK 4; not loaded on libadwaita).
  - Under `GdkBroadwayDisplay`, `settings.ini` drives named themes while
    GSettings `org.gnome.desktop.interface gtk-theme` and X11-only
    `xsettingsd.conf` are ignored on cold launch.
- **What `kded6` (`gtkconfig` 6.8.3) writes on select & global-theme reapply:**
  - `org.kde.GtkConfig.setGtkTheme` writes `gtk-theme-name` to five stores:
    `gtk-3.0/settings.ini` (`0600`), `gtk-4.0/settings.ini` (`0600`),
    `~/.gtkrc-2.0`, `xsettingsd/xsettingsd.conf`, and GSettings
    `org.gnome.desktop.interface gtk-theme` (in `$XDG_CONFIG_HOME/dconf/user`).
  - `kded6` creates regular files (no symlinks) for `gtk-3.0/{gtk.css,colors.css}`
    and `gtk-4.0/{gtk.css,colors.css}` containing `@import 'colors.css';` and 84
    `@define-color *_breeze` definitions (no generic selector or libadwaita
    `@window_*` overrides). Both GTK 3 and plain GTK 4 load `DiscoveryKde`
    cleanly while unmodified `AdwApplication` remains unaffected (`Adwaita-empty`,
    stock `#000006`).
  - Reapplying `platinum.desktop` (`plasma-apply-lookandfeel -a platinum.desktop`,
    with no synthetic `KGlobalSettings.notifyChange` signal) updates `colors.css`
    directly to Platinum colors (`#b1b1b1`, `#cc0000`, `#dddddd`) while
    preserving `gtk-theme-name=DiscoveryKde` in all five stores. When a user
    `gtk-4.0/gtk.css` already exists, `kded6` preserves its existing rules and
    appends `@import 'colors.css';` (and syncs `WhiteSur-lavender` /
    `macOS-cursors` across GTK 3/4/2/`xsettingsd` on the second reapply once
    `kdedefaults/` exists).
- **Live preference delivery & toolkit CSS limits:**
  - Even on `GdkBroadwayDisplay` without a Wayland portal, a running
    `AdwApplication` receives live `org.gnome.desktop.a11y.interface high-contrast`
    GSettings changes (`adw_hc` and `gtk-interface-contrast` toggled `0 -> 1 -> 0`
    with immediate `notify` callbacks), while `adw_sys_cs=0` and `adw_sys_acc=0`
    (accent stayed `blue` / `rgb(53,132,228)`).
  - Verified CSS boundaries on installed toolkits: GTK 3 `GtkEntry`/`GtkTextView`
    and GTK 4 `GtkTextView` ignore `border`/`outline`/`box-shadow` on `selection`
    (no hollow Mac OS 9 inactive selection outline via CSS); GTK 4 removed
    scrollbar steppers (`-GtkScrollbar-has-backward-stepper` is a parser error);
    GTK 3 rejects `@media (prefers-contrast: more)` (`unknown @ rule`);
    `AdwAccentColor` is fixed to 9 discrete enum values.
- **Native Wayland (`GdkWaylandDisplay`), dual Settings portals & live updates (verified in user terminal via `dev/gtk-discovery.sh plasma`, `dev/build/gtk-discovery-plasma.Qn9Pwd` — 38/38 PASS, 0 FAIL, 0 BLOCKED; initial discovery in `dxtZOy`):**
  - **Primary theme store on Wayland is GSettings, NOT `settings.ini`:** On
    `GdkWaylandDisplay`, GTK 3.24.52 and plain GTK 4.24.1 read
    `org.gnome.desktop.interface gtk-theme` from GSettings (whose schema default
    is `'Adwaita'`), completely overriding `gtk-{3,4}.0/settings.ini` when only
    `settings.ini` is edited (`theme=Adwaita` for `DiscoveryIni` in
    `settings.ini` alone; `theme=DiscoveryGSettings` -> `#223344`/`#22bb44` when
    set via GSettings alone). Under `GdkBroadwayDisplay` the reverse holds
    (`settings.ini` wins, GSettings is ignored). `kded6`'s
    `org.kde.GtkConfig.setGtkTheme` writes **both** GSettings and
    `settings.ini`/`.gtkrc-2.0`/`xsettingsd.conf`, so both GTK 3 and plain GTK 4
    load `DiscoveryKde` (`#123456`/`#1188ee`) on Wayland and survive
    `plasma-apply-lookandfeel -a platinum.desktop`. (Critical for Milestone 6:
    `uninstall.sh` MUST restore GSettings `org.gnome.desktop.interface gtk-theme`,
    not only `settings.ini`!)
  - **Dual Settings portal backends (`kde;gtk;`):** With
    `dbus-update-activation-environment WAYLAND_DISPLAY XDG_CURRENT_DESKTOP QT_QPA_PLATFORM`,
    both `org.freedesktop.impl.portal.desktop.kde` and
    `org.freedesktop.impl.portal.desktop.gtk` activate cleanly and own their bus
    names. `kde` supplies `org.freedesktop.appearance` `color-scheme` (`2` light
    for Platinum, `1` dark for BreezeDark), `accent-color` (`(0.8, 0.8, 1.0)` =
    `#CCCCFF` from `Platinum.colors` `[Colors:Selection] BackgroundNormal`), and
    `reduced-motion` (`0`), with no `contrast` key. `gtk` supplies `contrast`
    (`0` / `1` from GSettings `org.gnome.desktop.a11y.interface high-contrast`)
    plus `org.gnome.desktop.interface` and `org.gnome.desktop.a11y.interface`.
    The frontend `org.freedesktop.portal.Desktop` merges all four
    `org.freedesktop.appearance` keys cleanly (`portal.log`).
  - **Live preference delivery on already-running Wayland apps:**
    - `AdwApplication` (`watch-plasma-adw.log`): reports `adw_sys_cs=1`,
      `adw_sys_acc=1`. Under Platinum, `xdg-desktop-portal-kde`'s `(0.8, 0.8, 1.0)`
      maps to **`ADW_ACCENT_COLOR_PURPLE` (enum `7`, `rgb(145,65,172)` / `#9141AC`)**.
      Switching KDE color scheme `BreezeDark` ↔ `Platinum` (`plasma-apply-colorscheme`)
      flips `adw_dark` `0 → 1 → 0` and accent `purple(7) → blue(0) → purple(7)` live;
      toggling GSettings `high-contrast` flips `adw_hc` `0 → 1 → 0` live; calling
      `setGtkTheme` leaves `AdwApplication` untouched (`Adwaita-empty`).
    - Plain GTK 4 (`watch-plasma-gtk4.log`): receives live
      `gtk-interface-color-scheme` (`3 → 2 → 3`), `gtk-interface-contrast`
      (`1 → 2 → 1`), and `gtk-theme-name` (`DiscoveryKde → DiscoveryGSettingsLive`,
      `#123456 → #334455`) without restarting.
    - GTK 3 (`watch-plasma-gtk3.log`): `prefer_dark` remained `0` across all
      poll rows including `BreezeDark` (measured GTK 3 limitation: GTK 3.24.52
      does not map `org.freedesktop.appearance color-scheme` to
      `gtk-application-prefer-dark-theme`). Toggling GSettings `high-contrast`
      automatically switches a running GTK 3 app live to `HighContrast`
      (`#probe=#272c2e` in `Qn9Pwd`; `#929595` when `:backdrop` in `dxtZOy`)
      and back to `DiscoveryKde` (`#123456`); calling `setGtkTheme` switches
      live to `DiscoveryGSettingsLive` (`#334455`/`#33cc55`) and back to
      `DiscoveryKde` (`#123456`/`#1188ee`).
  - **FFmpeg Converter GTK (`dev/shots/gtk-discovery-ffmpeg-plasma.png`):**
    Launched cleanly on Wayland in light mode with zero breakage from KDE's
    `gtk-4.0/{gtk,colors}.css`. Distinguish the manager accent from rendered
    button pixels and active theme: `AdwStyleManager` reported
    `ADW_ACCENT_COLOR_PURPLE` (`enum=7`, `rgb(145,65,172)` / `#9141AC`), while
    the insensitive "Convert" button fill at `(900, 620)` rendered as
    `#C69ED3` (alpha-blended over the light `#FAFAFB` surface). In `Qn9Pwd`,
    FFmpeg launched after Step 5 had switched GSettings `gtk-theme` to
    `DiscoveryGSettingsLive` (which stock libadwaita ignores via
    `Adwaita-empty`); post-fix `session.sh` adds Step 6 to restore
    `DiscoveryKde` before launch, logs exact active settings, and records KWin
    window identity (`ffmpeg-window.log`). Note: FFmpeg's log contains an
    AT-SPI registry critical in the minimal virtual session, so accessibility
    behavior remains unverified.
  - **Virtual KWin renderer note:** Under `kwin_wayland --virtual`
    (`kwin_scene_opengl`), `AdwApplicationWindow` hit Wayland `Error 71` with
    GTK 4's default `radv` Vulkan renderer before running via `g_application_run()`
    + `GSK_RENDERER=cairo`; running `AdwApplication` through `g_application_run()`
    with `GSK_RENDERER=cairo` ran all trials cleanly.

In the 2026-11-23 re-test after the GTK discovery repairs, the second
Platinum reapply preserved the existing GTK 4 user rule and imported
KDE's generated colors. Cold launches of plain GTK 4 and Adw with the
resulting CSS both rendered the user marker as `#AA4499` and the marker
using `@error_color_breeze` as `#CC0000`. See the `kde-reapplied-user`
rows in `dev/build/gtk-discovery-plasma.celTLF/results.log` and
`dev/build/gtk-discovery-broadway.5RQc7I/results.log`.

## GTK 3.24 CSS engine behaviors (2026-11-23, Antigravity Gemini 4 Neon)

Verified during Milestone 2 and Milestone 3 Batch 1 (`gtk/Platinum/gtk-3.0/gtk.css`):

- **`border-image` ignores CSS `fill` and paints over `background-image`:** GTK 3.24.52 does not fill the center region of a `border-image` even when `fill` is specified; fill interiors with `background-color` + `background-clip: padding-box` while keeping outer corner cut-outs transparent. Because `border-image` paints *above* `background-image` on the same node, an opaque right-cap `border-image` (such as Platinum's pop-up button) hides any `background-image` on `button.combo`; placing the non-stretched 14×10 double-arrow PNG on the child `combobox button.combo arrow` node paints it cleanly on top at any natural height.
- **`GtkTreeView` `:selected:backdrop` requires a property change on `treeview.view:backdrop`:** In GTK 3.24.52, if `treeview.view:backdrop` computes the exact same style values as `treeview.view` (or is absent), GTK treats the `:backdrop` transition on `treeview.view` as a no-op and does not invalidate the cached transient row style for `treeview.view:selected:backdrop`, leaving selected rows in their active `#CCCCFF` color. Changing a non-intrusive property on `treeview.view:backdrop` (e.g., `border-color: #999999;` vs `@platinum_shadow` `#888888`, while the visible frame belongs to `scrolledwindow.frame`) forces invalidation so `treeview.view:selected:backdrop` renders `#DCDCEF` while keeping the pure `#FFFFFF` view background.
- **Global `label { color: ... }` specificity:** A top-level `label` rule overrides inherited `color` inside `menubar > menuitem:hover` and `menu > menuitem:hover` unless `menubar > menuitem label` and `menu > menuitem label` explicitly set `color: inherit;`.
- **Internal `GtkComboBox` children:** `gtk_container_get_children()` skips `GtkComboBox`'s internal `GtkToggleButton`; test harnesses must traverse with `gtk_container_forall()`.

The Batch 1 audit tested native GtkTreeView column sorting on GTK 3.24.52.
The header button's CSS node retains its ordinary class when the sort
indicator is enabled, and GTK displays the indicator in its child image
node. Platinum keeps that native glyph and offers the measured sorted
header through the explicit `.sorted` class. The natural gallery tests
the native indicator, while the reference crop exercises the explicit
class. GtkTreeMenu overflow arrows are direct `menu > arrow.top` and
`menu > arrow.bottom` nodes. Giving them explicit minima prevented the
Wayland popup's negative-dimension warnings.

## GTK 3.24 Milestone 3 Batch 2 behaviors (2026-11-23, Antigravity Gemini 4 Carbon)

Verified during Milestone 3 Batch 2 (`gtk/Platinum/gtk-3.0/gtk.css`, `dev/gtk3-m3b2/`):

- **Authentic Mac OS 9 Smart Scrolling stepper layout:** Setting `-GtkScrollbar-has-backward-stepper: false; -GtkScrollbar-has-secondary-backward-stepper: true; -GtkScrollbar-has-forward-stepper: true;` (non-deprecated GTK 3 style properties) orders child CSS nodes as `trough` followed by stacked `button.up` (`16×15`) + `button.down` (`16×16`) at the bottom/right end (`button.left` `15×16` + `button.right` `16×16` horizontally), matching Mac OS 9.2.2 Smart Scrolling with zero CSS parse errors and zero negative-dimension gadget warnings. Note that `scrollbar button:disabled` (at `value == 0` or `upper - page_size`) inherits `button:disabled` (`(0,1,1) > (0,0,2)`) unless overridden with higher-specificity `scrollbar.vertical button.up:disabled` / `scrollbar.horizontal button.left:disabled` rules.
- **GTK 3.24 `box-shadow` paint order is reversed relative to Web CSS:** Multiple `box-shadow` layers on a GTK 3.24 CSS node paint first-to-last (the *last* listed shadow paints on top of earlier shadows). Listing outer shadows before inner shadows (`0 5px 0 -3px #888888, 0 3px 0 -2px #777777` on `scrollbar.vertical slider`; `3px 0 0 0 #888888, 2px 0 0 0 #555555, 1px 0 0 0 #000000` on `progressbar.horizontal progress`) matches the measured Platinum 2px scrollbar thumb cast shadow and 3px determinate progress bar right shadow at 0 differing pixels.
- **Cairo `0.5px` subpixel `background-position: center` on odd-length scrollbar thumbs:** GTK 3.24 computes centered `background-image` offsets in floating point `(padding_len - img_len) * 0.5` without rounding to integer device pixels. Even-height thumbs (`vbar-top` `156px`, `hbar` `200px`) land on exact `.0` integer pixels (`0` differing pixels across the full bar), whereas odd-height thumbs (`vbar-mid` `121px`, `117px` padding box minus `8px` grip = `54.5`) bilinear-filter the 8-row grip across 9 rows (`vbar-mid` matches `0` differing pixels across all `312` rows outside the grip).
- **`GtkScale` thumb travel and `mark` ticks align to `trough` content-box:** Both `slider` center travel (`0.0..1.0`) and `scale marks mark` end ticks align to `trough`'s content-box edges. Setting `padding: 0 10px` on `scale.horizontal trough` (`10px 0` on `scale.vertical trough`) with `margin: -3px -7px -6px -7px` on `slider` keeps the outer `91×7` sunken groove intact while placing thumb centers and ticks at exact `SliderInset = 3px` (`cx = 10, 45, 80` on a `91px` scale).
- **`GtkNotebook` slanted tab corners and immediate press switch:** `notebook > header.top > tabs > tab` requires `background-clip: content-box;` (with a `25×25`, `12/12`-sliced `border-image` carrying a duplicated 1px middle row) so `background-color` does not bleed outside the 12px slanted transparent tab corners. `GtkNotebook` switches `current_page` immediately on `GDK_BUTTON_PRESS`, so live `tab` gadgets transition straight to `:checked` rather than lingering in unselected `:active`; `tab:not(:checked):active` (`tab-top-pressed.png`) is provided in CSS while `GtkNotebook` fixtures verify `tabs-themes`, `tabs-appearance`, and `tabs-options` at 0 differing pixels.
- **`progressbar trough.empty progress` zero-width `border-image` guard:** At `fraction == 0.0`, GTK 3 adds `.empty` to `trough` and allocates a `0px`-wide `progress.left` child. Clearing `border-image: none; background-image: none; box-shadow: none;` on `progressbar trough.empty progress` avoids `_gtk_css_image_get_concrete_size: assertion 'default_width > 0' failed` `Gtk-CRITICAL`s while matching `progress-0` at 0 differing pixels.
- **CSD `headerbar` vs KWin SSD (`docs/GTK-PLAN.md`):** Active CSD `headerbar` / `.titlebar` paints `#CCCCCC` with centered `1×12` Platinum pinstripes broken cleanly via opaque `#CCCCCC` child backgrounds (`box.left`, `label.title`/`subtitle`, `box.right`) and `13×13` close/collapse/zoom boxes (`titlebutton.{close,minimize,maximize}`) while preserving embedded app widgets (e.g. buttons, path bars). On `:backdrop`, headerbars flatten to `#DDDDDD` with `#777777` title text and flat `#DDDDDD`/`#888888` inactive boxes (`titlebutton-backdrop.png`) rather than hiding buttons like KWin SSD so client-side window controls retain stable layout and hit targets.

GTK 3.24 progress allocations truncate the fill to whole pixels. A very
small positive fraction can allocate zero pixels without setting
`.empty`. The Platinum stylesheet reserves one pixel for nonempty
determinate fills and clears the border image at an exactly empty trough.
Horizontal GTK progress reverses in RTL, so the themed shadow and end
cap follow the GTK node's start-edge class. The same logic handles
vertically inverted bars, while vertical activity uses an unframed tile.

## GTK 4 named Platinum control slice (2026-11-23, Codex GPT-6.2 Sol)

- GTK 4.24.1 accepts the named stylesheet in the normal theme directory on
  Broadway and Wayland. When a named theme loads, controls outside its
  selectors can lose stock styling. Importing GTK's bundled default theme
  resource supplies the unported widget rules and dark and high-contrast
  variants. The Platinum rules are enabled for light mode at normal contrast.
  Toggling the disposable high-contrast preference on Wayland kept
  `gtk-theme-name=Platinum` and changed `gtk-interface-contrast` from high (2)
  back to default (1). The screenshots also show the corresponding selection
  and focus colors.
- GTK 4 groups `GtkCheckButton` instances as radios through
  `checkbutton > radio`. Entry keyboard focus is on the child `text` node
  and its parent matches `:focus-within`. The window sets `.default` on the
  effective default button. A grouped check button can also be inconsistent.
- GTK 4 texture filtering can sample adjacent pixels when stretching a
  one-pixel strip in a nine-slice. Duplicating the center row and column of
  the measured push-button artwork on each side of the strip preserves the
  measured 1× result for normal and pressed buttons. GTK 3's generated
  artwork stays byte-identical.
- Nested KWin reported output scales of 1.5 and 2, and GTK 4 reported those
  same fractional and integer surface scales. Both physical compositor
  captures show the entire dialog and its focus and selection colors.

### Initial slice audit follow-up

- GTK's default stylesheet supplies higher-specificity hover fills for
  checkbox and radio indicators. Explicit Platinum hover rules preserve
  the off, on and mixed artwork while pointer hover and press overlap.
- On GTK 4.24.1 in nested Wayland, ordinary deactivation cleared the
  visible focus state. Calling `gtk_window_set_focus()` to reassign the
  focus widget while the window remained inactive brought back the focus
  selectors alongside `:backdrop`. Platinum now clears the outline for
  that combination on buttons, checkboxes and radios.
- The Wayland harness loads Platinum through GSettings with no
  `gtk-theme-name` in `settings.ini`. The 1× chrome, gallery and contrast
  captures used the default `GskVulkanRenderer`. The 36 chrome crops
  matched their references in both the Vulkan and Broadway Cairo runs.
- GtkStackSwitcher and toolbar layouts use ordinary button nodes. Subclass and
  image-button exclusions alone still style their children. Including GTK's
  linked and toolbar parent roles, including the nested toolbar layout,
  restored stock measurements in the two-theme fixture.
- GTK's disabled label rule can override the foreground inherited from a
  disabled button. The disabled checkbox label resolved to `#929595` even
  though the parent resolved to `#777777`. An explicit inheritance rule
  restores the Platinum color.
- A live contrast preference notification can arrive before the focused
  entry finishes its visual transition. After settling, the high-contrast
  render matched GTK’s stock high-contrast entry pixel for pixel and the
  original Platinum rendering returned in the same mapped window.

### GTK 4 tabs, scales, progress bars and scrollbars (2026-11-25, Claude Opus 5.5)

Verified on GTK 4.24.1 with Broadway (Cairo) and nested KWin (Vulkan).

- GtkNotebook snapshots its children in order. With tabs on top the header
  comes first, so the pane paints over a negative header margin and closes
  the current tab. With tabs at the bottom the header is last and the GTK 3
  overlap still works. Drawing the pane's top rows as the header's bottom
  border, with the tabs reaching into it, restores the measured pane.
- The stock theme replaces the slider with its own pointed images when a
  scale has marks (`.marks-before`, `.marks-after`) and in each slider state.
  Each of those compound selectors needs a matching Platinum rule.
- Marks sit against the trough's border box; the trough's bottom margin does
  not separate them. The 6 px the thumb overhangs the groove moves to the
  marks when `.marks-after` is set, keeping the measured 23 px.
- The stock theme gives progress fills a −1 px margin through
  `progressbar.horizontal|vertical > trough > progress`, which outranks a
  plain `progressbar > trough > progress` reset.
- Scrollbars are `scrollbar > range > trough > slider`, with no stepper
  nodes. Overlay indicators fade with widget opacity driven by pointer motion,
  not CSS; a test that wants to see them sets the opacity itself.
- Scaled nine-slice regions read texels past the slice edge on both
  renderers: a 1 px strip stretched across a tab blended into the corner
  column, and a 512-texel strip lost its last column on Cairo. `repeat`
  draws 1:1 at 1× but wraps the tile vertically too, which left a seam
  through every tab at 150%. Copying the strip into the inner edge of both
  neighboring slices makes the filtered neighbors identical; with `stretch`
  this is exact at 1× on both renderers and seam-free at 150%.
- Odd free space centers a background on a half pixel and blurs the scroll
  grip. `round(down, calc(50% + 0px), 1px)` keeps it whole, as for the
  dropdown arrows.
- Nested virtual KWin occasionally makes GDK warn
  `Duplicate call to gdk_frame_timings_presented()`: 2 of 11 saved runs on
  2026-11-24, before this batch, and 2 of 4 on 2026-11-25. It is compositor
  timing; the diagnostics check ignores exactly that message on Wayland.

### GTK 4 header bars, tooltips and alerts (2026-11-25, Claude Opus 5.5)

Verified on GTK 4.24.1 in nested KWin 6.8.3 (Vulkan) and Broadway.

- GTK 4 windows without a titlebar widget are decorated by KWin (no `.csd`
  class); only windows with a GtkHeaderBar or other titlebar draw their own
  frame. GtkAlertDialog windows are `window.csd.dialog.message` with an
  empty `box.titlebar`.
- GtkWindow clips its children to its content box. A header bar cannot reach
  into the window's CSS border with negative margins; the theme keeps the
  border at 4 px and draws the last two frame columns with the border image
  extending inward, then gives the window's content a 2 px CSS margin.
- `gtk_widget_paintable_new()` on a window captures only its content area;
  the CSD frame is outside it, so frame checks use compositor captures.
- GTK 4.24 does not parse `:is()` (theme parser error). Stock
  `button.image-button` outranks `windowcontrols > button` for min-width.
- GtkWindowControls rebuilds its buttons when the window maximizes; a pointer
  taken before is stale.
- A centered GtkLabel's height depends on the font (18 px with Noto Sans 10
  here). With equal negative top and bottom margins and its cover centered on
  whole pixels, the title band lines up with the stripes for any height.

### GTK 3 title-bar boxes (2026-11-25, Claude Opus 5.5)

- GTK 3 sized each title button around its hidden 16 px icon (20 × 16), so
  the 13 px box art sat on a half pixel and was blended on every backend;
  no captured box matched its artwork. A −2 px margin on the hidden icon
  keeps the button at 13 px and the boxes now match their artwork exactly.
- Inactive GTK 3 header bars no longer draw boxes, matching the KWin
  decoration and GTK 4; the buttons keep their place and still respond.
  This replaces the flat inactive boxes recorded above.

### GTK 4 menu buttons, level bars and alerts (2026-11-25, Claude Opus 5.5)

- A GtkMenuButton without a menu model or popover is insensitive, so it
  draws its disabled look.
- The menu button's `arrow` is a built-in icon sized by `-gtk-icon-size`;
  `min-width`/`min-height` alone leave it 16 px.
- GtkLevelBar draws a full-width `block.empty` under `block.filled`, and the
  stock rules use `levelbar > trough > block...` selectors; a reset of the
  end segments' radius must not also reset their fill.
- GTK 4 alerts have only an empty `box.titlebar` and no drag area, so the
  movable alert's strip is drawn by the window border and cannot move it.

## Firefox 160.0.1 chrome and `userChrome.css` discovery (2026-11-24, Antigravity Gemini 4 Carbon)

Verified in isolated nested `kwin_wayland --virtual` via `dev/firefox-test.sh` and `dev/check-firefox-m1.sh` (**46/46 PASS**, `dev/build/firefox-m1.zVJtP1/probe-report.json`):

- **Normal profile loading & host isolation:** `<profile>/chrome/userChrome.css` loads on cold launch when `toolkit.legacyUserProfileCustomizations.stylesheets = true` (`29,506` `#CCCCFF` marker pixels on `#PersonalToolbar` vs `0` when `false` or absent). Isolating `HOME`, `XDG_*`, and `XDG_RUNTIME_DIR` in `dev/firefox-test.sh` prevents Firefox from creating `~/.mozilla` or touching the host's `~/.config/mozilla`.
- **Host `profiles.ini` location & `[Install*]` precedence:** On this host, Firefox 160.0.1 stores profiles under the XDG path `~/.config/mozilla/firefox/profiles.ini` (`~/.mozilla` does not exist). `[Install4F96D1932A9F858E]` selects `Default=*.default-release`, while `[Profile1]` (`default`) still carries the legacy `Default=1` key. Milestone 6's `firefox/install.sh` must prioritize `[Install*]` `Default=` over `[Profile*]` `Default=1`.
- **MozJar `omni.ja` archive header:** `/usr/lib/firefox/omni.ja` and `/usr/lib/firefox/browser/omni.ja` use Mozilla's optimized jar header (`zipfile.BadZipFile` in Python's stdlib `zipfile`); `/usr/bin/unzip -p` / `-l` extracts them intact with exit status `2` (compensated header warning). Milestone 5's selector checker must treat `unzip` exit codes `0–2` with non-empty output as valid or parse MozJar headers directly.
- **KWin Platinum SSD join (`browser.tabs.inTitlebar = 0`):** Clears `customtitlebar` on `:root`, hides `.titlebar-buttonbox-container` and `.titlebar-spacer`, and avoids top-corner rounding. KWin's bottom titlebar border (`y+21 = #000000` under `y+20 = #999999`) meets `#navigator-toolbox` row `y+22` directly with zero gap and no doubled black border (`#DDDDDD` on stock; `#FFFFFF` top bevel highlight in the wrapped toolbar probe).
- **GTK 3 Platinum inheritance vs `widget.non-native-theme.enabled = true`:** Under `default-theme@mozilla.org`, Firefox resolves GTK 3 Platinum colors (`-moz-headerbar = rgb(221, 221, 221)` `#DDDDDD`, `SelectedItem = AccentColor = rgb(204, 204, 255)` `#CCCCFF`, `InactiveCaptionText = rgb(119, 119, 119)` `#777777`). Because `widget.non-native-theme.enabled` (`true`) and `widget.gtk.overlay-scrollbars.enabled` (`true`) are enabled by default, chrome `<menupopup>`s (`#menu_FilePopup`, `#contentAreaContextMenu`), HTML form controls, and scrollbars do not paint GTK 3 widget sprites — chrome `<menupopup>`/`menuitem`/`menuseparator` and panels must be styled directly in `userChrome.css`.
- **Light DOM vs Shadow DOM & sidebar modes:**
  - `#navigator-toolbox`, `#toolbar-menubar`, `#TabsToolbar`, `#tabbrowser-tabs`, `#nav-bar`, `#nav-bar-customization-target`, `#urlbar-container`, `<html:moz-urlbar id="urlbar">`, `#PersonalToolbar`, `#PlacesToolbarItems`, `#sidebar-box`, `#sidebar-splitter`, and `#statuspanel` are all **light DOM**. The AppMenu panel ID in 160.0.1 is `#appMenu-popup` (not `#PanelUI-popup`); `<menupopup>` and `<panel>` use an open shadow root only for their internal `arrowscrollbox` (`part="arrowscrollbox content"`), keeping menu items in light DOM.
  - `<html:sidebar-main>` (`sidebar.revamp = true`, default) renders its 7 `<moz-button>` tool icons inside an open Shadow DOM exposing only `part="overflow-button"` and CSS variables, confirming IE5 rotated text tabs cannot be applied to revamp launcher buttons via `userChrome.css`.
  - **Vertical tabs (`sidebar.verticalTabs = true`):** Moves `#tabbrowser-tabs[orient="vertical"]` into the light-DOM `<box id="vertical-tabs">` slotted inside `<html:sidebar-main>` and sets `[tabs-hidden]` on `#navigator-toolbox`, keeping the vertical tab strip itself stylable in light DOM.
  - **Legacy sidebar (`sidebar.revamp = false`):** Remains functional in 160.0.1 (`bookmarksSidebar.xhtml` / `historySidebar.xhtml`), hiding `<html:sidebar-main>` and exposing light-DOM `#sidebar-header` (`#sidebar-switcher-target`, `#sidebar-close`) and `#bookmarks-view`.
- **Two-row IE5 toolbar + full-width address band without false overflow:**
  - Wrapping `#urlbar-container` via `flex-wrap: wrap` on `#nav-bar-customization-target` leaves a `40–104 px` right-side gap (because `#PanelUI-button` and `#nav-bar-overflow-button` sit outside `#nav-bar-customization-target`) and causes `OverflowableToolbar` to set `[overflowing]` falsely at `1120 px` width.
  - Reserving `padding-bottom: 26px` on `&:not([customizing]) #nav-bar` (`position: relative`) and placing `&:not([customizing]) #urlbar-container` at `position: absolute; inset-inline: 0; bottom: 0; width: 100%; height: 26px` spans the full window width (`1120 px`, `0 px` gap), produces zero false overflow at `1120 px`, preserves real button overflow when narrowed (`520 px` → `5` overflowed buttons), reverts cleanly to static flow in Customize Mode (`:root[customizing]`), and preserves `gURLBar.focus()` and Shift+Tab `ToolbarKeyboardNavigator` focus.
  - Inside CSS-nested `:root:not([lwtheme]) { ... }`, root attribute guards must use `&:not([customizing])` (an unprefixed `:root` parses as a descendant combinator `:root :root` and never matches). Multi-row Lavender gradients must use discrete whole-pixel stops or 1× PNGs to avoid WebRender color interpolation between stops.
- **Toolbar button labels & host extensions:** Every primary `.toolbarbutton-1` in `#nav-bar` (`Sidebars`, `Back`, `Forward`, `Reload`, `Stop`, `Home`, `Print`, `Find`, `Downloads`, `Account`, `Extensions`, `Firefox`, plus system-installed WebExtensions such as `uBlock Origin` on CachyOS) populates `.toolbarbutton-text` from `label`. Showing `.toolbarbutton-text` with `flex-direction: column` and `width: auto; max-width: none` renders unclipped centered labels under icons; `home-button` starts in the CustomizableUI palette, and `#nav-bar` ships two `<toolbarspring>` spacers (`customizableui-special-spring1`, `customizableui-special-spring2`) that push right-side buttons inward unless collapsed (`display: none` or `flex: 0 0 0px` outside Customize Mode).
- **Theme, dark-mode, and contrast gating (`browser.nova.enabled = true`):** In Firefox 160.0.1 (`browser.nova.enabled = true`), `firefox-compact-light@mozilla.org` and `firefox-compact-dark@mozilla.org` use `[theme-in-app]` and **do not set `[lwtheme]`** on `:root` (`lwtheme == false`; only `firefox-alpenglow@mozilla.org` sets `[lwtheme]`). Gating `userChrome.css` with `@media (-moz-native-theme) and (prefers-color-scheme: light) and (not (prefers-contrast)) and (not (forced-colors)) { :root:not([lwtheme]) { ... } }` activates **only** on the default System theme in normal light mode and stays inactive on Compact Light, Compact Dark, Alpenglow, System Dark (`ui.systemUsesDarkTheme = 1`), and GTK HighContrast (`prefers-contrast`).
- **Firefox 160 `#urlbar` boolean state attributes & `#nav-bar` border placement (Milestone 3):** `<html:moz-urlbar id="urlbar">` sets empty boolean attributes (`focused=""`, `open=""`) rather than `="true"`, so CSS must match `#urlbar:is([focused], :focus-within)` and `#urlbar:is([open], [breakout-extend])` (matching `[focused="true"]` silently fails). When `#urlbar-container` is positioned at `bottom: 0` inside `#nav-bar`, `#nav-bar`'s own `border-bottom` paints below `#urlbar-container`'s padding-box bottom border; clearing `#nav-bar { border-bottom: 0 }` outside Customize Mode lets `#urlbar-container`'s `1 px #000000` line meet `#PersonalToolbar`'s `1 px #FFFFFF` top highlight directly. Setting `z-index: 5` on `#nav-bar` keeps `#urlbar[open]`'s opaque `.urlbarView` above lower toolbars and content.
- **Firefox 160 Private Browsing windows & `:has()` activity indicator (Milestone 4; updated 2026-11-24):** Under Nova (`browser.nova.enabled = true`), `LightweightThemeConsumer.sys.mjs` substitutes Firefox's built-in dark-purple private theme (`privateThemeData`, setting `forceNonNativeTheme = true` and `prefersColorSchemeOverride = "dark"`) whenever `browser.theme.dark-private-windows` is `true` (default). Setting `browser.theme.dark-private-windows = false` in `user.js` (managed and restored on undo by `firefox/profile_ops.py`) keeps Private windows on the user's active theme and System light/dark scheme, so Private windows render the full Platinum theme in light mode (keeping Firefox's `.private-browsing-indicator-button` mask icon on the tab strip) while still gating cleanly off in System Dark mode, High Contrast, and explicit built-in themes (`dev/shots/firefox-m4-private.png`). `:root:has(.tabbrowser-tab[selected][busy])` works natively in `userChrome.css` for the far-right activity indicator (`#PanelUI-button::after`), and `menupopup::part(content)` / `panel[type="arrow"]::part(content)` expose the exact popup box for square 0 px Platinum `#DDDDDD` frames with `#000000` borders and `#FFFFFF`/`#999999` inner bevels.
- **Firefox 160 `omni.ja` selector check, version gate, & 150%/200% Wayland scaling (Milestone 5):** `tools/check-firefox-selectors.py` scans all 1,904 files across `/usr/lib/firefox/browser/omni.ja` and `/usr/lib/firefox/omni.ja` (via `unzip`, accepting MozJar exit code `2`) and immediately caught a stale `#urlbar-searchmode-switcher` ID that Firefox 160 renamed to `.searchmode-switcher`; after updating `top-bands.css`, all `35/35` `#id` and `1/1` `::part()` selectors verified present and all negative controls (missing `#id`, missing `::part()`, untested major `999.0.1` exit `3`, `--allow-untested-version` exit `0`) passed. Under nested `kwin_wayland --virtual` (`2400×1600` physical output via `kscreen-doctor`), Firefox 160 updates `window.devicePixelRatio` cleanly to `1.5` and `2.0` with crisp, unclipped labels, zero overlap, zero false overflow, and intact `16 px` permanent status band across 100%, 150%, and 200% scales, and paints a 2 px `#6666CC` keyboard focus ring on every interactive control (`#urlbar`, toolbar buttons via Shift+Tab, bookmark items, horizontal `1A` tabs, vertical `1C` tabs, and the Find bar input).
- **Firefox profile locking, `@charset`/`@namespace` ordering, & `prefs.js` undo (Milestone 6):** On Linux, `nsProfileLock` creates `lock` as a dangling symlink (`<ip>:+<pid>`, which `os.path.exists` misses; `os.path.lexists` must be used) and holds a POSIX `fcntl` `F_WRLCK` lock on `.parentlock` without necessarily unlinking `.parentlock` on clean exit — probing `fcntl.lockf(LOCK_EX | LOCK_NB)` (and `flock`) catches live Firefox locks while letting closed profiles with a 0-byte unlocked `.parentlock` proceed cleanly. In `userChrome.css`, CSS Cascading requires `@import` after `@charset` and **before** `@namespace`; inserting the marker-delimited `@import url("platinum/platinum.css");` block immediately after any leading `@charset` keeps both `@import` and existing user `@namespace`/XUL rules valid. Verified across 40 throwaway-`HOME` + live nested-Wayland checks (`dev/check-firefox-m6.sh`, **40/40 PASS**).
- **Firefox 160 scrollbar limits, Lavender tint via `userContent.css`, built-in branding URL, & `.urlbar-go-button` (2026-11-24 user desktop review polish):** `widget.non-native-theme.enabled` is removed in Firefox 160.0.1 (`libxul.so`), and Gecko's Linux non-native scrollbar renderer draws no stepper arrow buttons even with `widget.non-native-theme.scrollbar.style = 4` or `widget.non-native-theme.gtk.scrollbar.allow-buttons = true`. Setting `widget.gtk.overlay-scrollbars.enabled = false`, `widget.non-native-theme.scrollbar.style = 4`, `widget.non-native-theme.scrollbar.size.override = 16`, and `widget.gtk.theme-scrollbar-colors.enabled = true` produces a permanent 16 px full-width square scrollbar (`#CCCCCC` track), while Gecko falls back to `#808080` for the thumb because GTK 3 Platinum draws the slider with image sprites. Standard CSS `scrollbar-color: #9999FF #CCCCCC;` in `chrome/platinum/content.css` (imported via `chrome/userContent.css` under `@media (prefers-color-scheme: light) and (not (prefers-contrast)) and (not (forced-colors))` without `!important`, plus matching `scrollbar-color` in `palette.css` and `tabs-sidebar.css` for browser chrome) tints the thumb to exact Mac OS 9 Lavender (`#9999FF`) on `#CCCCCC` without `userChrome.js`, verified in live Firefox (`dev/shots/firefox-m6-installed-live.png`, `1,952` `#9999FF` scrollbar pixels). Firefox's own built-in vector logo is available in chrome CSS via `chrome://branding/content/about-logo.svg` (zero artwork shipped in repo), and `<img class="urlbar-icon urlbar-go-button">` inside `#urlbar > .urlbar-input-container` stays in the light DOM at all times and wires directly to `this.handleCommand(event)` when unhidden and styled as the IE5-inspired `▸ go` button.

### GTK 4 menus, dropdowns and lists (2026-11-24)

- GtkPopoverMenuBar uses `menubar > item`. GtkPopoverMenu paints its frame on
  `popover.menu > contents` and wraps actions in `modelbutton` nodes. The stock
  modelbutton arrow has 0.3 opacity, which turns the measured black submenu arrow
  gray. The GTK 4 stylesheet restores full opacity for this artwork.
- GtkDropDown has a split button and a native popover containing a GtkListView.
  Guard pixels on either side of the asymmetric stretch region keep the split cap
  sharp. Rounding the background position to whole pixels also keeps both arrow
  triangles sharp at odd natural heights on Broadway Cairo.
- GtkColumnView exposes the sort direction on a child named `sort-indicator`.
  The sorted header button had no CSS classes while the child carried
  `ascending`. The theme keeps GTK’s direction glyph and the normal header face.
- On the host’s virtual KWin/Vulkan stack, some popup dimensions disconnect the
  client with a compositor DMA-BUF stride error. This occurred with both stock
  Adwaita and Platinum during unconstrained popup runs. The nested default-renderer
  regression uses a 231 px scroll viewport for the overflow/search test.
  An additional unrestricted Platinum run completed with GTK's GL renderer.
  The installed theme sets no popup viewport limit. Live-desktop behavior here
  has not been verified.

## libadwaita 1.10 appearance on Plasma (2026-11-25, Claude / Opus 5.5)

Verified with `dev/check-adw.sh plasma` (virtual KWin, KDE + GTK Settings
portals, Platinum colors applied with `plasma-apply-colorscheme`; evidence
`dev/build/adw-m5-plasma.ggGJhV`) and `dev/check-adw.sh broadway` (no portal). Fixture: stock
`AdwApplicationWindow`, zero application CSS (`dev/adw-check/fixture.py`).

- The portal advertises `color-scheme=2` (prefer light), `contrast=0`,
  `reduced-motion=0` and `accent-color=(0.8, 0.8, 1.0)`. libadwaita
  reports `system_supports_accent_colors=1` and snaps the accent to
  `ADW_ACCENT_COLOR_PURPLE` `rgb(145,65,172)` (#9141AC). Exact Lavender is
  not reachable through the accent setting: `AdwAccentColor` has nine fixed
  values and purple is the nearest. Without the portal (Broadway) the accent
  is the default blue `rgb(53,132,228)`.
- The named theme stays ignored: with `gtk-theme=Platinum` in GSettings and
  `settings.ini`, every run reports `gtk-theme-name=Adwaita-empty`.
- High contrast (`org.gnome.desktop.a11y.interface high-contrast`) reaches
  `AdwStyleManager` (`adw_hc=1`) on both backends.
- The one desktop-wide hook that styles unmodified libadwaita apps is the user
  stylesheet `~/.config/gtk-4.0/gtk.css` (PRIORITY_USER, above libadwaita and
  application CSS; also loaded by every plain GTK 4 app). libadwaita 1.10
  draws from CSS custom properties (`--window-bg-color`, `--accent-bg-color`,
  `--accent-color`, `--headerbar-*`, `--card-*`, `--dialog-*`, ...; 478
  `var(--` uses in the library), so redefining them on `:root` recolors the
  whole app. GTK 4.24 honours `@media (prefers-color-scheme: light) and (not
  (prefers-contrast: more))`, which keeps dark and high-contrast preferences
  on libadwaita's own palette. The spike `dev/adw-check/layer.css` rendered
  10,182 px of exact #CCCCFF and 205,823 px of #DDDDDD in the gallery (stock:
  0 and 0) with no CSS warnings.
- Colors only: shapes (rounded pill buttons, switches, rounded cards and
  dialogs, header-bar height) stay libadwaita's under that layer. Platinum
  shapes would need selector rules in the same user stylesheet, which also
  apply to plain GTK 4 apps on top of the named Platinum theme.
- `kded6` keeps existing rules in `~/.config/gtk-4.0/gtk.css` and appends its
  `@import 'colors.css';` (see the GTK discovery section above), so a layer
  there survives color-scheme changes; the installer would own one import
  line in a user file.
- Fixture notes: `AdwBreakpoint` needs `width-request`/`height-request` on
  the window; `GtkWidgetPaintable` of a window snapshots to nothing until a
  frame has painted (render from the frame clock's `after-paint`).
- (2026-11-25, Platinum layer) Rules in the user stylesheet beat libadwaita's
  whatever their specificity: GTK orders by provider priority first. So the
  plain GTK 4 Platinum files can be imported unchanged; what needs extra
  rules is only what they leave unset (libadwaita's switch, boxed lists,
  destructive colors, alert sheet, framed image buttons).
- The user stylesheet applies regardless of the selected GTK theme: with the
  layer imported, plain GTK 4 apps under `gtk-theme=Adwaita` render
  Platinum too (`GTK4_CHECK_ADW_LAYER=1 dev/check-gtk4.sh plasma`: the two
  Adwaita-control checks fail, all Platinum checks pass).
- `-gtk-icon-size: 0` on a switch's on/off images logs
  `gtk_icon_theme_lookup_by_gicon: assertion 'size > 0'` on every snapshot
  (200 per FFmpeg Converter launch); use a small positive size.
- Node names: `AdwAlertDialog` in a window is `dialog.alert.floating >
  widget > floating-sheet > dimming, sheet.background`; without a parent it
  is `window.csd.alert.dialog-window > dialog.alert`. Header-bar packing
  boxes are `box.start` / `box.end` (`headerbar > windowhandle > box >
  widget > box.start`). Boxed lists: `list.boxed-list > row`. Switch:
  `switch > image, image, slider`.
- (2026-11-25, real kded in `dev/test-install-live.sh`) After `install.sh
  --apply`, Plasma's GTK sync keeps a marked `@import` line we put at the top
  of `~/.config/gtk-4.0/gtk.css` and appends `@import 'colors.css';` after the
  user's own rules. `dev/test-install.sh`'s `fake_gtk_sync` overwrites the
  file instead (a harsher stand-in); a later install puts the line back.


## Platinum light appearance (2026-11-26, Codex GPT-6)

Plasma 6.8.3's Global Theme model gets the variant from
`KLookAndFeel::colorSchemeVariant`. It reads package `contents/colors`, then
looks up the scheme named by `[kdeglobals][General] ColorScheme` if the
package has no palette. A Window `BackgroundNormal` with `qGray >= 192`
classifies as Light. Platinum's Window and View grays are 221 and 255.
The installer copies the canonical `Platinum.colors` into the global theme
package and also installs it in `color-schemes/`. Plasma reads the bundled
palette without a custom metadata field.
[KDE global theme classification](https://github.com/KDE/plasma-workspace/blob/v6.8.3/libklookandfeel/klookandfeel.cpp#L45-L82)

Plasma filters its light and dark pickers by that variant. Daytime and
nighttime assignments are the user's `[KDE] DefaultLightLookAndFeel` and
`DefaultDarkLookAndFeel` settings. `AutomaticLookAndFeel` controls the mode.
The installer uses KDE's `--keep-auto` when applying Platinum. Selection for
the daytime slot is available in System Settings.
[KDE light/dark picker](https://github.com/KDE/plasma-workspace/blob/v6.8.3/kcms/lookandfeel/ui/LookAndFeelSelector.qml#L72-L100)
[KDE application tool](https://github.com/KDE/plasma-workspace/blob/v6.8.3/kcms/lookandfeel/tool/lnftool.cpp#L95-L110)

The KDE portal uses the active Qt Window palette role and kde-gtk-config
uses `kdeglobals [Colors:Window] BackgroundNormal`. Both use the same
threshold as the package picker. The portal reports `2` for light, and
kde-gtk-config writes GSettings `prefer-light` and GTK 3/4
`gtk-application-prefer-dark-theme=false`. The light appearance test drives
Firefox's Website appearance **System** with the real Settings portal and
Platinum's installed userChrome. BreezeDark provides the dark control.
[KDE portal](https://github.com/KDE/xdg-desktop-portal-kde/blob/v6.8.3/src/settings.cpp#L259-L272)
[kde-gtk-config palette rule](https://github.com/KDE/kde-gtk-config/blob/v6.8.3/kded/configvalueprovider.cpp#L193-L201)
[kde-gtk-config preference publishing](https://github.com/KDE/kde-gtk-config/blob/v6.8.3/kded/gtkconfig.cpp#L286-L301)

## GTK 4 `GtkSwitch` has no `:active` press state (2026-11-26, #295)

In GTK 4 (`gtk/gtkswitch.c`), `GtkSwitch` click and pan gesture handlers only
claim or deny sequences and toggle `GTK_STATE_FLAG_CHECKED`; they never set
`GTK_STATE_FLAG_ACTIVE`. CSS selectors `switch:active` and
`switch:checked:active` therefore never match, so GTK 4 / libadwaita switches
styled as Platinum check boxes cannot show a pressed check-box state (unlike
the Qt Quick `Switch.qml`).

### libadwaita toolbar edges under the Platinum layer (2026-11-26, Claude Code / Opus 5.5)

Verified on libadwaita 1.10.0, GTK 4.24.2, Broadway and nested KWin.

- The Platinum header bar's black bottom edge is the header's own last row (its frame image). Any separator libadwaita adds under a `RAISED_BORDER` top bar therefore doubles it when a header is the lowest visible thing, including a header wrapped in another widget.
- A closed `GtkSearchBar` is still a visible node with 0 px height, so `:last-child` can't tell "header is the bottom bar" from "a search bar follows". A border inside `searchbar > revealer > box` is hidden while the bar is closed.
- With more than one bar, libadwaita adds `.collapse-spacing` to the top or bottom bar box and pads it 3 px above and below (stock too). Under Platinum that moved the title bar 3 px off the window frame.
- GTK's `*:selected button.link:hover|:active` (0,3,1) and `row:selected button.flat:not(…)` (0,5,2) selected-row colors outrank plain Platinum rules in the named theme; the user-stylesheet layer wins regardless.
- (2026-11-26, #311) `GtkWidget:margin-*` (set in code or UI files) is applied on top of CSS margins and CSS can't clear it; a stylesheet rule that needs a widget's edge to meet its parent's edge must not depend on margins being zero.
- (2026-11-26, #311) In a `RAISED_BORDER` top bar, a closed `GtkSearchBar`, an `AdwBanner` with `revealed=False` and an auto-hidden `AdwTabBar` don't count for `:last-child`; the bar above them matches it (verified by line probes, libadwaita 1.10.0). The top bar doesn't clip its children: an outset shadow on an open bar shows below it.

## qqc2-desktop-style scroll bar arrows never get State_Sunken (2026-11-27, Claude Code Opus 5.5, #337)

In qqc2-desktop-style 6.32.0 `org/kde/desktop/ScrollBar.qml`, the
background `MouseArea` accepts the press on an arrow (and on the track when
it pages a step at a time) and runs its own repeat timer, so
`T.ScrollBar.pressed` stays false. The `StyleItem` gets
`sunken: controlRoot.pressed`, so the QStyle sees the held arrow as the
active sub-control but never `State_Sunken`: any QStyle that draws pressed
arrows shows them idle in Qt Quick apps (Breeze barely shows it). Only a
thumb drag, which the mouse area passes on, reaches `pressed`.
Platinum uses `ScrollBarPress.qml` to remember the arrow that received the
left press. It sets `sunken` only on KDE's interactive painter while that
arrow is under the pointer and Platinum is the active widget style.
Release or cancellation restores KDE's binding. KDE continues to handle
the scroll action and repeat.

KDE's ScrollView creates its default scrollbars inside its own module.
Platinum's ScrollView wrapper applies the same helper to those bars in
place, which also covers Kirigami ScrollablePage. Explicit Platinum
scrollbars already carry the helper. `dev/quickscroll.cpp` exercises all
of these paths and compares the runtime Fusion fallback with stock KDE.

## Kirigami NavigationTabButton ignores the QStyle (2026-11-27, Claude Code Opus 5.5, #342)

The icon-over-text page buttons in Kirigami's `NavigationTabBar` (System
Settings > Window Behavior: Focus, Titlebar Actions, ...) are Kirigami's
own `controls/NavigationTabButton.qml` (kirigami 6.32.0). Its background is
two Rectangles: 20% highlight on hover or checked, 30% when down, rounded
corners, highlight border. No StyleItem and no QStyle call, and it isn't a
Qt Quick Controls type, so `style/quick/Platinum` can't replace it. Measured
in the sandbox: pressing changes only that tint, while flat QQC2 ToolButtons
and flat Buttons do push in through the Platinum QStyle. Kirigami's official
per-style hook is `styles/<Qt Quick Controls style>/NavigationTabButton.qml`
inside Kirigami's own install folder (`/usr/lib/qt6/qml/org/kde/kirigami/styles/`,
used by Material and Union), found through `StyleSelector` relative to that
folder; a user-scope install can't place a file there.


### Kirigami 6.32 lookup verified (2026-11-27, Codex, #343)

[StyleSelector](https://github.com/KDE/kirigami/blob/v6.32.0/src/platform/styleselector.cpp)
uses the first Kirigami root from the executable path, QML import
environment paths, Qt's QML paths or resources. A user-owned root
with links to the installed files resolved both stock controls and
`controls/styles/Platinum/NavigationTabButton.qml` in Window Behavior.
An override-only root left 41 stock component lookups unresolved.

## GTK 3.24 header bar stripes and `GtkSwitch` geometry (2026-11-29, Claude Code / Opus 5.5, #361–#366)

Verified in Broadway and nested KWin with GTK 3.24.

- GTK 3 doesn't round a `background-position`. A centered 12 px image in an odd-height area lands on a half pixel and is filtered: the white and `#777777` rows blend to solid `#BBBBBB`. GTK 3 has no CSS `round()`, and `background-position` accepts `calc()` but not the 4-value `right 9px center` form (parse warning "Junk at end of value").
- GTK 3 samples `linear-gradient` color stops at pixel centers, and stop positions accept `calc(50% ± n px)`. Hard stops offset 1/8 px from the centered positions give each row one color at 1x and 2x at every bar height. That is how the GTK 3 header stripes are drawn.
- A GTK 3 header bar's height comes from its children. An empty bar, or one with a title, reserves a subtitle row (43 px with the default font, 39 px at SF Pro Text 10). A custom title such as a search entry, or `has-subtitle = FALSE`, drops it (Lutris Preferences: 36 px on Global options, 43 px elsewhere).
- A GTK 3 `GtkSwitch` measures at least 32x16 regardless of `min-width`, `min-height`, the font or the slider's size. Negative margins (`-2px -9px`) bring the request to 14x12, but the CSS box GTK draws stays 32x16, reaching 9 px past each side of the allocation. Shadows or a background color on it paint over the neighbours.
- The switch's `slider` node is half the drawn box (16 px), full height, and drawn over the switch background. It sits at the left half for `active = FALSE` and the right half for `active = TRUE`, and it slides during GTK's 100 ms animation. `:checked` follows `state`, which an app can hold back from `active` by returning TRUE from `state-set`. No CSS-only cue can show the requested position over a 14x12 mark and stay out of the neighbours' space. The user accepted showing the committed value (#364, #366, 2026-11-29).
- A switch packed with GTK's default fill alignment (Lutris Accounts) is as tall as its row, so its sprite has to be placed vertically by CSS. `background-position: center` and `calc()` keep half pixels. `background-repeat: space` and `round` don't round either: `space` tiles extra sprites in tall rows, and `round` rescales. So at an odd allocation height a centered sprite is half a pixel soft, and a top-anchored one is sharp but sits above its label (up to 12.5 px at 20 pt). The user chose centering and accepted the softness (#367, #369, 2026-11-29).
