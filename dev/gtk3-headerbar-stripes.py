#!/usr/bin/env python3
# GTK 3 header bar stripe sharpness (#361, #363) and switches (#362, #365, #367, #369).
# #361/#363: a centered 12 px stripe image blurred into solid #BBBBBB
# whenever a bar came out an even number of pixels tall, e.g. Lutris
# Preferences > Global options (search entry as title, Cancel and a
# default-ringed Save, close box hidden: 36 px), a 41 px child or a large
# font. Renders bars of several makeups at their own heights and checks
# every bar has the measured 12 #FFFFFF/#777777 rows, white first, on whole
# pixels and centered (an odd area puts the spare row above), and that a
# compact bar keeps its own height.
# #362/#365: GTK 3 switches had no styling, so on and off drew the same
# pixels. Checks each switch state draws the Platinum check box sprite at
# 14x12. A switch filling a row draws the sprite at the horizontal start
# edge (left, or right in RTL) on whole pixels, centered vertically: exact
# at even heights, half a pixel soft at odd ones (accepted, #367/#369). A
# Lutris Accounts-style row checks the box lines up with its label.
# Usage: gtk3-headerbar-stripes.py OUT_PREFIX THEME_DIR [FONT]
# Run by dev/check-gtk3-headerbar.sh inside a disposable Broadway session.
# SPDX-License-Identifier: BSD-2-Clause
import sys

import gi

gi.require_version("Gtk", "3.0")
gi.require_version("GdkPixbuf", "2.0")
import cairo  # noqa: E402
from gi.repository import GdkPixbuf, GLib, Gtk  # noqa: E402

out, theme = sys.argv[1], sys.argv[2]
font = sys.argv[3] if len(sys.argv) > 3 else None
settings = Gtk.Settings.get_default()
settings.props.gtk_theme_name = "Platinum"
settings.props.gtk_decoration_layout = "close:maximize,minimize"
if font:
    settings.props.gtk_font_name = font
tag = f"[{font or 'default font'}]"
failures = 0


def check(ok, msg):
    global failures
    print(("PASS " if ok else "FAIL ") + tag + " " + msg)
    failures += 0 if ok else 1


def text_button(label, default=False):
    b = Gtk.Button(label=label, valign=Gtk.Align.CENTER)
    if default:
        b.get_style_context().add_class("suggested-action")
    return b


def lutris_bar(close):
    """Lutris SavableModelessDialog + build_header_bar on Global options."""
    bar = Gtk.HeaderBar(show_close_button=close)
    bar.pack_start(text_button("Cancel"))
    bar.pack_end(text_button("Save", default=True))
    adv = Gtk.Box(spacing=5)
    adv.pack_start(Gtk.Label(label="Advanced"), False, False, 0)
    adv.pack_end(Gtk.Switch(valign=Gtk.Align.CENTER), False, False, 0)
    bar.pack_end(adv)
    bar.set_custom_title(Gtk.SearchEntry(width_chars=30))
    return bar


def save_only():
    """Reference for the default-ringed Save without neighbours."""
    bar = Gtk.HeaderBar()
    bar.pack_end(text_button("Save", default=True))
    return bar


def plain_title(close):
    return Gtk.HeaderBar(title="Preferences", show_close_button=close)


def buttons_only():
    bar = Gtk.HeaderBar()
    bar.pack_start(text_button("Cancel"))
    bar.pack_end(text_button("OK"))
    return bar


def no_subtitle():
    bar = Gtk.HeaderBar(title="Preferences", has_subtitle=False)
    return bar


def tall_child():
    """A 41 px child makes a 46 px bar (an odd background area)."""
    bar = Gtk.HeaderBar()
    tall = Gtk.DrawingArea()
    tall.set_size_request(20, 41)
    bar.pack_start(tall)
    bar.pack_end(text_button("OK"))
    return bar


cases = [
    ("lutris global options (no close box)", lutris_bar(False)),
    ("lutris with close box", lutris_bar(True)),
    ("title + close box", plain_title(True)),
    ("title, no close box", plain_title(False)),
    ("title, has-subtitle off", no_subtitle()),
    ("two text buttons only", buttons_only()),
    ("41 px child", tall_child()),
    ("save button alone", save_only()),
]

window = Gtk.OffscreenWindow()
box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=4)
for _, bar in cases:
    bar.set_size_request(1400, -1)
    box.pack_start(bar, False, False, 0)

switches = Gtk.Box(spacing=10)
states = {}
for name, active, sensitive in (("off", False, True), ("on", True, True),
                                ("off-disabled", False, False), ("on-disabled", True, False)):
    sw = Gtk.Switch(valign=Gtk.Align.CENTER, active=active, sensitive=sensitive, can_focus=False)
    switches.pack_start(sw, False, False, 0)
    states[name] = sw
box.pack_start(switches, False, False, 8)

filled = []
# Lutris Accounts uses GtkBox's default fill alignment for its on switch.
# Include odd and even row heights, and a switch stretched in both axes.
for direction in (Gtk.TextDirection.LTR, Gtk.TextDirection.RTL):
    for width, height in ((15, 12), (17, 12), (36, 12), (522, 12),
                          (14, 17), (14, 18), (17, 27), (14, 33)):
        sw = Gtk.Switch(halign=Gtk.Align.START, active=height > 12,
                        can_focus=False, width_request=width)
        sw.set_direction(direction)
        row = Gtk.Box()
        row.set_size_request(600, height)
        row.pack_start(sw, False, False, 20)
        box.pack_start(row, False, False, 0)
        filled.append((width, height, sw, row))

# Lutris Accounts: a label and an on switch in one row, both at GTK's
# default fill alignment, so the switch is as tall as the label (#369).
accounts = Gtk.Box(spacing=6)
accounts_label = Gtk.Label(label="Keep your game library synced with Lutris.net")
accounts_switch = Gtk.Switch(active=True, can_focus=False)
accounts.pack_start(accounts_label, False, False, 0)
accounts.pack_end(accounts_switch, False, False, 0)
accounts.set_size_request(600, -1)
box.pack_start(accounts, False, False, 0)
# The reference for "lines up": GTK centers a check button's own indicator.
reference = Gtk.CheckButton(label="Keep your game library synced with Lutris.net", active=True, can_focus=False)
box.pack_start(reference, False, False, 0)
window.add(box)
window.show_all()


def scan_bar(bar):
    """Every column of the bar: how many show the stripe band on whole
    pixels, how many the blurred band (6+ rows of the #BBBBBB blend)."""
    a = bar.get_allocation()
    surf = cairo.ImageSurface(cairo.FORMAT_RGB24, a.width, a.height)
    bar.draw(cairo.Context(surf))
    data, stride = surf.get_data(), surf.get_stride()
    crisp = blurred = 0
    sample = ""
    tops = set()
    for x in range(a.width):
        col = [data[y * stride + x * 4 + 1] for y in range(a.height)]
        runs = "".join("W" if v == 0xFF else "G" if v == 0x77 else "." for v in col)
        # The top highlight row is white too; the band is the run of pairs.
        band = runs.find("WGWGWGWGWGWG")
        if band >= 0:
            crisp += 1
            sample = sample or runs
            tops.add(band)
        if sum(1 for v in col if v in (0xBB, 0xC4)) >= 6:
            blurred += 1
    return surf, crisp, blurred, sample, tops


def crop(surf, origin, w):
    """RGB rows of widget w's allocation inside a surface drawn at origin."""
    a = w.get_allocation()
    data, stride = surf.get_data(), surf.get_stride()
    return [[(data[y * stride + x * 4 + 2], data[y * stride + x * 4 + 1], data[y * stride + x * 4])
             for x in range(a.x - origin.x, a.x - origin.x + a.width)]
            for y in range(a.y - origin.y, a.y - origin.y + a.height)]


def find(widget, kind, text=None):
    if isinstance(widget, kind) and (text is None or widget.get_text() == text):
        return widget
    if isinstance(widget, Gtk.Container):
        for child in widget.get_children():
            hit = find(child, kind, text)
            if hit:
                return hit
    return None


def save_button(bar):
    return next(c for c in bar.get_children() if isinstance(c, Gtk.Button) and c.get_label() == "Save")


def sprite(name, face=(0xDD, 0xDD, 0xDD)):
    pb = GdkPixbuf.Pixbuf.new_from_file(f"{theme}/gtk-3.0/assets/{name}.png")
    w, h, n, rs = pb.get_width(), pb.get_height(), pb.get_n_channels(), pb.get_rowstride()
    px = pb.get_pixels()
    rows = []
    for y in range(h):
        row = []
        for x in range(w):
            o = y * rs + x * n
            r, g, b = px[o], px[o + 1], px[o + 2]
            alpha = px[o + 3] / 255 if n == 4 else 1
            row.append(tuple(round(c * alpha + f * (1 - alpha)) for c, f in zip((r, g, b), face)))
        rows.append(row)
    return rows


def shot():
    heights = {}
    for i, (name, bar) in enumerate(cases):
        surf, crisp, blurred, sample, tops = scan_bar(bar)
        surf.write_to_png(f"{out}bar{i}.png")
        h = bar.get_allocated_height()
        heights[name] = h
        area = h - 1  # the background area stops above the 1 px bottom border
        want_top = (area + 1) // 2 - 6
        check(crisp >= 50 and blurred == 0,
              f"{name}: {h} px bar, {crisp} columns of whole-pixel stripes, {blurred} blurred ({sample})")
        check(tops == {want_top}, f"{name}: band starts at row {sorted(tops)}, centered is {want_top}")
    print(f"INFO {tag} bar heights: {heights}")
    check(len({h % 2 for h in heights.values()}) == 2, "bars of both parities were rendered")
    check(heights["title, has-subtitle off"] < heights["title + close box"],
          f"a compact bar keeps its own height ({heights['title, has-subtitle off']} px "
          f"< {heights['title + close box']} px)")

    # Lutris's "Advanced" label and switch sit on the face, and neither paints
    # over its neighbours (the switch's box reaches 9 px past its allocation).
    ref_bar = cases[-1][1]
    ref_surf = scan_bar(ref_bar)[0]
    ref_save = crop(ref_surf, ref_bar.get_allocation(), save_button(ref_bar))
    for name, bar in cases[:2]:
        origin = bar.get_allocation()
        surf = scan_bar(bar)[0]
        data, stride = surf.get_data(), surf.get_stride()
        label, sw, save = find(bar, Gtk.Label, "Advanced"), find(bar, Gtk.Switch), save_button(bar)
        la, sa = label.get_allocation(), save.get_allocation()
        x0, x1 = la.x - origin.x - 6, sa.x - origin.x
        stripes = sum(1 for x in range(x0, x1)
                      if "WGWGWG" in "".join("W" if data[y * stride + x * 4 + 1] == 0xFF else
                                              "G" if data[y * stride + x * 4 + 1] == 0x77 else "."
                                              for y in range(origin.height)))
        check(stripes == 0, f"{name}: no stripes from the Advanced label to Save ({stripes} columns)")
        want = sprite("check-off", (0xCC, 0xCC, 0xCC))
        got = crop(surf, origin, sw)
        diff = sum(1 for y in range(12) for x in range(14) if got[y][x] != want[y][x]) if len(got) == 12 else -1
        check(diff == 0, f"{name}: header switch is check-off.png on the #CCCCCC face ({diff} px differ)")
        diff = sum(1 for r1, r2 in zip(crop(surf, origin, save), ref_save) for p1, p2 in zip(r1, r2) if p1 != p2)
        check(diff == 0, f"{name}: Save button unclipped, same as alone ({diff} px differ)")
        right = la.x - origin.x + la.width
        label_px = sum(1 for y in range(origin.height) for x in range(right - 12, right)
                       if data[y * stride + x * 4 + 1] < 0x80)
        check(label_px > 10, f"{name}: end of the Advanced label still drawn ({label_px} dark px)")

    names = {"off": "check-off", "on": "check-on",
             "off-disabled": "check-off-disabled", "on-disabled": "check-on-disabled"}
    drawn = {}
    for state, sw in states.items():
        a = sw.get_allocation()
        check((a.width, a.height) == (14, 12), f"switch {state}: allocation {a.width}x{a.height} is 14x12")
        surf = cairo.ImageSurface(cairo.FORMAT_RGB24, a.width, a.height)
        cr = cairo.Context(surf)
        cr.set_source_rgb(0xDD / 255, 0xDD / 255, 0xDD / 255)
        cr.paint()
        sw.draw(cr)
        surf.write_to_png(f"{out}switch-{state}.png")
        data, stride = surf.get_data(), surf.get_stride()
        got = [[(data[y * stride + x * 4 + 2], data[y * stride + x * 4 + 1], data[y * stride + x * 4])
                for x in range(a.width)] for y in range(a.height)]
        drawn[state] = got
        want = sprite(names[state])
        if (a.width, a.height) == (14, 12):
            diff = sum(1 for y in range(12) for x in range(14) if got[y][x] != want[y][x])
            check(diff == 0, f"switch {state}: matches {names[state]}.png ({diff} px differ)")
    check(drawn["off"] != drawn["on"], "switch on and off draw differently")
    check(drawn["off-disabled"] != drawn["on-disabled"], "disabled switch on and off draw differently")

    for width, height, sw, row in filled:
        want = sprite("check-on" if sw.get_active() else "check-off")
        a, r = sw.get_allocation(), row.get_allocation()
        surf = cairo.ImageSurface(cairo.FORMAT_RGB24, r.width, r.height)
        cr = cairo.Context(surf)
        cr.set_source_rgb(0xDD / 255, 0xDD / 255, 0xDD / 255)
        cr.paint()
        row.draw(cr)
        data, stride = surf.get_data(), surf.get_stride()
        rtl = sw.get_direction() == Gtk.TextDirection.RTL
        side = "right" if rtl else "left"
        x0 = a.x - r.x + (a.width - 14 if rtl else 0)
        top, bottom = a.y - r.y, a.y - r.y + a.height
        drawn = [(x, y) for y in range(r.height) for x in range(r.width) if data[y * stride + x * 4 + 1] != 0xDD]
        xs = {x for x, _ in drawn}
        ys = sorted({y for _, y in drawn})
        size_ok = (a.width, a.height) == (width, height)
        label = f"switch {'RTL' if rtl else 'LTR'}: {a.width}x{a.height} (expected {width}x{height})"
        if height % 2 == 0:
            # Even heights: the sprite is centered on whole pixels.
            y0 = top + (height - 12) // 2
            diff = sum(1 for y in range(12) for x in range(14)
                       if (data[(y0 + y) * stride + (x0 + x) * 4 + 2], data[(y0 + y) * stride + (x0 + x) * 4 + 1],
                           data[(y0 + y) * stride + (x0 + x) * 4]) != want[y][x])
            want_px = sum(1 for row_pixels in want for pixel in row_pixels if pixel != (0xDD,) * 3)
            check(size_ok and diff == 0 and len(drawn) == want_px,
                  f"{label}, centered on whole pixels at the {side} ({diff} px differ, {len(drawn)} drawn px)")
        else:
            # Odd heights: centered on a half pixel, so slightly soft
            # vertically (accepted, #367/#369); still exact horizontally.
            centered = ys and ys[0] - top == bottom - 1 - ys[-1] and len(ys) == 13
            columns = xs <= set(range(x0, x0 + 14))
            check(size_ok and centered and columns,
                  f"{label}, centered at the {side} with a half-pixel soft edge "
                  f"(rows {ys[0] - top if ys else None}..{ys[-1] - top if ys else None} of {height}, "
                  f"{len(xs - set(range(x0, x0 + 14)))} columns outside)")

    def ink_rows(container, x0, x1):
        a = container.get_allocation()
        surf = cairo.ImageSurface(cairo.FORMAT_RGB24, a.width, a.height)
        cr = cairo.Context(surf)
        cr.set_source_rgb(0xDD / 255, 0xDD / 255, 0xDD / 255)
        cr.paint()
        container.draw(cr)
        data, stride = surf.get_data(), surf.get_stride()
        ys = [y for y in range(a.height) if any(data[y * stride + x * 4 + 1] < 0x80 for x in range(x0, x1))]
        return surf, (ys[0] + ys[-1]) / 2

    a = accounts.get_allocation()
    la, sa = accounts_label.get_allocation(), accounts_switch.get_allocation()
    surf, label_mid = ink_rows(accounts, la.x - a.x, la.x - a.x + la.width)
    surf.write_to_png(f"{out}accounts.png")
    _, box_mid = ink_rows(accounts, sa.x - a.x, sa.x - a.x + sa.width)
    ra = reference.get_allocation()
    _, ref_label_mid = ink_rows(reference, 24, ra.width)
    _, ref_box_mid = ink_rows(reference, 0, 20)
    offset, ref_offset = box_mid - label_mid, ref_box_mid - ref_label_mid
    check(abs(offset - ref_offset) <= 1.0,
          f"Lutris Accounts row ({a.height} px): check box sits {offset:+} px from its label's ink, "
          f"a GtkCheckButton {ref_offset:+} px")
    Gtk.main_quit()


GLib.timeout_add(600, shot)
Gtk.main()
sys.exit(1 if failures else 0)
