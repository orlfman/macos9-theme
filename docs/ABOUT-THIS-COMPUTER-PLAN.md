# Plan: About This Computer

Written 2026-11-26 by Claude Code (Opus 5.5) at the user's request. The user
prefers this and the Control Strip over a fake window shade (KWin removed
shading on Wayland in 2025).

The [menu bar plan](ABOUT-THIS-COMPUTER-MENU-PLAN.md) covers window controls,
PNG capture, and Ctrl+M.

## Standalone build

The first C++ Qt 6 Widgets build has the Tux and distro header, a three-column
system memory summary and a native table with application icons and memory
bars. It uses the Plasma session's widget style and window decoration. The
collector samples on a worker thread every two seconds while the window is
visible and restored. The application owns a D-Bus name scoped to the
graphical session.

Run these commands from the repository root to build and test in the sandbox.

```bash
cmake -S apps/about-this-computer -B dev/build/about-this-computer -G Ninja
cmake --build dev/build/about-this-computer
ctest --test-dir dev/build/about-this-computer --output-on-failure
decoration/build.sh
style/build.sh
M9_DECORATION=platinum QSTYLE=Platinum dev/app-test.sh about-this-computer \
  "$PWD/dev/build/about-this-computer/about-this-computer" platinum
```

The standalone build produces `about-this-computer`. Installation gives the copy
its permanent name, `platinum-about`.

## Goal

A small app that recreates Mac OS 9.2.2's **About This Computer** window
for any Linux distribution running the theme: the banner, the memory
summary and the list of running applications with memory bars, drawn by
the Platinum style and decoration. Opened from the Apple-menu stand-in,
as its first item, like on OS 9.

Reference: `reference/dialog-about-this-computer.png` (1440×1050, window at
about x 178–656, y 292–571; measure properly first, see Order of work).

## User decisions (2026-11-26)

1. **Banner = Tux plus the distribution's name.** The name is read from the
   system, so it works on any distro, not only CachyOS. The logo is always
   a regular Tux the penguin, since every distro runs the Linux kernel
   (changed the same day from per-distro logos: simpler, and no logo
   lookup). No Mac OS logo, no "Mac OS" wordmark, no Apple copyright line
   (AGENTS.md legal rules).
2. **Memory bars show each app's share of total RAM.** OS 9's bars showed
   use of a fixed per-app partition, which Linux doesn't have.

## What the window shows

| Mac OS 9.2.2 | This app | Source |
| --- | --- | --- |
| Banner: Mac OS logo + "Mac OS 9.2" | Tux + banner name (below) | Bundled Tux image; name from `/etc/os-release` (`/usr/lib/os-release` fallback) via `KOSRelease` (KF6 CoreAddons, already a theme dependency) |
| Version: Mac OS 9.2.2 | `PRETTY_NAME` | os-release |
| Built-in Memory: 512 MB | Total RAM | `MemTotal` in `/proc/meminfo` |
| Virtual Memory: 513 MB used on Mac OS | Swap total and where it lives (below) | `/proc/swaps` |
| Largest Unused Block: 479.7 MB | Available memory | `MemAvailable` in `/proc/meminfo` |
| Mac OS ROM 9.2.1 (right column, top) | `Linux <kernel release>` | `/proc/sys/kernel/osrelease` |
| ™ & © Apple Computer, Inc. (right column, bottom) | `KDE Plasma <version>` | `X-KDE-PluginInfo-Version` in `plasma.desktop` under `$XDG_DATA_DIRS/wayland-sessions` or `xsessions` (upstream file, so every distro has it; 6.8.3 here); fall back to `plasmashell --version` |
| App list: icon, name, size, bar | Running apps plus one system row (below) | cgroups and `/proc/<pid>/smaps_rollup` |

Sizes: MB with one decimal below 1 GB, GB with one decimal above, as OS 9
printed them. Refresh every 2 s, as the original updated live.

### Banner name

`NAME` plus `VERSION_ID` when the version is a release number, so
"Fedora Linux 43", "Ubuntu 26.04", "Debian GNU/Linux 13", "Arch Linux",
"CachyOS Linux". Leave the version out when `BUILD_ID=rolling` or
`VERSION_ID` is a date stamp (openSUSE Tumbleweed's `20261120`). Shrink or
horizontally condense the text to fit the banner rather than wrap.

### Tux

A regular Tux the penguin, bundled with the app (distros don't reliably
ship one), drawn at the size of OS 9's logo square (measure). Use Larry
Ewing's original Tux or a faithful SVG of it: its terms allow use and
modification with credit to Larry Ewing and The GIMP. Record the source
and that credit in the component folder and README credits. **Downloaded
2026-11-26** at the user's request: `apps/about-this-computer/tux/sit3-shine.7.gif`
(327×360 GIF with transparency, the Internet Archive copy since the
original page is gone), with source, checksum and terms in `CREDITS.md`
there. The README also credits Larry Ewing and The GIMP.

### Virtual Memory line

One device: `16 GB on nvme2n1p2`, `8 GB swap file`, or `62 GB compressed
(zram)`. Several: the total and the count (`78 GB on 2 devices`), with the
breakdown in a tooltip. None: `Off`. (This machine has zram 62 GB plus a
16 GB partition.)

### App list and memory

- **Grouping.** On systemd systems Plasma starts each app in its own
  cgroup under `user@<uid>.service/app.slice`: `app-<id>@<uuid>.service`
  or `app-<id>-<instance>.scope`, including units in nested slices. Decode
  systemd's hex escapes and merge entries with the same ID. Match the full
  ID first, then try launcher prefixes, including multi-dash prefixes.
  Recognize Flatpak's launcher prefix and Snap's dot and dash UUID suffixes. Skip
  autostart units, D-Bus helper slices and their descendants, and non-app
  service units. Use process ancestry and desktop-launcher identity to
  connect split app scopes to visible desktop entries.
- **Measure.** Sum PSS (`Pss:` in `/proc/<pid>/smaps_rollup`) over the
  group's `cgroup.procs`, recursively. Not `memory.current`, which counts
  page cache: for Firefox here it read 2.47 GiB against 1.9 GiB PSS (2026-11-26).
  The user's own processes are readable without root.
- **Name and icon** from `<id>.desktop` in `$XDG_DATA_DIRS/applications`
  (which includes Flatpak's export directories): `Name` and `Icon`.
- **System row.** One row named after the distro (`PRETTY_NAME`) with a
  small Tux. Estimate its memory as `MemTotal − MemAvailable − Σ (Pss −
  Pss_File)`, clamped at 0. App rows still show full PSS. File-backed PSS
  is omitted from the subtraction because available memory already
  accounts for reclaimable file cache.
- **Order.** Alphabetical, system row included, as in the capture.
- **Bars.** Share of `MemTotal` (decision 2). On a 64 GB machine most bars
  will be short (Firefox at 1.9 GB is about 3%), so give any non-zero value
  at least one filled pixel.
- **Without a systemd user cgroup** (including non-systemd distros such as
  Artix, Void, Gentoo with OpenRC, or Alpine), group the user's processes by
  their highest matched ancestor. Compare `/proc/<pid>/exe` with the desktop
  entry's `Exec`, including binaries alongside a launcher script in a
  private package directory. With a systemd user cgroup present, the app
  inventory stays scoped to `app.slice` even when the slice is empty or absent.

## Implementation

- C++ Qt 6 Widgets app, so it picks up the Platinum QStyle and KWin
  decoration on its own. Build dependencies include Qt 6 Widgets, DBus
  and Concurrent, KF6 Config, CoreAddons, IconThemes and WindowSystem,
  and CMake.
- Keep the data layer (os-release, meminfo, swaps, cgroup walking, PSS,
  desktop file lookup) in plain functions that take a root directory, so
  tests run on fixture trees.
- One window per session: a second launch raises the existing window
  (unique D-Bus name through Qt DBus, with an activation token supplied by
  the launcher on Wayland).
- Window title "About This Computer". Fixed width, resizable height for the
  list, as OS 9's window had a grow box.
- Banner font: OS 9 used a condensed light serif that can't ship. Use the
  system serif condensed to fit, unless the user picks a bundled font with
  an open license.
- Folder: `apps/about-this-computer/` (new component, own Claims row when
  work starts).

## Install and integration

- `install.sh` builds it with the other compiled parts and installs it at
  `~/.local/lib/macos9-theme/platinum-about`. It adds
  `platinum.about.desktop` to `$XDG_DATA_HOME/applications`, which defaults to
  `~/.local/share/applications`. `uninstall.sh` removes both.
- KDE's stock Applications Menu shows the launcher under System. Its recent
  sections are prepended to the list by Kicker. The user chose to keep the
  stock widget on 2026-11-30.
- `--apply` (and plain install when Platinum is already the active global
  theme) puts it first among application favorites when the running shell has
  one top-panel Kicker and it is not already pinned. Plasma Activities shares
  pins across launchers. Kicker stores the row order for the current activity
  and the global fallback. Updates preserve an independently pinned entry and
  any later reordering by the user. Uninstall removes the global pin if the
  installer added it and the running Plasma session owns those XDG directories.
- Preflight configures the Qt 6 and KDE Frameworks dependencies, including KF6
  Icon Themes.

The user approved the installed executable `platinum-about` and launcher
`platinum.about.desktop` on 2026-11-30.

## Order of work

1. **Measure** the reference into `docs/REFERENCE.md`: window and banner
   size, logo square, label and value columns, line spacing, list row
   height, bar size and colors, fonts.
2. **Data layer and tests**: os-release samples (Arch, CachyOS, Fedora,
   Debian, Ubuntu, openSUSE Tumbleweed, NixOS, Alpine; missing `LOGO`;
   quoted and escaped values), `/proc/swaps` (zram, partition, file, none),
   cgroup names (service, scope, flatpak, snap, escapes, autostart and D-Bus
   skipped), PSS sums and the system row on a fixture `/proc`.
3. **Window**: render offscreen in the sandbox with the Platinum style,
   compare with the reference (`tools/compare.py diff`), record in AUDIT.
4. **Install and uninstall**, with `dev/test-install.sh` coverage.
5. **Apple-menu entry** (needs the `plasma` claim).
6. **Audit and the user's on-screen review.**

## Open questions

- Executable and desktop file names (above).
- Banner font: system serif or a bundled open-license font.
