#!/bin/bash
# Compares the Platinum Qt Quick Controls style's pieces with their widget
# counterparts pixel for pixel: menus (first / last row selected), the
# combo box's open list, the menu bar, a switch's indicator (a check box)
# and a tooltip. Both sides draw through the same QStyle, so any difference
# is a layout or context difference (PLAN.md "Plan: Qt Quick menus,
# tooltips and switches", step 7). Then the same pieces after the app is
# switched to Fusion while running must equal KDE's own style under Fusion.
# And switches must still toggle with Space and look the same to screen
# readers (dev/quickkeys.cpp), and scroll bar arrows push in while held
# like Qt Widgets ones (dev/quickscroll.cpp). The container fixture also
# checks the Qt Quick panels, toolbar and SplitView against the widget
# artwork and KDE fallback. Sandboxed like dev/run.sh, offscreen, with
# Qt Quick's software renderer.
#
# usage: check-quick.sh    (exit 1 if a region differs)
set -euo pipefail
dev=$(dirname "$(readlink -f "$0")")
project=$(dirname "$dev")
out=$dev/build/check-quick
rm -rf "$out"
mkdir -p "$out"

"$project/style/build.sh" > /dev/null
"$project/style/quick/build.sh" > /dev/null
[[ -x $dev/build/quickshot && $dev/build/quickshot -nt $dev/quickshot.cpp ]] || "$dev/build.sh" > /dev/null
g++ -std=c++17 -O1 -fPIC "$dev/quickref.cpp" -o "$dev/build/quickref" $(pkg-config --cflags --libs Qt6Widgets)
g++ -std=c++17 -O1 -fPIC "$dev/quickkeys.cpp" -o "$dev/build/quickkeys" $(pkg-config --cflags --libs Qt6Widgets Qt6Quick Qt6Qml Qt6Test) 2> /dev/null
g++ -std=c++20 -O1 -fPIC "$dev/quickscroll.cpp" -o "$dev/build/quickscroll" $(pkg-config --cflags --libs Qt6Widgets Qt6Quick Qt6Qml Qt6Test)

QSTYLE=Platinum "$dev/run.sh" platinum breeze "$dev/build/quickref" "$out/widget" > "$out/widget.log" 2>&1
# Switches stay switches: Space toggles them, screen readers see the same
# role and state as with KDE's style.
M9_QUICK=1 QSTYLE=Platinum "$dev/run.sh" platinum breeze env QT_QUICK_BACKEND=software "$dev/build/quickkeys" 2>&1 | grep -E 'space-toggles|focus-shows' > "$out/keys-platinum.txt" || true
QSTYLE=Platinum "$dev/run.sh" platinum breeze env QT_QUICK_BACKEND=software "$dev/build/quickkeys" 2>&1 | grep -E 'space-toggles|focus-shows' > "$out/keys-kde.txt" || true
# Require all probe assertions and compare the Fusion frames with KDE's.
scroll_ok=1
if ! M9_QUICK=1 QSTYLE=Platinum "$dev/run.sh" platinum breeze env QT_QUICK_BACKEND=software \
    "$dev/build/quickscroll" > "$out/scroll.txt" 2> "$out/scroll.log"; then
    scroll_ok=0
fi
if ! printf '%s passed\n' vertical horizontal attached viewV viewH kirigami custom | cmp -s - "$out/scroll.txt"; then
    scroll_ok=0
fi
if ! M9_QUICK=1 QSTYLE=Platinum "$dev/run.sh" platinum breeze env QT_QUICK_BACKEND=software \
    "$dev/build/quickscroll" --fusion > "$out/scroll-fusion.txt" 2> "$out/scroll-fusion.log"; then
    scroll_ok=0
fi
if ! QSTYLE=Platinum "$dev/run.sh" platinum breeze env QT_QUICK_BACKEND=software QT_QUICK_CONTROLS_STYLE=org.kde.desktop \
    "$dev/build/quickscroll" --fusion > "$out/scroll-kde.txt" 2> "$out/scroll-kde.log"; then
    scroll_ok=0
fi
if ! cmp -s "$out/scroll-fusion.txt" "$out/scroll-kde.txt"; then
    scroll_ok=0
fi
M9_QUICK=1 QSTYLE=Platinum "$dev/run.sh" platinum breeze env QT_QUICK_BACKEND=software \
    "$dev/build/quickshot" "$dev/quick-regions.qml" "$out/quick.png" > "$out/quick.log" 2>&1

# The fallback: switched to another style while running, the pieces must
# look exactly like KDE's own style under that style.
M9_QUICK=1 QSTYLE=Platinum "$dev/run.sh" platinum breeze env QT_QUICK_BACKEND=software M9_QUICK_TEST=1 \
    "$dev/build/quickshot" "$dev/quick-regions.qml" "$out/fallback.png" --switch-to-fusion > "$out/fallback.log" 2>&1
QSTYLE=Fusion "$dev/run.sh" platinum breeze env QT_QUICK_BACKEND=software QT_QUICK_CONTROLS_STYLE=org.kde.desktop \
    "$dev/build/quickshot" "$dev/quick-regions.qml" "$out/kde.png" > "$out/kde.log" 2>&1
M9_QUICK=1 QSTYLE=Platinum "$dev/run.sh" platinum breeze env QT_QUICK_BACKEND=software M9_QUICK_TEST=1 \
    "$dev/build/quickshot" "$dev/quick-containers.qml" "$out/containers.png" --switch-to-fusion > "$out/containers.log" 2>&1
QSTYLE=Fusion "$dev/run.sh" platinum breeze env QT_QUICK_BACKEND=software QT_QUICK_CONTROLS_STYLE=org.kde.desktop \
    "$dev/build/quickshot" "$dev/quick-containers.qml" "$out/kde-containers.png" > "$out/kde-containers.log" 2>&1

python3 -I - "$out" "$scroll_ok" << 'PY'
import re, sys
from PIL import Image, ImageChops
out = sys.argv[1]
steps = {"menu-0": 0, "menu-1": 1, "combo": 2, "menubar": 3, "checkbox": 4, "tooltip": 5,
         "dialog": 6, "rangeslider": 7, "drawer": 8, "combo-narrow": 9}
where = {}
handles = None
combo_width = None
for line in open(f"{out}/quick.log"):
    m = re.search(r"REGION (\S+) (-?[\d.]+) (-?[\d.]+)", line)
    if m:
        where[m.group(1)] = (round(float(m.group(2))), round(float(m.group(3))))
    m = re.search(r"HANDLES (-?[\d.]+) (-?[\d.]+)", line)
    if m:
        handles = (float(m.group(1)), float(m.group(2)))
    m = re.search(r"COMBO-WIDTH (\d+) (\d+) (\d+)", line)
    if m:
        combo_width = tuple(map(int, m.groups()))
widget_handles = None
for line in open(f"{out}/widget.log"):
    m = re.search(r"rangeslider \d+ \d+ handles (\d+) (\d+)", line)
    if m:
        widget_handles = (int(m.group(1)), int(m.group(2)))
failed = 0
for name, step in steps.items():
    if name == "drawer":
        # Derived (Mac OS 9 had none): its open edge is a menu's right edge
        # (#999999 bevel, black outline, #222222 shadow), all the way down.
        menu = Image.open(f"{out}/widget-menu-0.png").convert("RGB")
        edge = [menu.getpixel((menu.width - 3 + k, 50)) for k in range(3)]
        quick = Image.open(f"{out}/quick-{step}.png").convert("RGB")
        if name not in where:
            print(f"FAIL    {name:10} the Qt Quick scene didn't say where it is"); failed += 1; continue
        x0 = 160 - 3
        bad = sum(1 for y in range(10, quick.height - 10) for k in range(3) if quick.getpixel((x0 + k, y)) != edge[k])
        if bad == 0:
            print(f"ok      {name:10} its open edge is a menu's edge ({' '.join('#%02X%02X%02X' % c for c in edge)})")
        else:
            failed += 1
            print(f"FAIL    {name:10} {bad} edge pixels differ from a menu's edge")
        continue
    try:
        widget = Image.open(f"{out}/widget-{name}.png").convert("RGBA")
    except FileNotFoundError:
        print(f"FAIL    {name:10} no widget render"); failed += 1; continue
    if name not in where:
        print(f"FAIL    {name:10} the Qt Quick scene didn't say where it is"); failed += 1; continue
    x, y = where[name]
    quick = Image.open(f"{out}/quick-{step}.png").convert("RGB").crop((x, y, x + widget.width, y + widget.height))
    # See-through widget pixels show the window's magenta on the Qt Quick side.
    magenta = Image.new("RGBA", widget.size, (255, 0, 255, 255))
    expected = Image.alpha_composite(magenta, widget).convert("RGB")
    diff = ImageChops.difference(expected, quick)
    if name == "dialog":
        # Only the frame and shadow (4 px bands): the body holds the title.
        w, h = widget.size
        band = Image.new("L", widget.size, 0)
        band.paste(255, (0, 0, w, 4)); band.paste(255, (0, h - 4, w, h))
        band.paste(255, (0, 0, 4, h)); band.paste(255, (w - 4, 0, w, h))
        diff = ImageChops.multiply(diff, Image.merge("RGB", (band, band, band)))
    n = sum(1 for p in diff.get_flattened_data() if p != (0, 0, 0))
    if name == "rangeslider" and n == 0:
        # KDE's hidden handles (which take the clicks) sit on the thumbs.
        if not handles or not widget_handles or any(abs(a - b) >= 1 for a, b in zip(handles, widget_handles)):
            n = -1
            print(f"FAIL    {name:10} KDE's handles at {handles}, the thumbs at {widget_handles}")
    # The Qt Quick piece must really be there (not just magenta).
    drawn = sum(1 for p in quick.get_flattened_data() if p != (255, 0, 255))
    if n == -1:
        failed += 1
    elif n == 0 and drawn > 0:
        print(f"ok      {name:10} {widget.width}x{widget.height} at {x},{y}")
    else:
        failed += 1
        print(f"FAIL    {name:10} {n} of {widget.width * widget.height} px differ (bbox {diff.getbbox()}), {drawn} drawn")
        diff.point(lambda v: 255 if v else 0).save(f"{out}/diff-{name}.png")
for name, step in steps.items():
    a = Image.open(f"{out}/fallback-{step}.png").convert("RGB")
    b = Image.open(f"{out}/kde-{step}.png").convert("RGB")
    diff = ImageChops.difference(a, b)
    n = sum(1 for p in diff.get_flattened_data() if p != (0, 0, 0))
    if n == 0:
        print(f"ok      {name:10} after switching to Fusion: the same as KDE's style")
    else:
        failed += 1
        print(f"FAIL    {name:10} after switching to Fusion: {n} px differ from KDE's style (bbox {diff.getbbox()})")
        diff.point(lambda v: 255 if v else 0).save(f"{out}/diff-fallback-{name}.png")
# Compare the icon and its states, and verify matching but customized
# controls still render through KDE's ToolButton.
tab_scene = Image.open(f"{out}/quick-10.png").convert("RGB")
def tab_button(x, y):
    return tab_scene.crop((x, y, x + 45, y + 45))

active, idle, disabled, pressed = [tab_button(x, 24) for x in (20, 70, 120, 170)]
empty = Image.new("RGB", active.size, tab_scene.getpixel((0, 0)))
bounds = [ImageChops.difference(button, empty).getbbox()
          for button in (active, idle, disabled, pressed)]
fallback = Image.open(f"{out}/fallback-10.png").convert("RGB")
kde = Image.open(f"{out}/kde-10.png").convert("RGB")
custom_size = tab_button(20, 76)
size_bounds = ImageChops.difference(custom_size, empty).getbbox() or (0, 0, 0, 0)
custom_tint = tab_button(120, 76)
has_blue_tint = any(b - r > 40 and g - r > 20 for r, g, b in custom_tint.get_flattened_data())
tab_checks = {
    "tab close is compact": all(box and 0 < box[2] - box[0] <= 16
                               and 0 < box[3] - box[1] <= 16 for box in bounds),
    "active tab close differs from inactive": active.tobytes() != idle.tobytes(),
    "disabled tab close differs from enabled": disabled.tobytes() != idle.tobytes(),
    "pressed tab close differs from idle": pressed.tobytes() != idle.tobytes(),
    "custom close icon size is retained": (
        size_bounds[2] - size_bounds[0] >= 32 and custom_size.tobytes() == tab_button(70, 76).tobytes()),
    "custom close icon tint is retained": (
        has_blue_tint and custom_tint.tobytes() == tab_button(170, 76).tobytes()),
    "ordinary close tool button is retained": tab_button(220, 76).tobytes() == tab_button(270, 76).tobytes(),
    "tab close falls back after switching to Fusion": fallback.tobytes() == kde.tobytes(),
}
for name, ok in tab_checks.items():
    failed += not ok
    print(f"{'ok' if ok else 'FAIL':<8}{name}")

# The enlarged sliders should draw the same pixels as the ordinary one
# translated into their center band, with the vertical version transposed.
normal = Image.open(f"{out}/quick-7.png").convert("RGB").crop((20, 150, 220, 166))
large = Image.open(f"{out}/quick-11.png").convert("RGB")
centered = Image.new("RGB", (200, 48), (255, 0, 255))
centered.paste(normal, (0, 16))
quick_checks = {
    "combo width is deferred while closed and responds to live renames": (
        combo_width is not None and combo_width[0] == 0 and 60 < combo_width[1] < combo_width[2]),
    "enlarged horizontal range slider paints centered": (
        centered.tobytes() == large.crop((20, 150, 220, 198)).tobytes()),
    "enlarged vertical range slider paints centered": (
        centered.transpose(Image.Transpose.TRANSPOSE).tobytes() == large.crop((280, 100, 328, 300)).tobytes()),
}
for name, ok in quick_checks.items():
    failed += not ok
    print(f"{'ok' if ok else 'FAIL':<8}{name}")

containers = Image.open(f"{out}/containers-0.png").convert("RGB")
pressed_button = Image.open(f"{out}/containers-1.png").convert("RGB")
stock_containers = Image.open(f"{out}/kde-containers-2.png").convert("RGB")
fallback_containers = Image.open(f"{out}/containers-2.png").convert("RGB")
gray, white, black = (136, 136, 136), (255, 255, 255), (0, 0, 0)
canvas = containers.getpixel((0, 0))

def pixels(*points):
    return [containers.getpixel(point) for point in points]

def title_gap(x):
    top = next((y for y in range(90, 125) if containers.getpixel((x, y)) == gray), None)
    if top is None:
        return 0, 0
    row = [containers.getpixel((x + i, top)) == gray for i in range(129)]
    if not row[0] or not row[-1] or all(row):
        return 0, 0
    return row.index(False), 128 - row[::-1].index(False)

left_gap, right_gap = title_gap(178), title_gap(328)
separator_location = re.search(r"TOOL-SEPARATOR (\d+) (\d+)", open(f"{out}/containers.log").read())
separator_pixels = []
if separator_location:
    x, y = map(int, separator_location.groups())
    separator_pixels = pixels((x, y), (x + 1, y))
container_checks = {
    "popup has the Platinum frame and no blur beyond its shadow": (
        pixels((18, 16), (28, 17), (28, 18), (157, 68), (158, 68), (20, 69))
        == [black, white, (221, 221, 221), (34, 34, 34), canvas, (34, 34, 34)]),
    "frame has the recessed edge and a transparent interior": (
        pixels((38, 90), (38, 91), (38, 92), (156, 105), (157, 105)) == [gray, black, canvas, black, white]),
    "group frames break at the title in both directions and close without a title": (
        left_gap[0] == 9 and left_gap[1] > left_gap[0]
        and right_gap[0] > left_gap[0] and right_gap[1] == 120
        and pixels((350, 164), (350, 165)) == [gray, white]),
    "toolbar is flat and tool separators are etched in both directions": (
        pixels((21, 164), (21, 213), (40, 225), (40, 226)) == [(221, 221, 221)] * 2 + [gray, white]
        and separator_pixels == [gray, white]),
    "custom group label with no baseline cuts through both etched rows": (
        pixels((119, 342), (119, 343), (127, 342), (127, 343), (180, 342), (180, 343))
        == [gray, white, canvas, canvas, gray, white]),
    "round button has the toolbar bevel and a recessed held or checked face": (
        pixels((40, 252), (40, 253), (40, 275), (140, 275), (220, 260))
        == [(102, 102, 102), white, (204, 204, 204), (102, 102, 102), canvas]
        and pressed_button.getpixel((40, 275)) == (102, 102, 102)
        and any(min(pixel) >= 220 for pixel in pressed_button.crop((41, 260, 77, 280)).get_flattened_data())),
    "disabled checked round button retains a recessed face and light text": (
        containers.getpixel((29, 352)) == (102, 102, 102)
        and any(min(pixel) >= 198 for pixel in containers.crop((29, 343, 94, 363)).get_flattened_data())),
    "checked round button symbolic icons stay light and preserve explicit icon color": (
        any(min(pixel) >= 220 for pixel in containers.crop((276, 342, 300, 362)).get_flattened_data())
        and any(min(pixel) >= 160 for pixel in containers.crop((324, 342, 348, 362)).get_flattened_data())
        and any(g > r + 40 and g > b + 15 for r, g, b in containers.crop((372, 342, 396, 362)).get_flattened_data())
        and all(min(pixel) < 200 for pixel in containers.crop((372, 342, 396, 362)).get_flattened_data())),
    "explicit round-button radius and custom popup and button backgrounds survive": (
        all(containers.crop(bounds).tobytes() == stock_containers.crop(bounds).tobytes()
            for bounds in ((328, 20, 408, 57), (178, 16, 283, 70), (312, 252, 392, 288)))),
    "SplitView paints the etched widget edge in both orientations": (
        pixels((99, 305), (100, 305), (430, 261), (430, 262)) == [gray, white, gray, white]),
    "new Qt Quick overrides restore KDE visuals after switching to Fusion": (
        ImageChops.difference(fallback_containers, stock_containers).getbbox() is None),
}
for name, ok in container_checks.items():
    failed += not ok
    print(f"{'ok' if ok else 'FAIL':<8}{name}")

keys_p = open(f"{out}/keys-platinum.txt").read().split("\n")
keys_k = open(f"{out}/keys-kde.txt").read().split("\n")
keys_ok = keys_p == keys_k and len([l for l in keys_p if "space-toggles=1" in l]) == 2 \
    and len([l for l in keys_p if "focus-shows=1" in l]) == 3
print(("ok      " if keys_ok else "FAIL    ") + "keyboard: Space toggles switches (role and state as with KDE's style); focus shows on sliders"
      + ("" if keys_ok else f" (Platinum {keys_p}, KDE {keys_k})"))
failed += 0 if keys_ok else 1
scroll_ok = sys.argv[2] == "1"
print(("ok      " if scroll_ok else "FAIL    ") + "scrollbar arrow presses in standalone and attached bars, ScrollView, Kirigami and Fusion fallback"
      + ("" if scroll_ok else f" (see {out}/scroll*.log and scroll*.txt)"))
failed += 0 if scroll_ok else 1
total = 2 * len(steps) + 2 + len(tab_checks) + len(quick_checks) + len(container_checks)
print(f"\n{total - failed} of {total} Qt Quick checks passed" + (f" (diffs in {out})" if failed else ""))
sys.exit(1 if failed else 0)
PY
