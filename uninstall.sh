#!/bin/bash
# Removes what install.sh installed, puts back anything it moved aside, and,
# if you switched to the theme, puts back the config files copied before the
# switch (panels, colors, style, decoration, GTK settings, ...).
#
# Your config files as they are right now are kept first, together with the
# copy that was put back, in ~/.local/state/macos9-theme-uninstalled-DATE,
# so nothing is lost even if you changed settings while the theme was on.
# Plasma's shell is stopped while its panel layout is put back (it writes
# that file when it quits) and started again afterwards.
#
# If something can't be removed or put back (it's yours now, or in the
# way), it's left alone, the install record keeps it, and this exits 1:
# sort it out and run this again. Finished steps are never done twice.
#
# usage: uninstall.sh [--dry-run]
#        uninstall.sh --firefox [--profile PROFILE] [--list] [--dry-run]
#   --firefox  choose Firefox-only mode first, then pass Firefox options
#   --dry-run  only show what would be done
#   -h, --help show this help
#
# SPDX-License-Identifier: BSD-2-Clause
set -euo pipefail
program=uninstall.sh
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)

if [[ ${1:-} == --firefox ]]; then
    shift
    exec "$here/firefox/uninstall.sh" "$@"
fi

usage() {
    sed -n '/^# usage:/,/^# *-h, --help/s/^# \{0,1\}//p' "$0"
}

dry=0
for arg in "$@"; do
    case $arg in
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
targets+=("dir"$'\t'"$sound_theme_dir")

refuse_root
need_pkg python3:python sha256sum:coreutils flock:util-linux kreadconfig6:kconfig kwriteconfig6:kconfig
((dry_run)) && note "Dry run: nothing is changed."
if [[ ! -e $state && ! -L $state ]]; then
    note "Nothing to remove: there's no install record in $state."
    exit 0
fi
take_lock
read_menu_layout_mode
manifest_load
check_record_paths
menu_will_remove=0
if manifest_lists file "$global_menu_plugin" &&
    { [[ ! -e $global_menu_plugin && ! -L $global_menu_plugin ]] || installed_file "$global_menu_plugin"; }; then
    panel_menu restore --check > /dev/null || die "couldn't inspect the panel layout; nothing was removed"
    menu_will_remove=1
fi
menu_layout_checked=0
remove_temporaries
reconcile_displaced
# A shell an earlier run stopped and couldn't start again (finding 38).
shell_failed=0
if ! resume_panel_shell; then
    warn "$shell_failed_message"
    shell_failed=1
fi

# In-place undo keeps the panel. Restore its icon before removing the
# install record or anything the current panel may still use.
if [[ $menu_layout_mode == in-place && -f $apple_icon_marker && ! -L $apple_icon_marker ]]; then
    restore_apple_menu_icon ||
        die "couldn't restore the Apple-menu stand-in's previous icon. Start Plasma and run uninstall.sh again"
fi

about_favorite_pending=0
if ! unpin_about_favorite; then
    about_favorite_fallback="couldn't remove the About This Computer favorite; rerun uninstall.sh from your Plasma session"
    warn "${about_favorite_error:-$about_favorite_fallback}"
    about_favorite_pending=1
fi

if [[ ! -d $backup && ${#manifest_entries[@]} -eq 0 ]]; then
    ((about_favorite_pending)) && exit 1
    ((shell_failed)) && exit 1
    if ((!shell_resumed && !about_favorite_removed && !(dry_run && about_favorite_planned))); then
        note "Nothing to remove: there's no install record in $state."
    fi
    if ((!dry_run)); then
        # What an earlier run stopped just before removing.
        rm -f "$state/lock" "$icon_adoption" "$restore_decision_file" "$uninstall_marker" "$gtk_later_file" "$menu_layout_mode_file" "$apple_icon_marker"
        rmdir "$state" 2> /dev/null || true
    elif ((about_favorite_planned)); then
        note "Dry run done."
    fi
    exit 0
fi
keep_base=$state_home/macos9-theme-uninstalled-$(date +%Y%m%d-%H%M%S)
keep=$keep_base
for ((i = 2; i < 100; i++)); do
    [[ -e $keep || -L $keep ]] || break
    keep=$keep_base-$i
done

# --- 1. Config files --------------------------------------------------------

# The root a backup entry belongs to, as it was when the copy was taken.
backup_root() { # config|home
    local root
    root=$(awk -F'\t' -v base="$1" '$1 == base { print $2 }' "$backup/ROOTS" 2> /dev/null)
    [[ $root == /* && $root != *[$'\t\n']* ]] || die "$backup/ROOTS is damaged; nothing was changed"
    printf '%s' "$root"
}

# Replaces PATH with a copy of SOURCE (file or folder) under a temporary
# name first, so a failed copy never leaves PATH half written.
put_back() { # source path
    local source=$1 path=$2 parent tmp
    parent=$(dirname "$path")
    mkdir -p "$parent"
    make_temp dir "$parent"
    tmp=$made_temp
    cp -a "$source" "$tmp/item"
    rm -rf "$path"
    mv -T "$tmp/item" "$path"
    rmdir "$tmp"
    done_temp "$tmp"
}

restored=0
entries=("${manifest_entries[@]}")
# Keep the earliest completed moved-aside copy distinct from any later
# versions; ignore incomplete records whose saved path does not exist (#112).
declare -A first_aside=()
for entry in "${entries[@]:1}"; do
    IFS=$'\t' read -r kind path saved _ <<< "$entry"
    if [[ $kind == displaced && -z ${first_aside[$path]:-} && $saved == "$displaced"/* && (-e $saved || -L $saved) ]]; then
        first_aside[$path]=$entry
    fi
done
for entry in "${entries[@]:1}"; do
    IFS=$'\t' read -r kind path _ <<< "$entry"
    if [[ $kind == displaced && -z ${first_aside[$path]:-} ]]; then
        first_aside[$path]=$entry
    fi
done

icon_can_restore_original() { # id
    local id=$1 path=$data/icons/$1 saved
    [[ -n ${first_aside[$path]:-} ]] || return 1
    IFS=$'\t' read -r _ path saved _ <<< "${first_aside[$path]}"
    [[ $saved == "$displaced"/* && -d $saved && ! -L $saved && -s $saved/index.theme ]] &&
        { [[ ! -e $path && ! -L $path ]] || installed_unchanged dir "$path"; }
}

declare -A planned_cursor_config=(
    ["$config_home/kcminputrc"]="$config_home/kcminputrc"
    ["$config_home/kdedefaults"]="$config_home/kdedefaults"
)
if [[ -d $backup ]]; then
    [[ -f $backup/ENTRIES && -f $backup/ABSENT && ! -L $backup ]] || die "$backup is damaged; nothing was changed"
    config_root=$(backup_root config)
    home_root=$(backup_root home)
    [[ $config_root == "$config_home" ]] ||
        warn "the copy was taken with the config folder $config_root (now $config_home); putting it back there"
    taken=$(backup_taken || true)
    active=$(active_lnf)
    persisted_decision=none
    if [[ -f $icon_adoption && ! -L $icon_adoption ]]; then
        persisted_decision=$(python3 -I "$icon_prefs" read-restore-decision "$icon_adoption") ||
            die "couldn't read $icon_adoption; nothing was changed"
    elif [[ -f $restore_decision_file && ! -L $restore_decision_file ]]; then
        persisted_decision=$(< "$restore_decision_file")
    fi
    if [[ $persisted_decision == restore_backup || $taken == apply || ($taken == install && $active == "$lnf_id") ]]; then
        # Each entry must lead where it did when it was copied (finding 29).
        moved=()
        while IFS=$'\t' read -r base name real; do
            case $base in config) root=$config_root ;; home) root=$home_root ;; *) die "$backup/ENTRIES is damaged; nothing was changed" ;; esac
            [[ -n $real ]] || die "$backup was made by an older version; nothing was changed"
            [[ $real == "$(real_path "$root/$name")" ]] || moved+=("$root/$name (was $real)")
        done < "$backup/ENTRIES"
        if ((${#moved[@]})); then
            printf '  %s\n' "${moved[@]}" >&2
            die "these lead somewhere else now than when your config files were copied (a folder link above them was changed). Point the link back, then run this again; nothing was changed"
        fi
        # The copy must be whole and unchanged (finding 36).
        # Every file in it, inside copied folders too (finding 40), and the
        # checksum list itself must be readable.
        damaged=()
        declare -A missing=()
        while IFS=$'\t' read -r base name _; do
            grep -qxF "$base	$name" "$backup/ABSENT" && continue
            if [[ ! -e $backup/$base/$name ]]; then
                damaged+=("$backup/$base/$name is missing")
                missing[$base/$name]=1
            fi
        done < "$backup/ENTRIES"
        if [[ ! -f $backup/SUMS ]]; then
            damaged+=("$backup/SUMS is missing")
        else
            # Every file in the copy is on the list (a cut-short list is
            # caught), every listed one is there and unchanged. An empty list
            # is right when none of the files existed (finding 50).
            declare -A listed=()
            sums_line='^(\\?)[0-9a-f]{64}  (.+)$'
            while IFS= read -r line; do
                [[ -n $line ]] || continue
                # (sha256sum escapes a name with \ or a line break in it:
                # a \ before the line, \\ and \n in the name; finding 57)
                if [[ $line =~ $sums_line ]]; then
                    name=${BASH_REMATCH[2]}
                    [[ -n ${BASH_REMATCH[1]} ]] && printf -v name '%b' "$name"
                    listed[$name]=1
                else
                    damaged+=("$backup/SUMS has a damaged line")
                fi
            done < "$backup/SUMS"
            while IFS= read -r -d '' file; do
                [[ -n ${listed[$file]:-} ]] || damaged+=("$backup/$file isn't on the checksum list")
            done < <(cd "$backup" && find config home -type f -print0 2> /dev/null)
            if ((${#listed[@]})); then
                if ! sums_out=$(cd "$backup" && LC_ALL=C sha256sum --strict --quiet -c SUMS 2> /dev/null); then
                    [[ -n $sums_out ]] || damaged+=("$backup/SUMS could not be verified")
                fi
                while IFS= read -r line; do
                    case $line in
                        '') ;;
                        *': FAILED open or read') [[ -n ${missing[${line%: FAILED open or read}]:-} ]] ||
                            damaged+=("$backup/${line%: FAILED open or read} is missing") ;;
                        *': FAILED') damaged+=("$backup/${line%: FAILED} was changed") ;;
                        *) damaged+=("$backup/SUMS: $line") ;;
                    esac
                done <<< "$sums_out"
            fi
        fi
        if ((${#damaged[@]})); then
            printf '  %s\n' "${damaged[@]}" >&2
            die "the copy of your config files is incomplete or was changed; nothing was changed. To remove the theme without putting back your config files, move $backup somewhere else and run uninstall.sh again"
        fi
        # GTK widget-theme choices made after the switch survive the restore
        # (#249, #251). They are saved before any file is put back, and a run
        # that resumes an interrupted restore uses the saved list, since the
        # files no longer show the choices (#252).
        if [[ (-e $uninstall_marker || -L $uninstall_marker) && -f $gtk_later_file && ! -L $gtk_later_file ]]; then
            gtk_later=$(< "$gtk_later_file")
        else
            gtk_later=$(python3 -I "$here/scripts/gtk_theme.py" later-choices "$config_home" "$home" "$backup") ||
                die "couldn't read your GTK theme settings; nothing was changed"
            if ((!dry_run)); then
                printf '%s\n' "$gtk_later" > "$gtk_later_file.new" && mv -f "$gtk_later_file.new" "$gtk_later_file" ||
                    die "couldn't save your GTK theme settings in $gtk_later_file; nothing was changed"
            fi
        fi
        shell_stop || die "couldn't stop Plasma's shell, which has to be stopped while your panel layout is put back; nothing was changed. Try again, or log out and run uninstall.sh from a text console (Ctrl+Alt+F3)"
        restore_stage=""
        # If anything below fails, clean temporary stage and restart Plasma's shell.
        trap '[[ -z ${restore_stage:-} ]] || rm -rf "$restore_stage"; shell_start || warn "$shell_failed_message"' EXIT

        # Persist the uninstall-in-progress marker and restore decision BEFORE
        # touching the first file so install.sh refuses unfinished undos (#140)
        # and retry always resumes restoring regardless of LookAndFeelPackage (#124).
        if ((!dry_run)); then
            if [[ ! -e $uninstall_marker && ! -L $uninstall_marker ]] &&
                [[ -e $sound_theme_state || -L $sound_theme_state ]]; then
                python3 -I "$sound_theme_tool" capture-undo "$config_home/kdeglobals" "$sound_theme_state" ||
                    die "couldn't save your current sound theme before restoring the configuration"
            fi
            printf 'uninstall\n' > "$uninstall_marker"
            if [[ -f $icon_adoption && ! -L $icon_adoption ]]; then
                python3 -I "$icon_prefs" begin-restore "$icon_adoption" ||
                    die "couldn't persist restore decision in $icon_adoption"
            else
                printf 'restore_backup\n' > "$restore_decision_file"
            fi
        fi

        # Merge and validate pre-adoption KDE (explicit + inherited
        # independently, #129) and GTK icon keys in private staged copies
        # BEFORE publishing them, so stale themes are never exposed (#124, #131).
        declare -A restore_overlay=()
        if [[ $config_root == "$config_home" ]]; then
            prep_args=("$config_home" "$home" "$backup" "$data/icons" "${XDG_DATA_DIRS:-}")
            [[ -f $icon_adoption && ! -L $icon_adoption ]] && prep_args+=(--adoption "$icon_adoption")
            if ((dry_run)); then
                prep_args+=(--dry-run)
            else
                restore_stage=$(mktemp -d "$state/.restore-stage.XXXXXX")
                chmod 700 "$restore_stage"
                prep_args+=(--stage-dir "$restore_stage")
            fi
            for icon_id in "${known_icon_theme_ids[@]}"; do
                icon_path=$data/icons/$icon_id
                if icon_can_restore_original "$icon_id"; then
                    prep_args+=(--restorable "$icon_id")
                elif [[ -d $icon_path && ! -L $icon_path ]] && manifest_lists dir "$icon_path"; then
                    prep_args+=(--managed-removing "$icon_id")
                fi
            done
            prep_out=$(python3 -I "$icon_prefs" prepare-restore "${prep_args[@]}") ||
                die "couldn't prepare merged icon preferences for restore; nothing else was changed"
            while IFS=$'\t' read -r rtag rmsg; do
                case $rtag in
                    PLAN) plan "$rmsg" ;;
                    SAY) say "$rmsg" ;;
                    WARN) warn "$rmsg" ;;
                esac
            done <<< "$prep_out"
            if ((!dry_run)) && [[ -f $restore_stage/OVERLAY ]]; then
                while IFS=$'\t' read -r obase oname okind; do
                    [[ -n $obase && -n $oname ]] && restore_overlay["$obase	$oname"]=$okind
                done < "$restore_stage/OVERLAY"
            fi
        fi

        plan "keep your current config files in $keep/current"
        declare -A overlay_applied=()
        while IFS=$'\t' read -r base name _; do
            case $base in config) root=$config_root ;; home) root=$home_root ;; *) die "$backup/ENTRIES is damaged" ;; esac
            path=$root/$name
            if [[ -L $path ]]; then
                warn "$path is a symbolic link now; left alone"
                continue
            fi
            if [[ -e $path ]] && ((!dry_run)); then
                mkdir -p "$(dirname "$keep/current/$base/$name")"
                cp -a "$path" "$keep/current/$base/$name"
            fi
            if [[ $menu_layout_mode == in-place && $base == config && $root == "$config_home" ]] &&
                [[ $path == "$panel_layout" || $name == plasmashellrc ]]; then
                plan "preserve the current $path"
                continue
            fi
            okey="$base	$name"
            if ((!dry_run)) && [[ -n ${restore_overlay[$okey]:-} ]]; then
                overlay_applied[$okey]=1
                if [[ ${restore_overlay[$okey]} == absent ]]; then
                    [[ -e $path ]] && rm -rf "$path"
                else
                    put_back "$restore_stage/$base/$name" "$path"
                fi
            elif grep -qxF "$base	$name" "$backup/ABSENT"; then
                if [[ -e $path ]]; then
                    plan "remove $path (it wasn't there before)"
                    ((dry_run)) || rm -rf "$path"
                fi
                if ((dry_run)) && [[ -v 'planned_cursor_config[$path]' ]]; then
                    planned_cursor_config[$path]=''
                fi
            elif [[ -e $backup/$base/$name || -L $backup/$base/$name ]]; then
                plan "put back $path"
                ((dry_run)) || put_back "$backup/$base/$name" "$path"
                if ((dry_run)) && [[ -v 'planned_cursor_config[$path]' ]]; then
                    planned_cursor_config[$path]=$backup/$base/$name
                fi
            fi
        done < "$backup/ENTRIES"
        if ((!dry_run)); then
            for okey in "${!restore_overlay[@]}"; do
                [[ -z ${overlay_applied[$okey]:-} ]] || continue
                obase=${okey%%	*}
                oname=${okey#*	}
                case $obase in config) root=$config_root ;; home) root=$home_root ;; *) continue ;; esac
                path=$root/$oname
                if [[ -L $path ]]; then
                    warn "$path is a symbolic link now; left alone"
                    continue
                fi
                if [[ -e $path ]]; then
                    mkdir -p "$(dirname "$keep/current/$obase/$oname")"
                    cp -a "$path" "$keep/current/$obase/$oname"
                fi
                if [[ ${restore_overlay[$okey]} == absent ]]; then
                    [[ -e $path ]] && rm -rf "$path"
                else
                    put_back "$restore_stage/$obase/$oname" "$path"
                fi
            done
            [[ -z $restore_stage ]] || rm -rf "$restore_stage"
            restore_stage=""
        fi
        while IFS=$'\t' read -r _ gtk_rel gtk_name; do
            [[ -z $gtk_rel ]] && continue
            if [[ -n $gtk_name ]]; then
                plan "keep your later GTK theme choice \"$gtk_name\" in $gtk_rel"
            else
                plan "keep the GTK theme setting you removed from $gtk_rel removed"
            fi
        done <<< "$gtk_later"
        if ((!dry_run)) && [[ -n ${gtk_later//[$'\n']/} ]]; then
            printf '%s\n' "$gtk_later" | python3 -I "$here/scripts/gtk_theme.py" carry "$config_home" "$home" ||
                die "couldn't keep your later GTK theme choice; run uninstall.sh again to finish"
        fi
        if ((!dry_run)) && [[ $config_root == "$config_home" && -n ${DBUS_SESSION_BUS_ADDRESS:-} ]]; then
            python3 -I "$icon_prefs" restore-gtk-icon-dconf "$config_home" "$icon_adoption" ||
                die "couldn't restore the previous Wayland GTK icon preference; run uninstall.sh again to finish"
        fi
        # A full restore owns the original layout, including any applet
        # the user installed before Platinum. Only rewrite a surviving layout.
        menu_layout_checked=1
        if ((menu_will_remove)) && [[ $menu_layout_mode == in-place || $config_root != "$config_home" ]]; then
            if ((dry_run)); then
                plan "restore any remaining Platinum Global Menu slots to the stock widget"
            else
                pending_menu=$(panel_menu restore) || die "couldn't restore the stock Global Menu; run uninstall.sh again"
                if [[ $pending_menu != 0 ]]; then
                    say "Restored the stock Global Menu in the current panel layout"
                fi
            fi
        fi
        plan "move the copy that was put back to $keep/original"
        if ((!dry_run)); then
            mkdir -p "$keep"
            mv -T "$backup" "$keep/original"
            rm -f "$restore_decision_file" "$gtk_later_file"
            if [[ -f $icon_adoption && ! -L $icon_adoption ]]; then
                python3 -I "$icon_prefs" finish-restore "$icon_adoption" || true
                mv -T "$icon_adoption" "$keep/icon-adoption"
            fi
        fi
        say "Put back your config files from before the switch (the copy is in $keep/original, your files from just now in $keep/current)"
        restored=1
        shell_start || shell_failed=1 # (said at the end)
        trap - EXIT
        reconfigure_kwin
        notify_style
        notify_icons
    else
        # Never switched (or switched away again): leave the config alone.
        plan "move the unused copy of your config files to $keep/unused"
        if ((!dry_run)); then
            printf 'uninstall\n' > "$uninstall_marker"
            mkdir -p "$keep"
            mv -T "$backup" "$keep/unused"
            if [[ -f $icon_adoption && ! -L $icon_adoption ]]; then
                mv -T "$icon_adoption" "$keep/icon-adoption-unused"
            fi
        fi
        say "The theme isn't active, so your config files were left as they are (the copy from install time is in $keep/unused)"
    fi
fi

if [[ -e $sound_theme_state || -L $sound_theme_state ]]; then
    if ((dry_run)); then
        sound_plan=$(python3 -I "$sound_theme_tool" preview-restore "$config_home/kdeglobals" "$sound_theme_state") ||
            die "couldn't read the previous sound theme"
        [[ -z $sound_plan ]] || plan "$sound_plan"
    else
        python3 -I "$sound_theme_tool" restore "$config_home/kdeglobals" "$sound_theme_state" ||
            die "couldn't put back the previous sound theme; run uninstall.sh again to finish"
        notify_sound_theme
    fi
fi

# If no full config restore ran, the menu may still be on a customized panel.
# Re-check the live session as it may have edits not yet saved to disk.
if ((menu_will_remove && !menu_layout_checked)); then
    pending_menu=$(panel_menu restore --check) || die "couldn't inspect Plasma's panel layout"
    if [[ $pending_menu != 0 ]] || shell_has_panel_menu platinum.globalmenu; then
        if ((dry_run)); then
            plan "restore the stock Global Menu in the current panel layout"
        else
            printf 'uninstall\n' > "$uninstall_marker"
            switch_panel_menu restore || die "couldn't restore the stock Global Menu; run uninstall.sh again"
        fi
    fi
fi

# Read the selected image in each desktop's active wallpaper plugin. The
# running shell may have a selection it has not written to disk yet.
desktop_wallpaper_images() {
    local file=$1 id ids plugin image
    if ((!restored)) && shell_running_on_bus; then
        qdbus6 org.kde.plasmashell /PlasmaShell org.kde.PlasmaShell.evaluateScript '
            print(desktops().map(function (d) {
                var plugin = d.wallpaperPlugin;
                if (plugin !== "org.kde.image" && plugin !== "org.kde.slideshow") return "";
                d.currentConfigGroup = ["Wallpaper", plugin, "General"];
                return d.readConfig("Image", "");
            }).filter(Boolean).join("\n"));'
        return
    fi
    [[ -e $file || -L $file ]] || return 0
    [[ -f $file && -r $file ]] && have kreadconfig6 || return 1
    ids=$(sed -nE 's/^\[Containments\]\[([0-9]+)\]\[Wallpaper\].*/\1/p' "$file" | sort -u) || return 1
    for id in $ids; do
        plugin=$(kreadconfig6 --file "$file" --group Containments --group "$id" --key wallpaperplugin) || return 1
        case $plugin in
            org.kde.image | org.kde.slideshow)
                image=$(kreadconfig6 --file "$file" --group Containments --group "$id" \
                    --group Wallpaper --group "$plugin" --group General --key Image) || return 1
                printf '%s\n' "$image"
                ;;
        esac
    done
}

# The picker can store a package directory or an individual image. Convert
# local file URLs (including percent escapes) before comparing paths.
local_wallpaper_path() {
    local value=$1 tail="" decoded="" escape char
    case $value in
        file:///*) tail=${value#file://} ;;
        file://localhost/*) tail=${value#file://localhost} ;;
        file://*) return 1 ;;
        file:/*) tail=${value#file:} ;;
        /*) realpath -m -- "$value"; return ;;
        *) return 1 ;;
    esac
    tail=${tail%%[?#]*}
    while [[ $tail =~ %[[:xdigit:]]{2} ]]; do
        escape=${BASH_REMATCH[0]}
        [[ $escape != %00 ]] || return 1
        printf -v char '%b' "\\x${escape:1}"
        decoded+=${tail%%"$escape"*}$char
        tail=${tail#*"$escape"}
    done
    realpath -m -- "$decoded$tail"
}

declare -A kept_packages=()
wallpaper_config=$config_home/plasma-org.kde.plasma.desktop-appletsrc
if ((restored && dry_run)) && [[ $menu_layout_mode != in-place && $config_root == "$config_home" && ! -L $wallpaper_config ]]; then
    wallpaper_config=$backup/config/plasma-org.kde.plasma.desktop-appletsrc
fi
wallpaper_targets=()
for wallpaper_id in "${wallpaper_ids[@]}"; do
    path=$data/wallpapers/$wallpaper_id
    if [[ -d $path && ! -L $path ]] && manifest_lists dir "$path"; then
        wallpaper_targets+=("$path")
    fi
done
if ((${#wallpaper_targets[@]})); then
    if selections=$(desktop_wallpaper_images "$wallpaper_config"); then
        while IFS= read -r selection; do
            selected_path=$(local_wallpaper_path "$selection") || continue
            for path in "${wallpaper_targets[@]}"; do
                package_path=$(realpath -m -- "$path")
                if [[ $selected_path == "$package_path" || $selected_path == "$package_path"/* ]]; then
                    kept_packages[$path]=selected
                fi
            done
        done <<< "$selections"
    else
        for path in "${wallpaper_targets[@]}"; do
            kept_packages[$path]=unknown
        done
    fi
fi
for path in "${!kept_packages[@]}"; do
    if [[ ${kept_packages[$path]} == selected ]]; then
        warn "$path is still selected in Plasma. Change that wallpaper in Plasma and run uninstall.sh again."
    else
        warn "couldn't check Plasma's wallpaper selections. Keeping $path. Run uninstall.sh again when Plasma's selection can be read."
    fi
done

# The cursor can be selected on its own, even with another global theme.
# Use the settings that will remain after the config restore.
selected_cursor() {
    local file value defaults=${planned_cursor_config[$config_home/kdedefaults]}
    for file in "${planned_cursor_config[$config_home/kcminputrc]}" "${defaults:+$defaults/kcminputrc}"; do
        [[ -e $file || -L $file ]] || continue
        [[ -f $file && -r $file ]] && have kreadconfig6 || return 1
        value=$(kreadconfig6 --file "$file" --group Mouse --key cursorTheme) || return 1
        if [[ -n $value ]]; then
            printf '%s' "$value"
            return 0
        fi
    done
    return 0
}

cursor_can_restore_original() {
    local path saved
    [[ -n ${first_aside[$cursor_theme_dir]:-} ]] || return 1
    IFS=$'\t' read -r _ path saved _ <<< "${first_aside[$cursor_theme_dir]}"
    [[ $saved == "$displaced"/* && -r $saved/index.theme && -s $saved/cursors/left_ptr ]] &&
        { [[ ! -e $path && ! -L $path ]] || installed_unchanged dir "$path"; }
}

if [[ -d $cursor_theme_dir && ! -L $cursor_theme_dir ]] && manifest_lists dir "$cursor_theme_dir"; then
    if cursor=$(selected_cursor); then
        if [[ $cursor == "$black_cursor_id" ]] && ! cursor_can_restore_original; then
            kept_packages[$cursor_theme_dir]=selected
            warn "$black_cursor_id is still selected. Choose another theme in Plasma's Cursors settings, then run uninstall.sh again."
        fi
    else
        kept_packages[$cursor_theme_dir]=unknown
        warn "couldn't read Plasma's cursor settings. Keeping $cursor_theme_dir. Run uninstall.sh again when Plasma's selection can be read."
    fi
fi

# Unified KDE + GTK surviving icon-selection guard (#110, #126, #127).
managed_icon_ids=()
for icon_id in "${known_icon_theme_ids[@]}"; do
    path=$data/icons/$icon_id
    if [[ -d $path && ! -L $path ]] && manifest_lists dir "$path"; then
        managed_icon_ids+=("$icon_id")
    fi
done
if ((${#managed_icon_ids[@]})); then
    surv_args=("$config_home" "$home" "$data/icons" "${XDG_DATA_DIRS:-}")
    ((dry_run)) && surv_args+=(--dry-run)
    ((restored)) && surv_args+=(--restored)
    [[ -d $backup ]] && surv_args+=(--backup-dir "$backup")
    [[ -f $icon_adoption && ! -L $icon_adoption ]] && surv_args+=(--adoption "$icon_adoption")
    for icon_id in "${managed_icon_ids[@]}"; do
        surv_args+=(--managed "$icon_id")
        icon_can_restore_original "$icon_id" && surv_args+=(--restorable "$icon_id")
    done
    if surv_out=$(python3 -I "$icon_prefs" check-surviving "${surv_args[@]}"); then
        declare -A warned_icon_sel=()
        while IFS=$'\t' read -r stag sid ssrcs ssels; do
            [[ $stag == KEEP && -n $sid ]] || continue
            kept_packages[$data/icons/$sid]=selected
            wkey="$ssels|$ssrcs"
            if [[ -z ${warned_icon_sel[$wkey]:-} ]]; then
                warned_icon_sel[$wkey]=1
                if [[ $ssels == *WhiteSur-lavender-light* || $ssels == *WhiteSur-lavender-dark* ]]; then
                    warn "$ssels is still selected in $ssrcs (and links to $icon_base_id). Choose another icon theme, then run uninstall.sh again."
                else
                    warn "$ssels is still selected in $ssrcs. Choose another icon theme, then run uninstall.sh again."
                fi
            fi
        done <<< "$surv_out"
    else
        for icon_id in "${managed_icon_ids[@]}"; do
            kept_packages[$data/icons/$icon_id]=unknown
        done
        warn "couldn't read KDE or GTK icon settings. Keeping installed WhiteSur Lavender icon themes. Run uninstall.sh again when settings can be read."
    fi
fi

# A manually selected GTK theme must remain usable after any config restore.
# The same name serves GTK 3 and GTK 4, so a selection keeps both folders.
gtk_targets=("$gtk_theme_dir/gtk-3.0	gtk.css" "$gtk_theme_dir/gtk-4.0	gtk.css")
if manifest_lists dir "$gtk_theme_dir"; then
    gtk_targets=("$gtk_theme_dir	gtk-3.0/gtk.css")
fi
gtk_selection=""
gtk_selection_read=0
gtk_kept=()
for gtk_entry in "${gtk_targets[@]}"; do
    IFS=$'\t' read -r gtk_target gtk_css <<< "$gtk_entry"
    if ! manifest_lists dir "$gtk_target" || ! is_kind dir "$gtk_target"; then
        continue
    fi
    saved=""
    if [[ -n ${first_aside[$gtk_target]:-} ]]; then
        IFS=$'\t' read -r _ _ saved _ <<< "${first_aside[$gtk_target]}"
    fi
    if [[ -z $saved || -L $saved || ! -f $saved/$gtk_css || ! -s $saved/$gtk_css ]] || ! installed_unchanged dir "$gtk_target"; then
        if ((!gtk_selection_read)); then
            gtk_args=("$config_home" "$home")
            if ((dry_run && restored)); then
                gtk_args+=("$backup")
            fi
            if ! gtk_selection=$(python3 -I "$here/scripts/gtk_theme.py" selected "${gtk_args[@]}"); then
                gtk_selection="unreadable GTK settings"
            fi
            gtk_selection_read=1
        fi
        if [[ -n $gtk_selection ]]; then
            kept_packages[$gtk_target]=selected
            kept_packages[$gtk_theme_dir/index.theme]=selected
            gtk_kept+=("$gtk_target")
        fi
    fi
done
if ((${#gtk_kept[@]})); then
    warn "Keeping the Platinum GTK theme ($gtk_selection). Choose another GTK style or resolve the unreadable settings, then rerun uninstall.sh."
fi

# The libadwaita import (install.sh) goes with the GTK 4 theme: take out our
# marked line unless the GTK 4 theme stays installed. A restored config
# copy normally has no such line already; this also covers a file the
# restore left alone.
adw_keep=0
for gtk_target in "${gtk_kept[@]}"; do
    [[ $gtk_target == "$gtk_theme_dir/gtk-4.0" || $gtk_target == "$gtk_theme_dir" ]] && adw_keep=1
done
adw_css=$config_home/gtk-4.0/gtk.css
if ((!adw_keep)) && [[ -e $adw_css || -L $adw_css ]]; then
    adw_args=(remove "$adw_css")
    ((dry_run)) && adw_args+=(--dry-run)
    if adw_out=$(python3 -I "$here/scripts/gtk_theme.py" adw-import "${adw_args[@]}" 2>&1); then
        if [[ $adw_out == removed ]]; then
            plan "remove the Platinum libadwaita import from $adw_css"
            say "Removed the Platinum libadwaita import from $adw_css"
        fi
    else
        warn "couldn't remove the libadwaita import from $adw_css ($adw_out); delete its macos9-theme lines by hand"
    fi
fi

# A terminal profile can select the palette independently of the global theme.
# Check the configuration which survives uninstall, including inactive profiles.
terminal_palette_selection() {
    local file value
    file=$config_home/kwiterminalrc
    if [[ -e $file || -L $file ]]; then
        [[ -f $file && -r $file ]] || return 1
    fi
    value=$(kreadconfig6 --file kwiterminalrc --group Appearance --key ColorScheme) || return 1
    if [[ $value == "konsole:$terminal_scheme" ]]; then
        printf '%s\n' Kwi
        return 0
    fi
    if [[ -d $data/konsole && ! (-r $data/konsole && -x $data/konsole) ]]; then
        return 1
    fi
    for file in "$data"/konsole/*.profile; do
        [[ -e $file || -L $file ]] || continue
        [[ -f $file && -r $file ]] || return 1
        value=$(kreadconfig6 --file "$file" --group Appearance --key ColorScheme) || return 1
        if [[ $value == "${terminal_scheme%.colorscheme}" ]]; then
            printf '%s\n' "Konsole profile ${file##*/}"
            return 0
        fi
    done
}

readable_terminal_palette() {
    local file=$1 entry rgb red green blue
    [[ -f $file && -r $file ]] || return 1
    for entry in Background Foreground; do
        rgb=$(kreadconfig6 --file "$file" --group "$entry" --key Color) || return 1
        [[ $rgb =~ ^([0-9]{1,3}),([0-9]{1,3}),([0-9]{1,3})$ ]] || return 1
        red=${BASH_REMATCH[1]} green=${BASH_REMATCH[2]} blue=${BASH_REMATCH[3]}
        ((10#$red <= 255 && 10#$green <= 255 && 10#$blue <= 255)) || return 1
    done
}

terminal_palette_has_replacement() {
    local saved candidate parent resolved installed
    local -a search_paths
    installed=$(realpath -e -- "$terminal_scheme_path") || return 1
    if [[ -n ${first_aside[$terminal_scheme_path]:-} ]]; then
        IFS=$'\t' read -r _ _ saved _ <<< "${first_aside[$terminal_scheme_path]}"
        if [[ $saved == "$displaced"/* && (-e $saved || -L $saved) ]]; then
            # The restored file takes precedence over any system copy.
            [[ ! -L $saved ]] && readable_terminal_palette "$saved"
            return
        fi
    fi
    IFS=: read -r -a search_paths <<< "${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"
    for parent in "${search_paths[@]}"; do
        [[ $parent == /* ]] || continue
        candidate=$parent/konsole/$terminal_scheme
        [[ -f $candidate && -r $candidate ]] || continue
        resolved=$(realpath -e -- "$candidate") || continue
        # A higher-priority copy can shadow the rest of the search path.
        [[ $resolved != "$installed" ]] && readable_terminal_palette "$resolved"
        return
    done
    return 1
}

if manifest_lists file "$terminal_scheme_path" && is_kind file "$terminal_scheme_path" &&
    installed_unchanged file "$terminal_scheme_path" && ! terminal_palette_has_replacement; then
    if selection=$(terminal_palette_selection); then
        if [[ -n $selection ]]; then
            kept_packages[$terminal_scheme_path]=selected
            warn "Platinum Lavender is still selected in $selection. Choose another terminal color scheme and run uninstall.sh again."
        fi
    else
        kept_packages[$terminal_scheme_path]=unknown
        warn "Couldn't read the terminal color scheme settings. Keeping $terminal_scheme_path. Run uninstall.sh again when the settings can be read."
    fi
fi

# --- 2. Installed files, newest first ---------------------------------------
#
# Each entry leaves the record as soon as it's done, so a second run after
# a failure never redoes a step: a file put back is never taken for the
# installed one (finding 27). What's left alone stays on the record.
if ((!dry_run)) && ((${#entries[@]} > 1)); then
    printf 'uninstall\n' > "$uninstall_marker"
fi

had_plasma_style=0
# Only files whose content is what install.sh put there are removed; what
# you added or changed stays (finding 35). Track the simulated occupancy
# of targets through removal and restoration for a dry run.
index_sums
declare -A planned_path=()
for ((i = ${#entries[@]} - 1; i >= 1; i--)); do
    entry=${entries[i]}
    IFS=$'\t' read -r kind path _ <<< "$entry"
    [[ $kind == file || $kind == dir || $kind == link ]] || continue
    [[ -z ${kept_packages[$path]:-} ]] || continue
    if ! is_target "$kind" "$path"; then
        warn "the record lists $path, which isn't a place install.sh installs to; left alone"
        continue
    fi
    if [[ ! -e $path && ! -L $path ]]; then
        manifest_drop "$entry"
        drop_target_sums "$path"
        continue
    fi
    if ! is_kind "$kind" "$path"; then
        warn "$path isn't the $kind install.sh put there any more; left alone as yours"
        manifest_drop "$entry"
        drop_target_sums "$path"
        continue
    fi
    [[ $path == */desktoptheme/* ]] && had_plasma_style=1
    if [[ $kind == link ]]; then
        # Removed only while it points where install.sh made it point.
        if installed_link "$path"; then
            plan "remove the link $path"
            ((dry_run)) || rm -f "$path"
            planned_path[$path]=removed
        else
            warn "$path points somewhere else now; left alone as yours"
        fi
        manifest_drop "$entry"
        drop_target_sums "$path"
        continue
    fi
    if [[ $kind == file ]]; then
        if installed_file "$path"; then
            plan "remove $path"
            ((dry_run)) || rm -f "$path"
            planned_path[$path]=removed
        else
            warn "$path was changed since it was installed; left alone as yours"
        fi
        manifest_drop "$entry"
        drop_target_sums "$path"
        continue
    fi
    # A folder: its installed files/links, then the folders that held them.
    clean_args=("$manifest" "$path")
    ((dry_run)) && clean_args+=(--dry-run)
    clean_out=$(python3 -I "$manifest_ops" clean-dir "${clean_args[@]}")
    if [[ $clean_out == REMOVED ]]; then
        plan "remove $path"
        planned_path[$path]=removed
    else
        IFS=$'\t' read -r _ _ kept_preview <<< "$clean_out"
        plan "remove the installed files in $path"
        warn "kept what you added or changed in $path: $kept_preview"
    fi
    manifest_drop "$entry"
    drop_target_sums "$path"
done

# What was in the way of an install target goes back. If more than one
# thing was moved aside from the same place (you changed the installed file
# and installed again), the one from before the first install goes back and
# the later ones are kept in the dated folder; the later ones go first, so
# a second run after an interruption can't mix them up (finding 39).
for entry in "${entries[@]:1}"; do
    IFS=$'\t' read -r kind path saved _ <<< "$entry"
    [[ $kind == displaced && ${first_aside[$path]:-} != "$entry" ]] || continue
    [[ -z ${kept_packages[$path]:-} ]] || continue
    if [[ $saved != "$displaced"/* || ! (-e $saved || -L $saved) ]]; then
        manifest_drop "$entry"
        continue
    fi
    later=$keep/later-versions/${saved#"$displaced"/}
    plan "keep the later version of $path (moved aside by a reinstall) in $later"
    if ((!dry_run)); then
        mkdir -p "$(dirname "$later")"
        mv -T "$saved" "$later"
    fi
    manifest_drop "$entry"
    warn "a later version of $path (yours, moved aside when install.sh ran again) is kept in $later"
done
for entry in "${entries[@]:1}"; do
    IFS=$'\t' read -r kind path saved _ <<< "$entry"
    [[ $kind == displaced && ${first_aside[$path]:-} == "$entry" ]] || continue
    [[ -z ${kept_packages[$path]:-} ]] || continue
    if ! is_target file "$path" && ! is_target dir "$path" && ! is_target link "$path"; then
        warn "the record lists $path as moved aside, which isn't a place install.sh installs to; left alone"
    elif [[ $saved != "$displaced"/* || ! (-e $saved || -L $saved) ]]; then
        warn "the moved-aside copy of $path isn't in $displaced any more"
        manifest_drop "$entry"
    elif [[ (-e $path || -L $path) && ${planned_path[$path]:-} != removed ]]; then
        warn "$path is taken by something else, so the earlier one stays in $saved; move that away and run uninstall.sh again"
    else
        plan "put back the earlier $path"
        ((dry_run)) || mv -T "$saved" "$path"
        planned_path[$path]=restored
        manifest_drop "$entry"
        say "Put back the earlier $path"
    fi
done

((had_plasma_style)) && drop_plasma_caches

# A previous run may have published its cleanup hook and link, then failed
# before publishing the module. Retire them before collecting empty parents.
find_kde_quick
if [[ ! -e $quick_module && ! -L $quick_module ]]; then
    remove_passthrough
fi

# Folders install.sh created, deepest first, if nothing else is in them now.
for ((i = ${#entries[@]} - 1; i >= 1; i--)); do
    entry=${entries[i]}
    IFS=$'\t' read -r kind path _ <<< "$entry"
    [[ $kind == madedir ]] || continue
    is_target_parent "$path" || continue
    if [[ ! -e $path && ! -L $path ]]; then
        manifest_drop "$entry"
    elif [[ -d $path && ! -L $path ]] && [[ -z $(ls -A "$path" 2> /dev/null) ]]; then
        plan "remove the empty folder $path"
        ((dry_run)) || rmdir "$path"
        manifest_drop "$entry"
    fi
done

if ((!dry_run)); then
    for dir in "$displaced"/*/; do
        [[ -d $dir ]] && { rmdir "$dir" 2> /dev/null || true; }
    done
    rmdir "$displaced" 2> /dev/null || true
fi

# Qt Quick apps started from the session's environment (it still names the
# Platinum Qt Quick style until the next login) keep working (finding 49).
leave_passthrough

# Anything still to do keeps the record for another run.
left=0
for entry in "${manifest_entries[@]:1}"; do
    case ${entry%%	*} in file | dir | link | displaced | temp) left=1 ;; esac
done
if ((left)); then
    if ((dry_run)); then
        note "Dry run done: some things would be left (see the warnings above)."
        exit 0
    fi
    warn "some things were left alone (see the warnings above). The install record stays in $manifest with just those; sort them out, then run uninstall.sh again (it won't redo what's done)"
    exit 1
fi

if ((!dry_run)); then
    rm -f "$manifest" "$state/lock" "$icon_adoption" "$restore_decision_file" "$uninstall_marker" "$gtk_later_file" "$menu_layout_mode_file" "$apple_icon_marker"
    rmdir "$state" 2> /dev/null || true
else
    plan "remove the install record $manifest"
fi
say "Removed the Platinum style (widgets and Qt Quick), decoration, color scheme, Plasma style, global theme, global menu, About This Computer, wallpapers, cursors, icons, GTK 3 and GTK 4 theme, terminal palette, Kate color theme and login script"
if ((shell_failed)); then
    warn "$shell_failed_message"
    exit 1
fi
((about_favorite_pending)) && exit 1

if ((restored)); then
    note "Log out and back in once to finish (the window decoration, the login script and GTK apps)."
elif ((!dry_run)); then
    note "Log out and back in once to finish (the login script is gone)."
fi
((dry_run)) && note "Dry run done."
exit 0
