#!/bin/bash
# Checks the Kate color theme (dev/katecheck.cpp) against every format of
# every language in the installed KSyntaxHighlighting: 4.5:1 contrast for
# normal and selected text, on the editor's tints and on marked lines, a
# visible selection everywhere, and no unused overrides (AUDIT #370-#374).
# Languages come and go with KDE Frameworks, so run it again after an update.
# Nothing is installed or read from your own settings. XDG_DATA_DIRS stays:
# some distributions keep the language files there. A same-named theme in it
# that wins over this one stops the check instead of being checked.
#   usage: check-kate.sh [THEME-FILE]   (exit 1 on a failure)
set -euo pipefail
dev=$(dirname "$(readlink -f "$0")")
project=$(dirname "$dev")
theme=$(readlink -f "${1:-$project/extras/kate/PlatinumLavender.theme}")
mkdir -p "$dev/build"
# shellcheck disable=SC2046
g++ -std=c++20 -O1 -fPIC -Wall -Wextra "$dev/katecheck.cpp" -o "$dev/build/katecheck" \
    $(pkg-config --cflags --libs Qt6Gui) -I/usr/include/KF6/KSyntaxHighlighting -lKF6SyntaxHighlighting
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
staged=$work/org.kde.syntax-highlighting/themes/candidate.theme
mkdir -p "${staged%/*}"
cp -- "$theme" "$staged"
python3 -I "$project/scripts/kate_theme.py" validate "$staged"
XDG_DATA_HOME=$work "$dev/build/katecheck" "$staged"
