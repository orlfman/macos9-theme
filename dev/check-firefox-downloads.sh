#!/bin/bash
# Firefox downloads button and panel (AUDIT #379-#380): runs real downloads
# from a local server in isolated nested KWin and checks the finished,
# in-progress, hover, pressed and open states, the animation colors, the
# badges and the panel's list. Firefox takes the color from the GTK theme's
# accent unless the theme sets it, so this runs with Platinum and Breeze.
#
# Never touches your Firefox profiles or the live desktop session.
#   usage: check-firefox-downloads.sh [CHROME-FOLDER]   (exit 1 on a failure)
#
# SPDX-License-Identifier: BSD-2-Clause
set -euo pipefail
dev=$(dirname "$(readlink -f "$0")")
project=$(dirname "$dev")
chrome=$(readlink -f "${1:-$project/firefox/chrome}")
mkdir -p "$dev/build"
evidence=$(mktemp -d "$dev/build/firefox-downloads.XXXXXX")
echo "Firefox downloads evidence: $evidence"
status=0
for theme in Platinum Breeze; do
    out=$evidence/$theme
    mkdir "$out"
    if ! M9_GTK_THEME=$theme M9_USERCHROME=$chrome M9_TIMEOUT=150 \
        M9_MARIONETTE_SCRIPT="M9_DL_DIR='$out' python3 -I -W error '$dev/firefox-downloads/probe.py'" \
        "$dev/firefox-test.sh" "downloads-$theme" > "$out/run.log" 2>&1; then
        echo "FAIL   the $theme run didn't finish (see $out/run.log)"
        status=1
        continue
    fi
    python3 -I -W error "$dev/firefox-downloads/verify.py" "$out" "$theme" || status=1
done
exit "$status"
