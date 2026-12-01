#!/bin/bash
# Installs the Platinum theme for KDE Plasma 6.8 for the current user, all
# inside your home (no root):
#   - the Platinum application style and window decoration (Qt and KWin
#     plugins, built here) in ~/.local/lib/macos9-theme, and the Platinum
#     style for Qt Quick apps (menus, tooltips, switches; KDE's style for
#     the rest) next to them
#   - Platinum Global Menu and a Plasma login script for the plugins
#     (~/.config/plasma-workspace/env/macos9-theme.sh)
#   - the Platinum color scheme, Plasma style, menu bar piece widget,
#     the Platinum Lavender terminal palette for Kwi and Konsole, the
#     matching color theme for Kate and KWrite,
#     WhiteSur Lavender icon themes, bundled cursors, and the Platinum
#     global theme (menu bar, dock, and wallpaper), and the named GTK 3 and 4 theme
# Run it again to update. When Platinum is not your active global theme,
# nothing is switched to unless you ask (--apply). When Platinum is already
# your active global theme, a plain install also selects WhiteSur-lavender
# once for both KDE and GTK (recording your prior KDE and GTK icon settings
# first without changing panels, wallpaper, cursors, or other settings; later
# updates preserve any icon theme you pick afterwards). uninstall.sh removes
# everything this installed and puts back anything it moved aside.
#
# usage: install.sh [--apply [--apple-menu-icon] [--sound-theme]] [--dry-run]
#        install.sh --firefox [--profile PROFILE] [--list] [--dry-run]
#   --firefox  choose Firefox-only mode first, then pass Firefox options
#   (default)  install or update all theme files. If Platinum is already the
#              active global theme, also selects WhiteSur-lavender-light icons once
#              for KDE and GTK without touching panels, wallpaper, cursors, or
#              other theme settings, and (with a single top-panel Applications
#              Menu) puts About This Computer first in its application favorites
#              if not already pinned.
#   --apply    switch to Platinum, setting up its panels, wallpaper, cursors,
#              icons and title bar buttons. If Platinum is already active,
#              upgrade an eligible global menu without resetting the panels.
#              Settings are backed up first. Uninstall restores the original
#              layout after a full switch or keeps the panel after an in-place swap.
#   --apple-menu-icon
#              with --apply: show the icon theme's folder-apple (Apple's logo,
#              shipped by WhiteSur) on the Apple-menu stand-in instead of the
#              neutral default. Off unless you ask; uninstall puts the old icon back.
#   --sound-theme
#              with --apply: install and select Big Sur system sounds. Reuse
#              the project cache or fetch the pinned release on the first run.
#   --dry-run  only show what would be done
#   -h, --help show this help
#
# The style and the decoration only load after you log out and back in once
# (the login script has to run). Installing, logging in again, then running
# install.sh --apply gives the cleanest switch.
#
# SPDX-License-Identifier: BSD-2-Clause
set -euo pipefail
umask 022
program=install.sh
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)

if [[ ${1:-} == --firefox ]]; then
    shift
    exec "$here/firefox/install.sh" "$@"
fi

usage() {
    sed -n '/^# usage:/,/^# *-h, --help/s/^# \{0,1\}//p' "$0"
}

apply=0
apple_icon=0
sound_theme=0
dry=0
for arg in "$@"; do
    case $arg in
        --apply) apply=1 ;;
        --apple-menu-icon) apple_icon=1 ;;
        --sound-theme) sound_theme=1 ;;
        --dry-run) dry=1 ;;
        -h | --help) usage; exit 0 ;;
        *) usage >&2; exit 2 ;;
    esac
done

# shellcheck source=scripts/common.sh
source "$here/scripts/common.sh"
# shellcheck source=scripts/global-menu.sh
source "$here/scripts/global-menu.sh"
# shellcheck source=scripts/apple-menu-icon.sh
source "$here/scripts/apple-menu-icon.sh"
# shellcheck source=scripts/about-favorite.sh
source "$here/scripts/about-favorite.sh"
dry_run=$dry
if ((apple_icon && !apply)); then
    usage >&2
    die "--apple-menu-icon only works together with --apply; nothing was changed"
fi

if ((sound_theme && !apply)); then
    usage >&2
    die "--sound-theme only works together with --apply; nothing was changed"
fi
if ((sound_theme)); then
    targets+=("dir"$'\t'"$sound_theme_dir")
fi

refuse_root
need_pkg \
    g++:gcc pkg-config:pkgconf install:coreutils ldd:glibc readlink:coreutils \
    mktemp:coreutils tar:tar sha256sum:coreutils python3:python \
    flock:util-linux kreadconfig6:kconfig kwriteconfig6:kconfig
if ((apply)); then
    need_pkg plasma-apply-lookandfeel:plasma-workspace
fi

# Preflight Qt 6, KF6CoreAddons, moc, and KDecoration 3 development files
# before fetching, locking, or writing anything (#136).
preflight_plugin_build() {
    local missing=() moc_bin
    if ! pkg-config --exists Qt6Core Qt6Gui Qt6Widgets 2> /dev/null; then
        missing+=("Qt6Core/Qt6Gui/Qt6Widgets pkg-config modules (Arch package: qt6-base)")
    else
        moc_bin=$(pkg-config --variable=libexecdir Qt6Core 2> /dev/null)/moc
        [[ -x $moc_bin ]] || missing+=("Qt 6 moc (${moc_bin:-moc}; Arch package: qt6-base)")
    fi
    pkg-config --exists Qt6Quick Qt6Qml 2> /dev/null ||
        missing+=("Qt6Quick/Qt6Qml pkg-config modules (Arch package: qt6-declarative)")
    pkg-config --exists KF6CoreAddons 2> /dev/null ||
        missing+=("KF6CoreAddons pkg-config module (Arch package: kcoreaddons)")
    if [[ ! -r /usr/include/KDecoration3/KDecoration3/Decoration ]] ||
        ! g++ -std=c++20 -x c++ - -I/usr/include/KDecoration3 -lkdecorations3 -o /dev/null <<< 'int main() { return 0; }' 2> /dev/null; then
        missing+=("KDecoration 3 headers or libkdecorations3 (Arch package: kdecoration)")
    fi
    if ((${#missing[@]})); then
        local joined
        joined=$(printf '%s; ' "${missing[@]}")
        die "missing required C++/Qt/KDE build prerequisites: ${joined%; }. Install the missing Arch package(s) and try again; nothing was changed"
    fi
}
build=""
trap '[[ -z $build ]] || rm -rf -- "$build"' EXIT
if [[ -z ${M9_PREBUILT:-} ]]; then
    preflight_plugin_build
    need_pkg cmake:cmake ninja:ninja msgfmt:gettext plasmawindowed:plasma-workspace \
        dbus-run-session:dbus timeout:coreutils
    build=$(mktemp -d)
    if ! "$here/plasma/build-global-menu.sh" "$build/global-menu" --configure-only > "$build/global-menu-configure.log" 2>&1; then
        cat "$build/global-menu-configure.log" >&2
        die "couldn't configure Platinum Global Menu. Check the CMake development files (Arch packages: extra-cmake-modules, libplasma, plasma-workspace, ki18n, kwindowsystem, kconfig, qt6-base and qt6-declarative); nothing was changed"
    fi
fi

about_source=$here/apps/about-this-computer
if [[ -z ${M9_PREBUILT:-} ]]; then
    if ! cmake -S "$about_source" -B "$build/about" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
            > "$build/about-configure.log" 2>&1; then
        cat "$build/about-configure.log" >&2
        die "couldn't configure About This Computer. Check the CMake development files (Arch packages: kconfig, kcoreaddons, kiconthemes, kwindowsystem and qt6-base); nothing was changed"
    fi
fi
[[ -s $about_source/platinum.about.desktop.in ]] ||
    die "the About This Computer desktop entry is missing; nothing was changed"

# Verify the exact reviewed archive before touching the installation, even
# on a dry run. This covers every cursor image and alias.
cursor_archive=$here/cursors/macOS-cursors.tar.xz
if ! cursor_sum=$(sha256sum < "$cursor_archive") ||
    [[ ${cursor_sum%% *} != 522ddd78562e4eadd0984cf743bd77f7efd8938c957227e780e2c48898c5ad3f ]]; then
    die "the bundled cursor archive is missing or has changed. Restore $cursor_archive from the project and try again; nothing was changed"
fi

for wallpaper_id in "${wallpaper_ids[@]}"; do
    wallpaper_source=$here/wallpapers/$wallpaper_id
    [[ -r $wallpaper_source/metadata.json && -r $wallpaper_source/contents/images/3840x2160.jxl ]] ||
        die "couldn't find the Platinum wallpaper package in $wallpaper_source"
done

gtk_source=$here/gtk/Platinum
python3 -I "$here/scripts/gtk_theme.py" validate "$gtk_source" || die "GTK 3 and GTK 4 package preflight failed"
[[ ! -L $gtk_theme_dir ]] || die "$gtk_theme_dir is a symbolic link; cannot install into it"

terminal_scheme_source=$here/extras/terminal/$terminal_scheme
[[ -r $terminal_scheme_source && -f $terminal_scheme_source ]] ||
    die "couldn't find the Platinum Lavender terminal palette at $terminal_scheme_source; nothing was installed"

kate_theme_source=$here/extras/kate/$kate_theme
[[ -r $kate_theme_source && -f $kate_theme_source ]] ||
    die "couldn't find the Platinum Lavender Kate theme at $kate_theme_source; nothing was installed"
# Check a private copy and install that copy, so a change to the checkout
# while this runs can't install a file that wasn't checked (AUDIT.md #378).
[[ -n $build ]] || build=$(mktemp -d)
kate_theme_checked=$build/$kate_theme
cp -- "$kate_theme_source" "$kate_theme_checked" ||
    die "couldn't copy the Platinum Lavender Kate theme from $kate_theme_source; nothing was installed"
python3 -I "$here/scripts/kate_theme.py" validate "$kate_theme_checked" ||
    die "the Platinum Lavender Kate theme is damaged or incomplete; nothing was installed. The file is $kate_theme_source"

# Verify WhiteSur Lavender builder, custom icon layer, and upstream source
# before touching anything, even on a dry run (AUDIT.md #110).
# Resolution order:
#   1. M9_PREBUILT/icons (test-only prebuilt shortcut)
#   2. M9_WHITESUR_UPSTREAM (explicit local checkout; never fetched into)
#   3. Cache at $cache/macos9-theme/WhiteSur-icon-theme (auto-fetches exact
#      reviewed commit on real run if missing; --dry-run never downloads).
whitesur_remote=${M9_WHITESUR_REMOTE:-https://github.com/vinceliuice/WhiteSur-icon-theme.git}
whitesur_cache=$cache/macos9-theme/WhiteSur-icon-theme
whitesur_custom_dir=${M9_ICON_CUSTOM_DIR:-$here/icons/custom}
use_prebuilt_icons=0
whitesur_need_fetch=0
whitesur_upstream=""
if [[ -n ${M9_PREBUILT:-} && -r $M9_PREBUILT/icons/$icon_base_id/index.theme ]]; then
    use_prebuilt_icons=1
else
    [[ -x $here/icons/build-whitesur-lavender.sh && -x $here/icons/fetch-whitesur.sh && -r $here/icons/whitesur-lavender.py && -r $here/icons/whitesur-pin.json ]] ||
        die "WhiteSur Lavender builder files are missing in $here/icons; nothing was changed"
    # Preflight every icon builder/verifier tool and Python/GTK module BEFORE
    # taking the lock, cleaning temporaries, fetching, or placing files (#118).
    python3 -I "$here/icons/whitesur-lavender.py" --preflight "$whitesur_custom_dir" ||
        exit 1
    pinned_whitesur=$(python3 -I "$here/icons/whitesur-lavender.py" --print-pin) ||
        die "couldn't read pinned WhiteSur commit from $here/icons/whitesur-pin.json; nothing was changed"
    python3 -I "$here/icons/whitesur-lavender.py" --validate-custom "$whitesur_custom_dir" ||
        die "custom icon layer validation failed ($whitesur_custom_dir); nothing was changed"
    if [[ -n ${M9_WHITESUR_UPSTREAM:-} ]]; then
        whitesur_upstream=$M9_WHITESUR_UPSTREAM
        [[ -d $whitesur_upstream ]] ||
            die "upstream WhiteSur clone not found at $whitesur_upstream; nothing was changed"
        up_real=$(realpath -m -- "$whitesur_upstream")
        up_ceil=$(dirname -- "$up_real")
        up_gdir=$(GIT_CEILING_DIRECTORIES="$up_ceil" git -C "$up_real" rev-parse --absolute-git-dir 2> /dev/null || true)
        [[ -n $up_gdir && ( $up_gdir == "$up_real" || $up_gdir == "$up_real/.git" ) ]] ||
            die "upstream WhiteSur at $whitesur_upstream is not a valid git repository; nothing was changed"
        actual_whitesur=$(GIT_CEILING_DIRECTORIES="$up_ceil" git -C "$up_real" rev-parse --verify "HEAD^{commit}" 2> /dev/null || true)
        [[ $actual_whitesur == "$pinned_whitesur" ]] ||
            die "upstream WhiteSur at $whitesur_upstream is at ${actual_whitesur:-invalid}, expected reviewed pin $pinned_whitesur; nothing was changed"
    else
        whitesur_upstream=$whitesur_cache
        fetch_state=$("$here/icons/fetch-whitesur.sh" --check-only "$pinned_whitesur" "$whitesur_cache" "$whitesur_remote") ||
            die "cached WhiteSur check failed; nothing was changed"
        [[ $fetch_state == NEEDS_FETCH ]] && whitesur_need_fetch=1
    fi
fi

# Refuse to start or resume an install while an earlier uninstall.sh is unfinished (#140).
check_unfinished_uninstall() {
    if [[ -e $uninstall_marker || -L $uninstall_marker || -e $restore_decision_file || -L $restore_decision_file ]]; then
        die "an earlier uninstall.sh did not finish. Run uninstall.sh again to complete removal before running install.sh; nothing was changed"
    fi
    if [[ -f $icon_adoption && ! -L $icon_adoption ]]; then
        local tx_line tx_phase tx_dec
        tx_line=$(python3 -I "$icon_prefs" read-tx-status "$icon_adoption") ||
            die "couldn't read $icon_adoption; nothing was changed"
        IFS=$'\t' read -r tx_phase tx_dec <<< "$tx_line"
        if [[ $tx_phase == restoring || $tx_phase == restored || $tx_dec == restore_backup ]]; then
            die "an earlier uninstall.sh did not finish (icon transaction phase: $tx_phase). Run uninstall.sh again to complete removal before running install.sh; nothing was changed"
        fi
    fi
}

((dry_run)) && note "Dry run: nothing is changed."
# Everything that could stop the install halfway is checked first.
check_unfinished_uninstall
check_target_parents
check_backup_links
reuse_sound_theme=0
if ((sound_theme)); then
    # An existing sounds/bigsur must already be the pinned release; checked
    # from its contents, so a dry run and an offline run see it too.
    check_sound_theme_dir "nothing was changed"
    if [[ -d $sound_theme_dir ]]; then
        reuse_sound_theme=1
        plan "reuse the installed Big Sur sound theme at $sound_theme_dir"
    elif ((dry_run)); then
        sound_plan=$(python3 -I "$sound_theme_tool" prepare "$sound_theme_root" "") ||
            die "couldn't verify the Big Sur sound theme; nothing was installed"
        plan "$sound_plan"
    else
        [[ -n $build ]] || build=$(mktemp -d)
        python3 -I "$sound_theme_tool" prepare "$sound_theme_root" "$build/sound-theme" ||
            die "couldn't obtain the Big Sur sound theme; nothing was installed"
    fi
fi
if ((!dry_run && !use_prebuilt_icons && whitesur_need_fetch)); then
    # Fetch into cache (with its own per-cache flock) before creating $state/lock,
    # so an offline miss leaves $HOME completely unchanged (#116, #122).
    "$here/icons/fetch-whitesur.sh" "$pinned_whitesur" "$whitesur_cache" "$whitesur_remote" > /dev/null ||
        die "couldn't obtain pinned WhiteSur commit $pinned_whitesur; nothing was installed"
fi
take_lock
check_unfinished_uninstall
read_menu_layout_mode
manifest_load
check_record_paths
resume_panel_shell || die "couldn't restart Plasma's shell after the previous panel operation"
remove_temporaries
reconcile_displaced
# Again under the lock, after recovering an interrupted run.
if ((sound_theme)); then
    check_sound_theme_dir "the existing sound theme was kept"
    if ((reuse_sound_theme)) && [[ ! -d $sound_theme_dir ]]; then
        die "the Big Sur sound theme disappeared during preflight; rerun the installer"
    fi
fi

# Build the plugins and WhiteSur Lavender icons in a temporary folder before
# installing anything.
if ((dry_run)); then
    plan "build the application style, window decoration, Platinum Global Menu and About This Computer"
    if ((use_prebuilt_icons)); then
        plan "stage prebuilt WhiteSur Lavender icon themes"
    else
        if ((whitesur_need_fetch)); then
            plan "fetch pinned WhiteSur commit $pinned_whitesur from $whitesur_remote into $whitesur_cache"
        fi
        plan "build and verify WhiteSur Lavender icon themes from $whitesur_upstream"
    fi
else
    [[ -n $build ]] || build=$(mktemp -d)
    # Package GTK 3 and GTK 4 with the shared palette and metadata for
    # named-theme lookup. GTK 4 gets its own copy of the GTK 3 artwork and the
    # palette it uses, so each toolkit folder stands alone.
    mkdir -p "$build/gtk-theme"
    cp -R "$gtk_source/"{index.theme,palette.css,gtk-3.0,gtk-4.0} "$build/gtk-theme/"
    python3 -I "$here/scripts/gtk_theme.py" self-contain "$build/gtk-theme/gtk-4.0" ||
        die "couldn't package the GTK 4 theme; nothing was installed"
    mkdir -p "$build/cursors" "$build/icons"
    tar -xJf "$cursor_archive" -C "$build/cursors" "$black_cursor_id" ||
        die "couldn't unpack the bundled cursor theme; nothing was installed"
    if ((use_prebuilt_icons)); then
        icon_source_root=$M9_PREBUILT/icons
    else
        icon_source_root=$build/icons
        M9_ICON_CUSTOM_DIR="$whitesur_custom_dir" "$here/icons/build-whitesur-lavender.sh" "$whitesur_upstream" "$build/icons" > /dev/null ||
            die "building the WhiteSur Lavender icon themes failed; nothing was installed"
        for icon_id in "${icon_theme_ids[@]}"; do
            rm -f "$build/icons/$icon_id/.macos9-whitesur-lavender-build"
        done
    fi
    if [[ -n ${M9_PREBUILT:-} ]]; then # tests only: dev/test-install.sh builds once
        cp -R "$M9_PREBUILT/style" "$M9_PREBUILT/decoration" "$M9_PREBUILT/quick" "$build/"
        mkdir "$build/global-menu"
        cp -R "$M9_PREBUILT/global-menu/plugins" "$M9_PREBUILT/global-menu/plasma_applet_platinum.globalmenu.mo" "$build/global-menu/" ||
            die "Platinum Global Menu build artifacts are missing; nothing was installed"
    else
        "$here/style/build.sh" "$build/style" > /dev/null || die "building the application style failed (needs Qt 6 development files); nothing was installed"
        "$here/decoration/build.sh" "$build/decoration" > /dev/null || die "building the window decoration failed (needs KDecoration 3 development files); nothing was installed"
        "$here/style/quick/build.sh" "$build/quick" > /dev/null || die "building the Qt Quick style failed (needs Qt 6 Quick development files); nothing was installed"
        if ! "$here/plasma/build-global-menu.sh" "$build/global-menu" --build-configured > "$build/global-menu-build.log" 2>&1; then
            cat "$build/global-menu-build.log" >&2
            die "building Platinum Global Menu failed; nothing was installed"
        fi
    fi
    if [[ -n ${M9_PREBUILT:-} ]]; then
        about_artifact=$M9_PREBUILT/about/about-this-computer
    else
        if ! cmake --build "$build/about" > "$build/about-build.log" 2>&1; then
            cat "$build/about-build.log" >&2
            die "building About This Computer failed; nothing was installed"
        fi
        about_artifact=$build/about/about-this-computer
    fi
    about_tasks=${about_artifact%/*}/libplatinum-about-tasks.so
    [[ -s $about_tasks ]] || die "the About This Computer task plugin is missing; nothing was installed"
    [[ -s $about_artifact && -x $about_artifact ]] ||
        die "the About This Computer executable is missing; nothing was installed"
    # Encode the executable as a single argument in the desktop entry.
    if ! python3 -I - "$about_source/platinum.about.desktop.in" "$about_binary" > "$build/platinum.about.desktop" <<'PYEND'
from pathlib import Path
import sys

template, executable = sys.argv[1:]
quoted = ''.join('\\' + c if c in '\\"$`' else c for c in executable)
value = '"' + quoted.replace('\\', '\\\\').replace('%', '%%') + '"'
print(Path(template).read_text().replace('@EXEC@', value), end='')
PYEND
    then
        die "couldn't stage the About This Computer desktop entry; nothing was installed"
    fi
    menu_binary=$build/global-menu/plugins/plasma/applets/platinum.globalmenu.so
    menu_catalog=$build/global-menu/plasma_applet_platinum.globalmenu.mo
    [[ -s $menu_binary && -s $menu_catalog ]] || die "Platinum Global Menu build artifacts are missing; nothing was installed"
    panel_menu fingerprint --plugin "$menu_binary" > "$build/global-menu/runtime.json" ||
        die "couldn't record the Platinum Global Menu runtime; nothing was installed"
    if [[ -z ${M9_PREBUILT:-} ]]; then
        if ! ldd -r "$menu_binary" > "$build/global-menu-links.log" 2>&1 ||
            grep -Eq 'not found|undefined symbol' "$build/global-menu-links.log"; then
            cat "$build/global-menu-links.log" >&2
            die "Platinum Global Menu has unresolved shared-library dependencies; nothing was installed"
        fi
        probe_home=$build/global-menu-probe
        mkdir -m 700 -p "$probe_home/runtime"
        if ! timeout 25 env -u DISPLAY -u WAYLAND_DISPLAY -u QT_STYLE_OVERRIDE \
            -u QT_QUICK_CONTROLS_STYLE -u QML_IMPORT_PATH -u QML2_IMPORT_PATH \
            HOME="$probe_home" XDG_CONFIG_HOME="$probe_home/config" XDG_CONFIG_DIRS=/etc/xdg \
            XDG_DATA_HOME="$probe_home/data" XDG_CACHE_HOME="$probe_home/cache" \
            XDG_STATE_HOME="$probe_home/state" XDG_RUNTIME_DIR="$probe_home/runtime" \
            QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
            QT_PLUGIN_PATH="$build/global-menu/plugins" \
            dbus-run-session --config-file="$here/plasma/probe-bus.conf" -- \
            plasmawindowed --smoke-test platinum.globalmenu > "$build/global-menu-load.log" 2>&1; then
            cat "$build/global-menu-load.log" >&2
            die "Platinum Global Menu failed its isolated load check; nothing was installed"
        fi
    fi
fi

# The Qt Quick style builds on KDE's (qqc2-desktop-style) and needs
# Kirigami's plugin for it; it's left out if they aren't there.
find_kde_quick
kde_quick_version=""
if [[ -n $kde_quick_version_file && -n $kirigami_desktop ]]; then
    kde_quick_version=$(< "$kde_quick_version_file")
else
    note "KDE's Qt Quick style or Kirigami isn't installed: Qt Quick apps keep KDE's look."
fi

# The login script. The decoration is only put on the path while the
# KDecoration libraries are the ones it was built against: after a Plasma
# upgrade KWin uses Breeze's decoration until install.sh is run again,
# instead of loading a plugin built for another version.
guard=""
if ((!dry_run)); then
    while read -r lib; do
        [[ -n $lib ]] || continue
        guard+=" && [ \"\$(readlink -f $(sh_quote "$lib") 2> /dev/null)\" = $(sh_quote "$(readlink -f "$lib")") ]"
    done < <(ldd "$build/decoration/plugins/org.kde.kdecoration3/platinum.so" | awk '/libkdecorations3/ { print $3 }')
    [[ -n $guard ]] || die "couldn't find the KDecoration libraries the window decoration uses"
    cat > "$build/env.sh" << EOF
# Added by macos9-theme's install.sh; uninstall.sh removes it.
# Lets Qt find the Platinum application style, and KWin the window
# decoration while KDecoration is the version it was built against (after
# a Plasma upgrade, run install.sh again to rebuild it).
macos9_theme_path=$(sh_quote "$plugins")
if true$guard; then
    macos9_theme_path=\$macos9_theme_path:$(sh_quote "$deco_plugins")
fi
if [ -f $(sh_quote "$global_menu_helper") ] &&
    python3 -I $(sh_quote "$global_menu_helper") $(sh_quote "$panel_layout") login \
        --plugin $(sh_quote "$global_menu_plugin") --stamp $(sh_quote "$global_menu_stamp") --lock $(sh_quote "$state/lock"); then
    macos9_theme_path=\$macos9_theme_path:$(sh_quote "$global_menu_plugins")
fi
case ":\${QT_PLUGIN_PATH:-}:" in
    *":\$macos9_theme_path:"*) ;;
    *) export QT_PLUGIN_PATH="\$macos9_theme_path\${QT_PLUGIN_PATH:+:\$QT_PLUGIN_PATH}" ;;
esac
unset macos9_theme_path

# Plasma's cursor picker uses XCURSOR_PATH and can skip the XDG data
# directory when it is unset. Keep the other cursor themes searchable.
macos9_cursor_path=$(sh_quote "$data/icons")
if [ -z "\${XCURSOR_PATH:-}" ]; then
    XCURSOR_PATH="\$HOME/.local/share/icons:\$HOME/.icons:/usr/share/icons:/usr/share/pixmaps:/usr/X11R6/lib/X11/icons"
fi
case ":\$XCURSOR_PATH:" in
    *":\$macos9_cursor_path:"*) ;;
    *) XCURSOR_PATH="\$macos9_cursor_path:\$XCURSOR_PATH" ;;
esac
export XCURSOR_PATH
unset macos9_cursor_path
EOF
    if [[ -n $kde_quick_version ]]; then
        cat >> "$build/env.sh" << EOF

# Qt Quick apps: the Platinum Qt Quick style, only while Platinum is the
# application style chosen in System Settings, you haven't chosen a Qt
# Quick style yourself, and KDE's Qt Quick style (which it builds on) is
# the version it was checked with. Each app also falls back to KDE's look
# by itself if its style changes later.
macos9_theme_style() {
    awk -F= '/^\[/ { kde = (\$0 == "[KDE]") } kde && \$1 == "widgetStyle" { v = substr(\$0, index(\$0, "=") + 1) } END { print v }' "\$1" 2> /dev/null
}
macos9_theme_config=\${XDG_CONFIG_HOME:-\$HOME/.config}
macos9_theme_widget_style=\$(macos9_theme_style "\$macos9_theme_config/kdeglobals")
[ -n "\$macos9_theme_widget_style" ] || macos9_theme_widget_style=\$(macos9_theme_style "\$macos9_theme_config/kdedefaults/kdeglobals")
if [ -z "\${QT_QUICK_CONTROLS_STYLE:-}" ] && [ "\$macos9_theme_widget_style" = Platinum ] &&
    [ "\$(cat $(sh_quote "$kde_quick_version_file") 2> /dev/null)" = $(sh_quote "$kde_quick_version") ]; then
    export QT_QUICK_CONTROLS_STYLE=Platinum
    case ":\${QML_IMPORT_PATH:-}:" in
        *:$(sh_quote "$quick_qml"):*) ;;
        *) export QML_IMPORT_PATH=$(sh_quote "$quick_qml")"\${QML_IMPORT_PATH:+:\$QML_IMPORT_PATH}" ;;
    esac
fi
unset -f macos9_theme_style
unset macos9_theme_config macos9_theme_widget_style
EOF
    fi
fi

# Capture the single durable icon-selection transaction ($icon_adoption, v3 JSON)
# under the install lock BEFORE the very first change to installed targets or
# $manifest (AUDIT.md #110, #113, #117, #124, #128, #131, #139).
icons_already_tracked=0
if [[ -f $icon_adoption && ! -L $icon_adoption ]]; then
    icons_already_tracked=1
else
    for icon_id in "${known_icon_theme_ids[@]}"; do
        icon_path=$data/icons/$icon_id
        for entry in "${manifest_entries[@]:1}"; do
            IFS=$'\t' read -r ekind epath _ <<< "$entry"
            if [[ ($ekind == dir || $ekind == displaced) && $epath == "$icon_path" ]]; then
                icons_already_tracked=1
                break 2
            fi
        done
    done
fi
active=$(active_lnf)
taken=$(backup_taken || true)
intend_theme=""
if ((!icons_already_tracked)); then
    eff_line=$(python3 -I "$icon_prefs" effective-kde "$config_home/kdeglobals" "$config_home/kdedefaults") ||
        die "couldn't read existing icon theme settings; nothing was installed"
    IFS=$'\t' read -r eff_source eff_theme <<< "$eff_line"
    backup_predated=0
    if [[ -d $backup && ($taken == apply || ($taken == install && $active == "$lnf_id")) ]]; then
        backup_predated=1
    fi
    if ((!apply)) && [[ $active == "$lnf_id" ]] && ! is_managed_icon_id "$eff_theme"; then
        intend_theme=$icon_default_id
    fi
    pre_states=()
    for icon_id in "${known_icon_theme_ids[@]}"; do
        if [[ -e $data/icons/$icon_id || -L $data/icons/$icon_id ]]; then
            pre_states+=(manual)
        else
            pre_states+=(absent)
        fi
    done
    plan "record existing KDE and GTK icon preferences ($eff_source:${eff_theme:-default}) and manual Lavender state in $icon_adoption"
    if ((!dry_run)); then
        mkdir -p "$state"
        python3 -I "$icon_prefs" capture "$config_home" "$home" "$icon_adoption" "$backup_predated" "$intend_theme" "${pre_states[@]}" ||
            die "couldn't record existing icon preferences in $icon_adoption"
    fi
fi

# What an uninstall in this session left for running apps makes way.
remove_passthrough
place_file "$build/style/plugins/styles/platinumstyle.so" "$plugins/styles/platinumstyle.so" 755
place_file "$build/decoration/plugins/org.kde.kdecoration3/platinum.so" "$deco_plugins/org.kde.kdecoration3/platinum.so" 755
say "Installed the application style and the window decoration into $libdir"
place_file "$build/global-menu/plugins/plasma/applets/platinum.globalmenu.so" "$global_menu_plugin" 755
place_file "$here/scripts/global_menu_layout.py" "$global_menu_helper" 644
place_file "$build/global-menu/runtime.json" "$global_menu_stamp" 644
place_file "$build/global-menu/plasma_applet_platinum.globalmenu.mo" "$global_menu_catalog" 644
say "Installed Platinum Global Menu into $global_menu_plugins"
place_file "${about_tasks:-}" "$libdir/libplatinum-about-tasks.so" 644
place_file "${about_artifact:-}" "$about_binary" 755
place_file "$build/platinum.about.desktop" "$about_launcher" 644
say "Installed About This Computer in the Applications menu under System"
place_file "$build/env.sh" "$env_script" 644
say "Installed the login script $env_script"
if [[ -n $kde_quick_version ]]; then
    place_dir "$build/quick/qml/Platinum" "$quick_module"
    place_link "$kirigami_desktop" "$kirigami_link"
    say "Installed the Qt Quick style into $quick_qml"
fi
place_dir "$build/cursors/$black_cursor_id" "$cursor_theme_dir"
say "Installed the cursors into $cursor_theme_dir"
place_file "$here/colors/$scheme_name.colors" "$data/color-schemes/$scheme_name.colors" 644
say "Installed the color scheme \"Platinum\""
if manifest_lists dir "$gtk_theme_dir"; then
    # Prior installs recorded the entire directory, including displaced originals.
    place_dir "$build/gtk-theme" "$gtk_theme_dir"
else
    # Other toolkits can share this theme name. Own only our GTK 3 and GTK 4 resources.
    if ((!dry_run)); then
        cp "$gtk_source/palette.css" "$build/gtk-theme/gtk-3.0/palette.css"
        sed -i 's|url("../palette.css")|url("palette.css")|' "$build/gtk-theme/gtk-3.0/gtk.css"
    fi
    if [[ ! -e $gtk_theme_dir/index.theme && ! -L $gtk_theme_dir/index.theme ]] ||
        manifest_lists file "$gtk_theme_dir/index.theme"; then
        place_file "$gtk_source/index.theme" "$gtk_theme_dir/index.theme" 644
    fi
    place_dir "$build/gtk-theme/gtk-3.0" "$gtk_theme_dir/gtk-3.0"
    place_dir "$build/gtk-theme/gtk-4.0" "$gtk_theme_dir/gtk-4.0"
fi
say "Installed the Platinum GTK 3 and GTK 4 theme. To use it for one app, launch it with GTK_THEME=Platinum."
place_file "$terminal_scheme_source" "$terminal_scheme_path" 644
say "Installed the Platinum Lavender terminal palette for Kwi and Konsole"
place_file "$kate_theme_checked" "$kate_theme_path" 644
say "Installed the Platinum Lavender color theme for Kate and KWrite"
place_dir "$here/plasma/platinum" "$data/plasma/desktoptheme/$plasma_theme"
drop_plasma_caches
say "Installed the Plasma style \"Platinum\""
place_dir "$here/plasma/plasmoids/$piece_id" "$data/plasma/plasmoids/$piece_id"
place_dir "$here/plasma/plasmoids/$trash_id" "$data/plasma/plasmoids/$trash_id"
for wallpaper_id in "${wallpaper_ids[@]}"; do
    place_dir "$here/wallpapers/$wallpaper_id" "$data/wallpapers/$wallpaper_id"
done
say "Installed the Platinum wallpapers"
lnf_source=$here/plasma/look-and-feel/$lnf_id
if ((!dry_run)); then
    cp -R "$lnf_source" "$build/$lnf_id"
    install -m 644 "$here/colors/$scheme_name.colors" "$build/$lnf_id/contents/colors"
    lnf_source=$build/$lnf_id
fi
place_dir "$lnf_source" "$data/plasma/look-and-feel/$lnf_id"
say "Installed the global theme \"Platinum\" and its menu bar widget"

# Icon themes are placed last so their checksums are appended after smaller
# targets and dropped first during uninstall.
for icon_id in "${icon_theme_ids[@]}"; do
    place_dir "${icon_source_root:-/nonexistent}/$icon_id" "$data/icons/$icon_id"
done
say "Installed the WhiteSur Lavender icon themes into $data/icons"

# The copy of your config files from before the switch. It's taken now
# already (before any plain-install active-Platinum icon selection or --apply),
# so uninstall.sh can put things back even if you switch in System Settings
# instead of with --apply. Until the switch it's refreshed on every run;
# after it, it's never replaced.
active=$(active_lnf)
if [[ $taken == apply ]]; then
    :
elif [[ $active == "$lnf_id" ]]; then
    if [[ $taken == install ]]; then
        mark_backup apply # switched in System Settings since the install
    else
        # Selected before this install (finding 28): copy the settings as
        # they are now, so at least what this run changes can be undone.
        warn "Platinum is already the global theme and there's no copy of your settings from before it. Copying them as they are now: uninstall.sh puts back this state (with its panels and title bar buttons), not what you had before Platinum"
        take_backup apply
    fi
elif ((apply)); then
    take_backup apply
else
    take_backup install
fi

# Apply or resume the durable one-time active-Platinum icon selection
# transaction (#128, #141), re-checking the active global theme before
# resuming so switching away from Platinum cancels stale intent.
if ((!apply)); then
    if ((dry_run)); then
        if [[ -f $icon_adoption && ! -L $icon_adoption ]]; then
            tx_out=$(python3 -I "$icon_prefs" apply-tx "$config_home" "$home" "$icon_adoption" --active-lnf "$active" --lnf-id "$lnf_id" --dry-run) ||
                die "couldn't preview icon selection transaction"
            while IFS=$'\t' read -r ttag tmsg; do
                [[ $ttag == PLAN ]] && plan "$tmsg"
            done <<< "$tx_out"
        elif [[ -n $intend_theme ]]; then
            plan "select $intend_theme icons for KDE and GTK (Platinum is active; other settings unchanged)"
        fi
    elif [[ -f $icon_adoption && ! -L $icon_adoption ]]; then
        tx_out=$(python3 -I "$icon_prefs" apply-tx "$config_home" "$home" "$icon_adoption" --active-lnf "$active" --lnf-id "$lnf_id") ||
            die "couldn't select $icon_default_id icons for KDE and GTK"
        while IFS=$'\t' read -r ttag tmsg; do
            case $ttag in
                SYNC) notify_gtk_icon_config ;;
                SAY) notify_icons; say "$tmsg" ;;
            esac
        done <<< "$tx_out"
    fi
fi

# Migrate the inherited base default from a prior managed install. An explicit
# KDE choice and GTK keys changed since the old default are left alone.
legacy_icon_path=$data/icons/$legacy_icon_id
if ((!apply)) && [[ $active == "$lnf_id" ]]; then
    legacy_installed=0
    if manifest_lists dir "$legacy_icon_path"; then
        legacy_installed=1
    fi
    tx_out=$(python3 -I "$icon_prefs" migrate-light "$config_home" "$home" "$icon_adoption" "$legacy_installed" "$dry_run") ||
        die "couldn't migrate the inherited icon theme to $icon_default_id"
    while IFS=$'\t' read -r ttag tmsg; do
        case $ttag in
            PLAN) plan "$tmsg" ;;
            SYNC) notify_gtk_icon_config ;;
            SAY) notify_icons; say "$tmsg" ;;
        esac
    done <<< "$tx_out"
fi

# Some previous installs have a dark variant in their manifest. Keep it while
# selected or edited. Remove only recorded entries, using the same cleaner as
# uninstall, so a personal file saved during the update survives.
legacy_icon_entry="dir	$legacy_icon_path	$(real_path "$legacy_icon_path")"
if manifest_has "$legacy_icon_entry" && [[ ! -e $legacy_icon_path && ! -L $legacy_icon_path ]]; then
    # Finish clearing the record if an earlier run removed the tree first.
    drop_target_sums "$legacy_icon_path"
    manifest_drop "$legacy_icon_entry"
elif manifest_has "$legacy_icon_entry" && [[ -d $legacy_icon_path && ! -L $legacy_icon_path ]]; then
    if ! dark_selection=$(python3 -I "$icon_prefs" legacy-dark-selection "$config_home" "$home"); then
        warn "couldn't read KDE or GTK icon settings. Keeping $legacy_icon_id."
    elif [[ -n $dark_selection ]]; then
        warn "$legacy_icon_id is still selected in $dark_selection. Keeping it installed."
    elif ! installed_unchanged dir "$legacy_icon_path"; then
        warn "$legacy_icon_path was edited. Keeping it installed."
    else
        plan "remove the retired $legacy_icon_path"
        if ((!dry_run)); then
            clean_out=$(python3 -I "$manifest_ops" clean-dir "$manifest" "$legacy_icon_path")
            if [[ $clean_out == REMOVED ]]; then
                drop_target_sums "$legacy_icon_path"
                manifest_drop "$legacy_icon_entry"
            else
                warn "kept files saved in $legacy_icon_path during the update"
            fi
        fi
    fi
fi

if ((apply)); then
    # The global theme only sets a widget style Qt can find, and the login
    # script hasn't run yet on a first install: give it the plugin folders.
    plan "check whether Qt can read the Platinum wallpapers"
    if ((!dry_run)); then
        wallpaper_images=()
        for wallpaper_id in "${wallpaper_ids[@]}"; do
            wallpaper_images+=("$data/wallpapers/$wallpaper_id/contents/images/3840x2160.jxl")
        done
        # Use the Qt image loader rather than the presence of a plugin file.
        # shellcheck disable=SC2046
        if ! g++ -std=c++17 -fPIC "$here/tools/check-wallpaper.cpp" -o "$build/check-wallpaper" \
                $(pkg-config --cflags --libs Qt6Gui) > /dev/null 2>&1; then
            warn "couldn't check Qt's JPEG XL support for the wallpapers"
        elif ! "$build/check-wallpaper" "${wallpaper_images[@]}"; then
            warn "Qt can't read the JPEG XL wallpapers. Install your distribution's Qt JPEG XL support (kimageformats on Arch) to display them."
        fi
    fi
    layout_args=(--apply "$lnf_id")
    if [[ $active != "$lnf_id" ]]; then
        layout_args+=(--resetLayout)
        set_menu_layout_mode reset || die "couldn't record the panel layout change"
    fi
    layout_args+=(--keep-auto)
    if ((sound_theme)); then
        if [[ ! -e $sound_theme_dir && ! -L $sound_theme_dir ]]; then
            ((reuse_sound_theme == 0)) ||
                die "the installed Big Sur sound theme disappeared; rerun the installer"
            place_dir "$build/sound-theme/bigsur" "$sound_theme_dir"
        else
            check_sound_theme_dir "the existing sound theme was kept"
        fi
    fi
    plan "run plasma-apply-lookandfeel ${layout_args[*]}"
    if ((!dry_run)); then
        if ! env QT_PLUGIN_PATH="$plugins:$deco_plugins${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}" \
            plasma-apply-lookandfeel "${layout_args[@]}" > /dev/null 2>&1; then
            die "switching to the Platinum global theme failed (plasma-apply-lookandfeel). Your config files are copied: uninstall.sh puts them back, or try install.sh --apply again"
        fi
        # Ensure a stale Theme[$d] marker in kdeglobals doesn't hide kdedefaults (#142).
        python3 -I "$icon_prefs" clear-deleted-marker "$config_home/kdeglobals"
        notify_gtk_icon_config
        say "Switched to the Platinum global theme"
    fi
    if [[ $active == "$lnf_id" ]]; then
        if ((dry_run)); then
            plan "if available in Plasma, switch the existing global menu widget in place"
        else
            case $(global_menu_discovery) in
                ready)
                    pending_menu=$(panel_menu migrate --check) || die "couldn't inspect Plasma's panel layout"
                    if [[ $pending_menu != 0 ]] || shell_has_panel_menu org.kde.plasma.appmenu; then
                        switch_panel_menu migrate || die "couldn't finish the global menu panel change; run install.sh --apply again"
                    fi
                    ;;
                missing)
                    pending_menu=$(panel_menu restore --check) || die "couldn't inspect Plasma's panel layout"
                    if [[ $pending_menu != 0 ]] || shell_has_panel_menu platinum.globalmenu; then
                        switch_panel_menu restore || die "couldn't restore the stock Global Menu; run install.sh --apply again"
                    fi
                    note "Plasma still needs to discover Platinum Global Menu. Log out and back in, then run install.sh --apply again."
                    ;;
            esac
        fi
    elif ((!dry_run)) && [[ $(global_menu_discovery) == missing ]]; then
        note "This session uses the stock Global Menu. Log out and back in, then run install.sh --apply to switch it in place."
    fi
    # Opt-in only: the theme's default Apple-menu icon stays neutral.
    if ((apple_icon)); then
        set_apple_menu_icon
    fi
    # A global theme can't set the title bar button order (docs/FINDINGS.md).
    plan "set the title bar buttons in kwinrc: close on the left, zoom and collapse on the right"
    if ((!dry_run)); then
        kwriteconfig6 --file kwinrc --group org.kde.kdecoration2 --key ButtonsOnLeft X
        kwriteconfig6 --file kwinrc --group org.kde.kdecoration2 --key ButtonsOnRight AI
    fi
    reconfigure_kwin
    notify_style
    say "Set the title bar buttons: close on the left, zoom and collapse on the right"
    case ":${QT_PLUGIN_PATH:-}:" in
        *":$plugins:"*)
            if [[ -n $kde_quick_version && -z ${QT_QUICK_CONTROLS_STYLE:-} ]]; then
                note "Log out and back in for Qt Quick apps to use the Platinum controls."
            fi
            ;;
        *) note "Log out and back in once: the application style and the window decoration load from then on." ;;
    esac
fi

# libadwaita ignores named GTK themes; the one desktop-wide stylesheet it
# loads is the user's ~/.config/gtk-4.0/gtk.css. While Platinum is the
# global theme, that file imports the Platinum layer (PLAN.md decision 15):
# one marked line at the top, the rest of the file left alone. uninstall.sh
# removes it; the copy of your config files from before the switch has
# the file as it was.
if ((apply)) || [[ $active == "$lnf_id" ]]; then
    adw_css=$config_home/gtk-4.0/gtk.css
    adw_args=(add "$adw_css" "$gtk_theme_dir/gtk-4.0/libadwaita.css")
    ((dry_run)) && adw_args+=(--dry-run)
    if adw_out=$(python3 -I "$here/scripts/gtk_theme.py" adw-import "${adw_args[@]}" 2>&1); then
        if [[ $adw_out == added ]]; then
            plan "add the Platinum libadwaita import to the top of $adw_css"
            say "libadwaita apps use Platinum: added one import line to the top of $adw_css (uninstall.sh removes it)"
        fi
    else
        warn "couldn't add the libadwaita import ($adw_out); libadwaita apps keep their own look"
    fi
fi

if ((sound_theme)); then
    plan "select the Big Sur system sound theme"
    if ((!dry_run)); then
        python3 -I "$sound_theme_tool" select "$config_home/kdeglobals" "$sound_theme_state" ||
            die "couldn't select the Big Sur sound theme; rerun install.sh --apply --sound-theme"
        notify_sound_theme
        say "Selected Big Sur system sounds"
    fi
fi

if ((apply)) || [[ $active == "$lnf_id" ]]; then
    pin_about_favorite || warn "couldn't put About This Computer first in Favorites; run install.sh again after Plasma and Activities are ready"
fi

if ((dry_run)); then
    note "Dry run done."
elif ((!apply)) && [[ $active == "$lnf_id" ]]; then
    say "Done. Platinum is already your global theme: restart running apps to load the update."
elif ((!apply)); then
    say "Done. Log out and back in once, then run install.sh --apply to switch."
else
    say "Done. uninstall.sh puts your previous setup back."
fi
