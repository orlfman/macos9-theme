#!/usr/bin/env python3
"""Probe for the Firefox downloads button and panel (check-firefox-downloads.sh).

Runs real downloads from a local server (one finishes, one stays halfway) and
records computed colors and screenshots of every state of the toolbar button.

SPDX-License-Identifier: BSD-2-Clause
"""

from __future__ import annotations

import http.server
import json
import os
import pathlib
import shutil
import sys
import threading

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "firefox-m1"))
from probe import Marionette, shoot  # noqa: E402

release = threading.Event()


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self) -> None:
        size = 400_000
        self.send_response(200)
        self.send_header("Content-Type", "application/octet-stream")
        self.send_header("Content-Length", str(size))
        self.end_headers()
        if self.path.startswith("/slow"):
            self.wfile.write(b"x" * (size // 2))
            self.wfile.flush()
            release.wait(90)
        else:
            self.wfile.write(b"x" * size)

    def log_message(self, *args: object) -> None:
        pass


# Computed colors of each part of the button in its current state.
COLORS = """
  const button = document.getElementById("downloads-button");
  const css = id => getComputedStyle(document.getElementById(id));
  const colors = () => ({
    attention: button.getAttribute("attention"),
    progress: button.hasAttribute("progress"),
    open: button.hasAttribute("open"),
    buttonBackground: getComputedStyle(button).backgroundColor,
    iconFill: css("downloads-indicator-icon").fill,
    ringFill: css("downloads-indicator-progress-outer").fill,
    pie: css("downloads-indicator-progress-inner").backgroundImage,
    startFill: css("downloads-indicator-start-image").fill,
    startStroke: css("downloads-indicator-start-image").stroke,
    finishFill: css("downloads-indicator-finish-image").fill,
    finishStroke: css("downloads-indicator-finish-image").stroke,
    badgeFill: getComputedStyle(button.querySelector(".toolbarbutton-badge")).fill,
    label: getComputedStyle(button.querySelector(".toolbarbutton-text")).color,
  });
  const box = e => (({left, right, top, bottom}) => ({left, right, top, bottom}))(e.getBoundingClientRect());
  const locked = states => {
    for (const s of states) InspectorUtils.addPseudoClassLock(button, s);
    const result = colors();
    InspectorUtils.clearPseudoClassLocks(button);
    return result;
  };
"""


def main() -> int:
    out = pathlib.Path(os.environ["M9_DL_DIR"])
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    server.daemon_threads = True
    threading.Thread(target=server.serve_forever, daemon=True).start()
    base = f"http://127.0.0.1:{server.server_port}"
    m = Marionette(int(os.environ["M9_MARIONETTE_PORT"]))
    result: dict = {}
    try:
        m.send("WebDriver:NewSession", {"capabilities": {}})
        m.send("Marionette:SetContext", {"value": "chrome"})

        def run(script: str, *args: object) -> dict:
            value = m.exec_chrome(
                "const done = arguments[arguments.length - 1]; (async () => {"
                "const wait = ms => new Promise(r => setTimeout(r, ms));"
                "const until = async f => { for (let i = 0; i < 150 && !f(); i++) await wait(100);"
                " if (!f()) throw new Error('timed out: ' + f); };"
                + COLORS + script + "})().catch(e => done({error: String(e)}));",
                list(args),
                async_mode=True,
            )
            if isinstance(value, dict) and "error" in value:
                raise RuntimeError(value["error"])
            return value

        result["idle"] = run("""
            await window.delayedStartupPromise;
            CustomizableUI.addWidgetToArea("downloads-button", "nav-bar", 4);
            Services.prefs.setBoolPref("browser.download.autohideButton", false);
            Services.prefs.setBoolPref("browser.download.alwaysOpenPanel", false);
            DownloadsButton.initializeIndicator();
            await wait(600);
            done(colors());
        """)
        shoot(out / "idle.png")

        # A finished download: the state in the user's screenshot.
        start = """
            const {Downloads} = ChromeUtils.importESModule("resource://gre/modules/Downloads.sys.mjs");
            const list = await Downloads.getList(Downloads.PUBLIC);
            const download = await Downloads.createDownload({source: arguments[0], target: arguments[1]});
            await list.add(download);
        """
        result["success"] = run(start + """
            await download.start();
            await until(() => button.getAttribute("attention") == "success" && !button.hasAttribute("notification"));
            await wait(300);
            done(colors());
        """, f"{base}/done.bin", str(out / "done.bin"))
        shoot(out / "success.png")
        result["success-hover"] = run("done(locked([':hover']));")
        result["success-pressed"] = run("done(locked([':hover', ':active']));")
        run("InspectorUtils.addPseudoClassLock(button, ':hover'); InspectorUtils.addPseudoClassLock(button, ':active'); done({});")
        shoot(out / "success-pressed.png")
        run("InspectorUtils.clearPseudoClassLocks(button); done({});")

        # Only the attribute is needed for the badges; real ones need malware.
        for level in ("info", "warning", "severe"):
            result[level] = run("button.setAttribute('attention', arguments[0]); await wait(200); done(colors());", level)
            shoot(out / f"{level}.png")
        run("button.setAttribute('attention', 'success'); done({});")

        # Half of a real download has arrived and the rest is held back.
        result["progress"] = run(start + """
            download.start().catch(() => {});
            await until(() => button.hasAttribute("progress") && !button.hasAttribute("notification") && download.progress >= 40);
            await wait(800);
            done(colors());
        """, f"{base}/slow.bin", str(out / "slow.bin"))
        shoot(out / "progress.png")
        result["progress-pressed"] = run("done(locked([':hover', ':active']));")

        result["panel"] = run("""
            DownloadsPanel.showPanel();
            await until(() => DownloadsPanel.panel.state == "open");
            await wait(600);
            const item = document.querySelector("#downloadsListBox richlistitem");
            const style = e => e ? getComputedStyle(e) : null;
            const bar = document.querySelector("#downloadsPanel .downloadProgress");
            const footer = document.getElementById("downloadsHistory");
            done({...colors(),
              items: document.querySelectorAll("#downloadsListBox richlistitem").length,
              listBackground: style(document.getElementById("downloadsListBox")).backgroundColor,
              itemColor: style(item).color,
              fillColor: style(bar).getPropertyValue("--download-progress-fill-color"),
              trough: style(bar).backgroundColor,
              bar: getComputedStyle(bar, "::-moz-progress-bar").backgroundImage,
              barColor: getComputedStyle(bar, "::-moz-progress-bar").backgroundColor,
              footerColor: style(footer)?.color,
              list: box(document.getElementById("downloadsListBox")),
              view: box(document.getElementById("downloadsPanel-mainView")),
            });
        """)
        shoot(out / "panel.png")
        shutil.copy(out / "panel.png", os.environ["M9_OUT"])
        run("DownloadsPanel.hidePanel(); await wait(300); done({});")

        # The same color marks other things, such as the bookmarked star.
        result["token"] = run("""
            const root = getComputedStyle(document.documentElement);
            done({attention: root.getPropertyValue("--toolbarbutton-icon-fill-attention").trim(),
                  attentionText: root.getPropertyValue("--toolbarbutton-icon-fill-attention-text").trim()});
        """)
    finally:
        (out / "state.json").write_text(json.dumps(result, indent=2) + "\n")
        release.set()
        m.close()
        server.shutdown()
        server.server_close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
