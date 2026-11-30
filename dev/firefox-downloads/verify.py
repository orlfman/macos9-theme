#!/usr/bin/env python3
"""Checks what probe.py recorded for the Firefox downloads button and panel.

usage: verify.py EVIDENCE-DIR LABEL   (exit 1 on a failure)

SPDX-License-Identifier: BSD-2-Clause
"""

from __future__ import annotations

import json
import pathlib
import sys

from PIL import Image, ImageChops

DEEP, FOCUS, WHITE, PRESSED = "rgb(51, 51, 153)", "rgb(102, 102, 204)", "rgb(255, 255, 255)", "rgb(102, 102, 102)"
failures = 0
total = 0


def check(name: str, ok: bool, detail: object = "") -> None:
    global failures, total
    total += 1
    failures += not ok
    print(f"{'ok     ' if ok else 'FAIL   '}{name}" + ("" if ok else f": {detail}"))


def main() -> int:
    folder, label = pathlib.Path(sys.argv[1]), sys.argv[2]
    state = json.loads((folder / "state.json").read_text())
    print(f"# {label} GTK theme, accent left alone: {state['token']['attention']}")

    def colors(name: str, **expected: str) -> None:
        got = {key: state[name][key] for key in expected}
        check(f"{name}: {', '.join(expected)}", got == expected, got)

    check("a real download finished", state["success"]["attention"] == "success", state["success"])
    check("a real download is half done", state["progress"]["progress"] and "50%" in state["progress"]["pie"], state["progress"])
    colors("idle", iconFill=DEEP, finishFill=FOCUS, finishStroke=FOCUS)
    colors("success", iconFill=FOCUS, startStroke=FOCUS, label="rgb(17, 17, 17)")
    colors("success-hover", iconFill=FOCUS)
    colors("success-pressed", buttonBackground=PRESSED, iconFill=WHITE, label=WHITE, startFill=WHITE,
           startStroke=WHITE, finishFill=WHITE, finishStroke=WHITE)
    colors("progress", ringFill=DEEP)
    check("progress: Lavender pie", state["progress"]["pie"].startswith(f"conic-gradient({FOCUS}"), state["progress"]["pie"])
    for name in ("progress-pressed", "panel"):
        colors(name, buttonBackground=PRESSED, ringFill=WHITE)
        check(f"{name}: white pie", state[name]["pie"].startswith(f"conic-gradient({WHITE}"), state[name]["pie"])
    check("the panel is open with both downloads", state["panel"]["open"] and state["panel"]["items"] == 2, state["panel"])
    badges = {state[name]["badgeFill"] for name in ("info", "warning", "severe")}
    check("the info, warning and severe badges keep their own colors", len(badges) == 3 and not badges & {DEEP, FOCUS}, badges)
    check("the color is only changed for this button", state["token"]["attention"] not in ("", "#333399", "#6666CC"), state["token"])

    # The list is inside the panel with the same space on both sides.
    panel_list, view = state["panel"]["list"], state["panel"]["view"]
    left, right = panel_list["left"] - view["left"], view["right"] - panel_list["right"]
    check("the panel's list has equal side gaps", right > 0 and abs(left - right) <= 1, (left, right))

    # Painted pixels: only the icon changes between these two states.
    idle, done = (Image.open(folder / f"{name}.png").convert("RGB") for name in ("idle", "success"))
    bounds = ImageChops.difference(idle, done).getbbox()
    small = bounds is not None and bounds[2] - bounds[0] <= 24 and bounds[3] - bounds[1] <= 24
    check("only the icon changes when a download finishes", small, bounds)
    if small:
        def count(image: Image.Image, color: tuple[int, int, int]) -> int:
            area = image.crop(bounds)
            return sum(n for n, c in area.getcolors(area.width * area.height) if c == color)

        check("the idle icon is painted #333399", count(idle, (0x33, 0x33, 0x99)) >= 5)
        check("the finished icon is painted #6666CC", count(done, (0x66, 0x66, 0xCC)) >= 5)

    print(f"{label}: {total - failures} of {total} passed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
