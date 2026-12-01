# SPDX-License-Identifier: BSD-2-Clause
# Kicker shares its app pins through Plasma Activities. Row order belongs
# to the launcher instance and is saved by the same model its sidebar uses.
about_favorite_marker=$state/about-favorite
about_favorite_id=applications:platinum.about.desktop
about_favorite_pending_value=$about_favorite_id$'\t'linked-pending-order
about_favorite_legacy_value=$about_favorite_id$'\t'pending
about_favorite_removed=0
about_favorite_planned=0
about_favorite_error=""

about_favorite_call() { # method [bus name]
    LC_ALL=C dbus-send --session --print-reply --reply-timeout=4000 \
        --dest="${2:-org.kde.ActivityManager}" /ActivityManager/Resources/Linking \
        "org.kde.ActivityManager.ResourcesLinking.$1" \
        string:org.kde.plasma.favorites.applications "string:$about_favorite_id" string::global
}

about_favorite_link() {
    about_favorite_call "$1" 2> /dev/null
}

# The unique bus name (":1.42") of the running Activity Manager. The bus never
# starts a service for a unique name and never gives it to another process.
about_favorite_owner() {
    local reply
    reply=$(dbus-send --session --print-reply --reply-timeout=4000 --dest=org.freedesktop.DBus / \
        org.freedesktop.DBus.GetNameOwner string:org.kde.ActivityManager 2> /dev/null) || return 1
    [[ $reply =~ string[[:blank:]]+\"(:[0-9]+\.[0-9]+)\" ]] || return 1
    printf '%s\n' "${BASH_REMATCH[1]}"
}

# True when dbus-send's error proves that a call to a unique name never ran:
# no bus connection, the process is gone, or it has no such object or method.
# NoReply, timeouts and anything else are ambiguous, because the call may have
# run or may still run. Don't use this for calls to org.kde.ActivityManager:
# the bus can hold those while it starts the service, and dbus-send can give
# up with NoReply before the bus delivers or drops them (#404).
about_favorite_call_rejected() { # dbus-send's stderr
    case $1 in
        "Failed to open connection to "* | \
            "Error org.freedesktop.DBus.Error.ServiceUnknown: "* | \
            "Error org.freedesktop.DBus.Error.NameHasNoOwner: "* | \
            "Error org.freedesktop.DBus.Error.UnknownObject: "* | \
            "Error org.freedesktop.DBus.Error.UnknownInterface: "* | \
            "Error org.freedesktop.DBus.Error.UnknownMethod: "*) return 0 ;;
    esac
    return 1
}

about_favorite_paths_match() {
    local result=$1 shell_config shell_data
    [[ $result == *"M9_KICKER_CONFIG "* && $result == *"M9_KICKER_DATA "* ]] || return 1
    shell_config=${result#*M9_KICKER_CONFIG }
    shell_config=${shell_config%%$'\n'*}
    shell_data=${result#*M9_KICKER_DATA }
    shell_data=${shell_data%%$'\n'*}
    # A caller can use alternate XDG paths while sharing the live D-Bus.
    [[ -n $shell_config && -n $shell_data &&
        $(readlink -m -- "$shell_config") == "$(readlink -m -- "$config_home")" &&
        $(readlink -m -- "$shell_data") == "$(readlink -m -- "$data")" ]]
}

about_favorite_session_matches() {
    shell_running_on_bus || return 1
    local result
    result=$(menu_shell_script '
        print("M9_KICKER_CONFIG " + userDataPath("config")
            + "\nM9_KICKER_DATA " + userDataPath("data"));
    ') || return 1
    about_favorite_paths_match "$result"
}

about_favorite_owned() {
    [[ -f $about_favorite_marker && ! -L $about_favorite_marker ]] || return 1
    local content
    content=$(< "$about_favorite_marker")
    [[ $content == "$about_favorite_id" || $content == "$about_favorite_pending_value" ||
        $content == "$about_favorite_legacy_value" ]]
}

about_favorite_order_pending() {
    [[ -f $about_favorite_marker && ! -L $about_favorite_marker &&
        $(< "$about_favorite_marker") == "$about_favorite_pending_value" ]]
}

about_favorite_write_marker() { # value
    local value=$1 tmp
    if [[ -e $about_favorite_marker || -L $about_favorite_marker ]]; then
        about_favorite_owned || return 1
        tmp=$(mktemp "$state/.about-favorite.XXXXXX") || return 1
        if ! printf '%s\n' "$value" > "$tmp" || ! mv -fT "$tmp" "$about_favorite_marker"; then
            rm -f -- "$tmp"
            return 1
        fi
    else
        (set -o noclobber; printf '%s\n' "$value" > "$about_favorite_marker") || return 1
    fi
}

pin_about_favorite() {
    shell_running_on_bus || return 0

    local result applet_id linked need_order=0
    result=$(menu_shell_script '
        var widgets = [];
        panels().forEach(function (panel) {
            if (panel.location === "top") {
                widgets = widgets.concat(panel.widgets("org.kde.plasma.kicker"));
            }
        });
        print("M9_KICKER_CONFIG " + userDataPath("config")
            + "\nM9_KICKER_DATA " + userDataPath("data"));
        if (widgets.length === 1) {
            print("\nM9_KICKER_ID " + widgets[0].id);
        }
    ') || return 1
    about_favorite_paths_match "$result" || return 0

    if ((dry_run)); then
        # On a first --apply, Plasma has not switched to Platinum's panel yet.
        if ((!apply)) || [[ $active == "$lnf_id" ]]; then
            [[ $result =~ M9_KICKER_ID[[:blank:]]([0-9]+) ]] || return 0
        fi
        if linked=$(about_favorite_link IsResourceLinkedToActivity) &&
            [[ $linked == *"boolean true"* ]] && ! about_favorite_order_pending; then
            return 0
        fi
        plan "put About This Computer first among application favorites in the top-panel Applications Menu"
        return 0
    fi

    [[ $result =~ M9_KICKER_ID[[:blank:]]([0-9]+) ]] || return 0
    applet_id=${BASH_REMATCH[1]}

    have qml6 && have kbuildsycoca6 && have timeout || return 1
    linked=$(about_favorite_link IsResourceLinkedToActivity) || return 1
    case $linked in
        *"boolean false"*)
            # An absent link makes any old ownership record stale. Claim the
            # new pin only after Activity Manager acknowledges its creation.
            if [[ -e $about_favorite_marker || -L $about_favorite_marker ]]; then
                about_favorite_owned && rm -f -- "$about_favorite_marker" || return 1
            fi
            about_favorite_link LinkResourceToActivity > /dev/null || return 1
            about_favorite_write_marker "$about_favorite_pending_value" || return 1
            need_order=1
            ;;
        *"boolean true"*)
            # Respect an independently pinned entry and any order the user
            # chose after a previous install; only finish a pending first pin.
            if about_favorite_order_pending; then
                need_order=1
            fi
            ;;
        *) return 1 ;;
    esac
    ((need_order)) || return 0

    # The live model receives the link signal first and may save its appended
    # order. Let it handle that signal before using a short-lived model to
    # move the row, then have the live model reload its order via KSycoca.
    menu_shell_script 'print("M9_KICKER_READY");' > /dev/null || return 1
    QT_QPA_PLATFORM=offscreen timeout 5 qml6 "$here/scripts/about-favorite.qml" -- \
        "org.kde.plasma.kicker.favorites.instance-$applet_id" "$about_favorite_id" >&2 || return 1
    kbuildsycoca6 --noincremental > /dev/null 2>&1 || return 1
    about_favorite_write_marker "$about_favorite_id" || return 1
    say "About This Computer is first among the Applications Menu's application favorites"
}

unpin_about_favorite() {
    about_favorite_removed=0
    about_favorite_planned=0
    about_favorite_error=""
    [[ -e $about_favorite_marker || -L $about_favorite_marker ]] || return 0
    if ! about_favorite_owned; then
        about_favorite_error="the About This Computer favorite record ($about_favorite_marker) is unexpected; left it alone"
        return 1
    fi
    local marker_value linked owner="" unlink_error restore
    marker_value=$(< "$about_favorite_marker")
    if [[ $marker_value == "$about_favorite_legacy_value" ]]; then
        # Older versions wrote this before requesting the pin. It is not
        # evidence of ownership.
        plan "discard the unconfirmed About This Computer favorite record"
    else
        plan "remove the About This Computer favorite added by install.sh"
    fi
    about_favorite_planned=1
    if ((dry_run)); then
        return 0
    fi

    if [[ $marker_value == "$about_favorite_legacy_value" ]]; then
        if ! rm -f -- "$about_favorite_marker"; then
            about_favorite_error="couldn't remove the About This Computer favorite record ($about_favorite_marker)"
            return 1
        fi
        about_favorite_removed=1
        say "Discarded the unconfirmed About This Computer favorite record"
        return 0
    fi

    if ! about_favorite_session_matches; then
        about_favorite_error="couldn't remove the About This Computer favorite; rerun uninstall.sh from your Plasma session"
        return 1
    fi

    # Verify Activity Manager is reachable before retiring the marker so an
    # unavailable service keeps the retry record intact (#402).
    local need_unlink=0
    linked=$(about_favorite_link IsResourceLinkedToActivity) || linked=""
    case $linked in
        *"boolean true"*) need_unlink=1 ;;
        *"boolean false"*) ;;
        *)
            about_favorite_error="couldn't remove the About This Computer favorite; rerun uninstall.sh from your Plasma session"
            return 1
            ;;
    esac

    # Unlink through the running process's own name. If it exits first, the
    # call fails at once instead of waiting for the service to start (#404).
    if ((need_unlink)) && ! owner=$(about_favorite_owner); then
        about_favorite_error="couldn't remove the About This Computer favorite; rerun uninstall.sh from your Plasma session"
        return 1
    fi

    # Retire the record before unlinking so a local deletion failure leaves
    # the pin in place and cannot leave stale ownership after successful undo.
    if ! rm -f -- "$about_favorite_marker"; then
        about_favorite_error="couldn't remove the About This Computer favorite record ($about_favorite_marker)"
        return 1
    fi
    if ((!need_unlink)); then
        about_favorite_removed=1
        say "Removed the About This Computer favorite record"
        return 0
    fi

    if ! unlink_error=$(about_favorite_call UnlinkResourceFromActivity "$owner" 2>&1 > /dev/null); then
        restore=0
        linked=$(about_favorite_link IsResourceLinkedToActivity) || linked=""
        case $linked in
            *"boolean true"*) restore=1 ;;
            *"boolean false"*) ;;
            *)
                # The pin was there just before. A rejected call can't have
                # removed it, so the record still holds (#403). After an
                # ambiguous failure it may be gone, and a kept record could
                # claim a pin the user adds later.
                if about_favorite_call_rejected "$unlink_error"; then
                    restore=1
                else
                    about_favorite_error="couldn't verify removal of the About This Computer favorite; check Favorites in Plasma"
                    return 1
                fi
                ;;
        esac
        if ((restore)); then
            if about_favorite_write_marker "$marker_value"; then
                about_favorite_error="couldn't remove the About This Computer favorite; rerun uninstall.sh from your Plasma session"
            else
                about_favorite_error="couldn't remove the About This Computer favorite or save its retry record"
            fi
            return 1
        fi
    fi
    about_favorite_removed=1
    say "Removed the About This Computer favorite"
}
