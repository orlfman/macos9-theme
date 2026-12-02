# macos9-theme: audit log

Rules: AGENTS.md "Audits". Newest sections first. Finding numbers run across
the whole project and are never reused.

## 2026-12-01, Claude Code (Claude Opus 5.5) — fix #441 (lazy submenu refresh after a renumber)

**#441 fixed (installed 23:09 and reviewed by the user on the live desktop: "Looks good").** After a renumber, `rekeyAction()` in `third_party/libdbusmenuqt/dbusmenuimporter.cpp` requests `GetLayout(newId)` right away only for a submenu that's loading, waiting, visible, or has a visible submenu nested inside it. Other loaded submenus go into `m_staleSubmenus`. A stale submenu is fetched when it's next opened (`slotMenuAboutToShow`, with its items still showing, so there's no "Loading…" flash), or when Search is used. `AppMenuModel::insertSearchActionsIntoMenu()` calls the new `DBusMenuImporter::refreshStaleMenus()`, which also fetches stale submenus uncovered in the next 250 ms, so search results trigger current IDs.

- **Second bug found while measuring (same fix).** A refresh that raced with another renumber failed with the unknown ID error and left no applied layout, so the submenu stopped being treated as loaded. In `7e470d5`/`9bc1d2c` its items then kept old IDs until the next renumber that happened to reload them. Now a submenu counts as loaded if it has applied history, is stale, or has any real items.
- **Tests.** `firefoxRenumberKeepsOpenMenu` now checks that the hidden File menu keeps its old IDs after a renumber, that Search updates them, and that opening the stale heading updates them without "Loading…" so a click reaches the current ID. Each renumber with a visible heading and folder needs at most 3 `GetLayout`s (it was 5). The `renumberCost` benchmark gained `BENCH_FOLDERS` (folders opened before timing) and `BENCH_SETTLE_MS`, and reports `GetLayout`/`AboutToShow` per renumber. With the committed importer, the new hidden-menu check fails.
- **Results** (offscreen, Release, 60 renumbers, nothing open): **1.0 `GetLayout` per renumber with 0, 10, 30 or 100 loaded folders**, compared with 4.0 for `9bc1d2c`, which this benchmark understates because of the bug above. In the live log it grew from 10 to 35. CPU per renumber was 1.4–2.0 ms vs 1.4–2.7 ms (noisy), and heap growth +0.9–2.0 KiB vs +4.1–25.5 KiB. Folder fill (10.5 ms), "(Empty)" (13 ms) and removed-folder close (266 ms) times are unchanged.

**Checks.** Release with `-Werror`: no warnings, CTest 9/9, and 20 repeats of `appmenumodel`/`appmenuapplet` passed. ASan/UBSan: CTest 9/9 and two benchmark configurations (30 folders; 300 reversed items) with 0 reports. Standalone repo: CTest 8/8. **Limits:** offscreen only, and not installed or reviewed live. A Search started within one round trip after a renumber can still return stale items for a few milliseconds.

## 2026-12-01, Claude Code (Claude Opus 5.5) — empty folders in Firefox (#442)

The user's screencast (`~/Videos/Screencasts/Screencast_20261201_222856.webm`, 51 s) showed two empty-folder problems. Only menu behavior is noted here, not bookmark or history names.

- **#442 (P2, fixed; installed 22:49 and reviewed by the user on the live desktop: "Looks good") — Empty folders show nothing or lose their submenu arrow.** (1) Hovering an empty bookmarks folder showed "Loading…" briefly and then nothing (3.2–3.5 s). #424 closes a submenu after an empty reply, while Firefox's own menus show a disabled "(Empty)". (2) History's Recently Closed Tabs and Recently Closed Windows had no submenu arrow, highlighted like commands and opened nothing (22–26 s). libdbusmenu-glib removes `children-display` when a folder's last child is deleted, and #432's `actionNeedsRecreate()` then rebuilt the folder as a plain action. KDE's importer never drops a submenu.
- **Fix.** `actionNeedsRecreate()` still recreates an item that gains a submenu. An existing submenu is kept when `children-display` disappears. Whether an item is a submenu is no longer part of the #440 rekey signature, so an empty folder renumbered without its marker still matches. A successful empty layout for a visible submenu replaces "Loading…" with a disabled "(Empty)" (French "(Vide)"), and the submenu stays open. "(Empty)" is removed when items arrive or the menu hides, and it follows a rekey. Errors and expired renumber waits still close the submenu. The user chose this behavior for all apps (Qt apps always mark submenus, so (1) only changes their empty submenus).
- **Limit.** A folder that was already empty and unmarked when the importer loaded the menu (for example after switching apps) looks exactly like a command and still shows no arrow.

**Checks.** Updated the #424 empty-reply, #432 submenu and #440 unfilled-renumber tests to the new behavior. Added a markerless empty-folder renumber check. Release with `-Werror`: no warnings, CTest 9/9, and 20 repeats of `appmenumodel`/`appmenuapplet` passed. ASan/UBSan: CTest 9/9 and 3 benchmark configurations with 0 reports. The renumbered empty folder showed "(Empty)" in 13 ms, filled folders took 10.6 ms, and a removed folder closed after 266 ms. With the previous importer (`7e470d5`), the 5 affected checks fail. Standalone repo: CTest 8/8. **Limits:** not yet installed or reviewed live. While fixing it, an ASan run caught a use-after-free in a line I'd added to the test (a stale `fileAction` pointer after File was re-added). It was fixed in the test, and the importer wasn't involved.

## 2026-12-01, Claude Code (Claude Opus 5.5) — #440 live check with Firefox (#441)

With the user's OK, installed the working tree (`./install.sh`, default mode, 22:18) and restarted plasmashell. It loaded the new `platinum.globalmenu.so` with the panel unchanged, and no crashes were logged. The user then used Firefox's Bookmarks and History folders for about 80 seconds while a read-only `dbus-monitor` ran. Only counts, IDs and label hashes were analyzed, and the log was deleted afterward at the user's request for privacy.

- **#440 verified live.** Firefox renumbered the root 22 times. Of 17 unknown ID errors, **16 ended with the folder filled under its new ID in 2.6–13.1 ms**, and no `closed` was sent for the old ID. One couldn't be traced because its parent loaded before logging began, and it wasn't closed either. After renumbers, no `AboutToShow` reloads of the headings were sent. `opened` and `closed` balanced (101 each), as expected from moving between folders. The user didn't click items, so live clicks after a renumber are covered by tests only. The user didn't report the bar switching to the desktop menu during this test (plan step 6), but it wasn't checked specifically.
- **#441 (P3, open) — Every renumber refreshes every loaded submenu, so the cost grows with use.** `GetLayout` requests in the 300 ms after each renumber grew from 10 to 35 over the session, as more folders were loaded. Each is small (replies in a few ms), but the count only grows until the window or app changes. Suggested fix: refresh only visible submenus and the open path right away. Mark hidden, loaded ones stale and reload them when they're next opened. Keep stale items out of Search until reloaded, or refresh before searching.

## 2026-12-01, Claude Code (Claude Opus 5.5) — fix #440 (Firefox renumbering)

**#440 fixed (working tree, uncommitted; not yet installed or reviewed on the live desktop).** Implemented `docs/GLOBAL-MENU-FIREFOX-PLAN.md` in `plasma/globalmenu/third_party/libdbusmenuqt/dbusmenuimporter.cpp`, with tests in `tests/appmenumodeltest.cpp`. Also copied both files to `~/Files/Archive/projects/platinum-global-menu`. They were identical to the theme's committed copies before the change.

- **Rekey instead of recreate.** `rekeyRenumberedChildren()` runs after the #431 stale check. It pairs incoming unknown IDs with current actions whose IDs vanished, using signatures: mnemonic-free label, separator, submenu and toggle type. KDE titles are excluded because they're always recreated. `alignSignatures()` uses an O(n) path for identical lists. Otherwise it uses a hashed longest-common-subsequence up to 250,000 cells (uint16, at most about 1 MB), and an O(n + m) in-order greedy match beyond that. `rekeyAction()` moves `m_actionForId`, the ID property, `m_ownedSubmenus`, `m_loadingActions` and renumber waits. It clears `m_appliedLayouts` and pending updates for the old ID.
- **Current IDs.** The `triggered` and `destroyed` handlers read `_dbusmenu_id` when they run instead of capturing it.
- **Submenus.** Each rekeyed submenu that was loaded, loading or waiting gets one `GetLayout(newId)`, with no `AboutToShow` or `opened`. Step 0 showed Firefox's renumbered folder already has its items.
- **Unknown ID errors.** libdbusmenu's "does not refer to a menu item" error on a loading submenu keeps "Loading…" for up to 250 ms, using one shared single-shot timer. Hiding the menu, forgetting the item or a rekey cancels it. Other errors behave as before.

**Tests.** New `firefoxRenumberKeepsOpenMenu` uses a Firefox-like exporter: filling a folder on first open renumbers the whole tree, the old ID gets libdbusmenu's error, then `LayoutUpdated(rev, 0)`. It checks the open heading and folder stay open, there are 0 model resets, headings and actions are the same objects, and clicks (including in a hidden submenu) use current IDs. Duplicate labels keep their order. 10 more renumbers send no `opened` or `AboutToShow` and at most 5 `GetLayout`s each. It also covers two renumbers back to back, a rekeyed item that's then removed (property update for its last ID, no UAF under ASan), and a changed heading label (recreated). New `unknownIdWithoutRenumber`: with a real removal, the folder closes after the 250 ms wait. With a renumber that leaves the folder empty, it closes right away. Disabled `renumberCost` benchmark runs with `PLATINUM_MENU_BENCH=1`.

**Old-code control.** With the committed importer, `firefoxRenumberKeepsOpenMenu` failed (the folder never filled), and the removal case closed after 4 ms instead of waiting.

**Results** (offscreen, Release, synthetic exporter in the same process; logs in `dev/build/global-menu-fix-440/`):
- Latency: the renumbered folder filled in 10.5 ms (3 runs, 10.52–10.56). Target was ≤ 20 ms. The wait-expiry close took 255 ms, and an empty renumbered folder closed in 12 ms.
- Firefox-sized (25 bookmarks, 1,000 renumbers): main thread CPU 0.369 vs 0.765 ms per renumber, heap +31.6 vs +93.2 KiB, model resets 0 vs 1,020, with action and widget counts steady.
- 1,000 items, same order: 4.8–5.0 vs 6.3 ms CPU per renumber.
- Fully reversed lists: 2.4–2.7 vs 1.9 ms (300 items) and 7.1–7.3 vs 6.2–6.4 ms (1,000 items). That's up to 0.9 ms more, because almost nothing matches and the loaded folder is refreshed. **The CPU target is missed only for fully reversed lists.** Firefox kept its order in all 31 logged renumbers.
- Correctness: 0 model resets at every size. Old code: one per renumber.

**Checks.** Release with `-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Werror`: no warnings, CTest 9/9, and `appmenumodel`/`appmenuapplet` passed 20 repeats. ASan/UBSan (`detect_leaks=0`): CTest 9/9 and 4 benchmark configurations with 0 reports. Standalone repo: Release with `-Werror`, CTest 8/8.

**Limits.** No nested KWin or live Firefox run yet, and the QML rebuild saving isn't measured. The bar switching to the desktop menu (plan step 6) wasn't reproduced and still needs checking live. Synthetic exporter only.

## 2026-12-01, Claude Code (Claude Opus 5.5) — #440 step 0: renumbered folder already has its items

With the user's OK, checked the assumption the fix plan depends on. The user opened one never-opened Firefox Bookmarks folder through Platinum Global Menu. A read-only `dbus-monitor` log showed `GetLayout(50693)` failing with the unknown ID error and a root renumber 20 ms after `opened` (revision 4275). The Bookmarks heading kept all 25 item signatures, and the folder stayed at index 20 with the new ID `55664`. A plain `GetLayout(55664, 1)` through `gdbus` (no `opened` or `AboutToShow`) returned 15 items. Six other folders that hadn't been opened returned 0, and folders opened earlier in the session returned 2 and 35. Firefox's revision stayed at 4275, and no further `LayoutUpdated` was logged. Result: after a rekey, `GetLayout(newId)` is enough. The plan's step 0 and steps 4, 5 and the tests are updated. **Limits:** one folder, one Firefox profile. Logs are in the session scratchpad only.

## 2026-12-01, Claude Code (Claude Opus 5.5) — audit the #440 fix plan

Audited `docs/GLOBAL-MENU-FIREFOX-PLAN.md` (working tree, uncommitted) against both 40-second Firefox `dbus-monitor` logs and the current importer and model code. No new finding numbers and no component code changed. The plan was revised in place, and its "Plan audit" section lists the 7 changes.

- **Confirmed:** in all 31 renumbers, the root kept its order, types and labels (8 headings, labels compared as hashes). Every root `LayoutUpdated` followed an `opened` event within 50 ms (17/17 and 12/12). Only 13 of 35 and 9 of 261 `opened` events caused one. The largest submenu reply had 35 items.
- **Corrected:** 3 of 9 submenus seen more than once changed contents, so position matching alone isn't enough there. After an ID error, the next request for the same folder failed again 2 of 3 times with ours and 39 of 65 with KDE's, so sending `opened` again risks a loop. Step 0 now checks with Firefox whether a renumbered folder already has its items.
- **Added from the code:** `refresh()` and `requestMenuUpdate()` drop replies for old IDs, so a rekey has to request a waiting submenu's layout again. `AppMenuModel::updateApplicationActions()` reloads all 8 headings (16 requests) and resets the model on every renumber today. Keeping the same action objects avoids both.
- **Added targets** for correctness, latency, CPU, requests, memory, alignment cost (fast path, 250,000-cell limit, greedy fallback) and stability, plus 9 test cases.

**Checks.** Two Python passes over the local logs and reading `dbusmenuimporter.cpp` and `appmenumodel.cpp`. **Limits:** two 40-second logs from one Firefox profile, and no Firefox calls. Step 0 still needs a read-only `GetLayout` check, with the user's OK.

## 2026-12-01, Claude Code (Claude Opus 5.5) — Firefox Bookmarks and History submenus (#440)

The user saw a problem with submenus in Firefox's Bookmarks and History menus, first noticed after today's update. Dolphin's submenus seem fine. The user plans to record a video. No code changed.

- **#440 (P2, open; cause found in a D-Bus log, see the update below; the original theory was ruled out) — Firefox Bookmarks and History submenus close when opened.** Firefox loads `libdbusmenu-glib.so.4` (found in `/usr/lib/firefox/libxul.so`, Arch package libdbusmenu-glib 18.10.20180917-2). In that library's `menuitem.c` (Debian 18.10.20180917~bzr492+repack1-4), deleting the last child removes `children-display` (line 826), and adding the first child sets it again (lines 745–746, 857–858). If a layout reply arrives while Firefox's Bookmarks or History menu is being refilled, an item can briefly lack `children-display`. `actionNeedsRecreate()` in `third_party/libdbusmenuqt/dbusmenuimporter.cpp`, added for #432 in `2516b97`, then sees a lost submenu. It recreates the action and deletes the old submenu with `deleteLater()`, which would close an open submenu or show a new empty one until it reloads. A truly empty folder would also stop being a submenu. KDE 6.8.3 ignores `children-display` on existing items. It also fits that Dolphin's fixed submenus aren't affected. Not shown yet: whether Firefox's layout replies actually arrive during that gap. **Next:** compare the video with a test exporter that removes and restores `children-display` on an item while its submenu is open. Suggested fix: don't remove an existing submenu just because `children-display` is missing. Still recreate an item that gains a submenu or changes type or toggle type, and keep #432's tests passing.

**Later report from the user.** It can get bad enough that Firefox's whole menu bar disappears and the desktop menu shows instead. Recreating a submenu alone shouldn't do that. Possible causes: Firefox's root menu becomes empty and a newer reply is rejected as stale (#431's revision check), the importer stops receiving Firefox's menu, or a cycle where closing the menu makes Firefox rebuild again. Next, find out whether switching to another window and back, or restarting Firefox, brings the menu back, and log the D-Bus menu traffic while reproducing it.

**Update after logging Firefox's menu messages, 2026-12-01 17:22 (user's consent, read-only `dbus-monitor`, logs kept locally in the session scratchpad).** The suspected cause above is **ruled out**. Every root and submenu reply still included the submenu markers. The cause is that **Firefox renumbers its whole menu.** In 40 seconds of opening Bookmarks and History folders, Firefox sent `LayoutUpdated(rev, 0)` 13 times. Each time, all 8 top-level IDs changed (13632, then 14979, 16900, 18199 and so on), and the jumps of about 1,100 to 6,000 IDs show the whole tree was renumbered, not just the opened folder. Pattern: hovering a folder whose items aren't loaded shows "Loading…" and sends `Event opened` plus `AboutToShow` or `GetLayout` for its ID. Firefox replies `LIBDBUSMENU-GLIB` error "The ID supplied N does not refer to a menu item we have", then sends a root `LayoutUpdated`. The importer replaces every heading, the model resets, and #417's `closeCurrentMenu()` closes the open menu. This is Firefox's behavior, but the earlier 2026-12-01 build added the reset-time close, so it may only have started closing then. KDE's own Global Menu hasn't been compared. Possible fix: when the root is renumbered, reuse existing actions that match by position, type and label, update their IDs, and keep the open popup and its nested submenus. Next, compare KDE's Global Menu with Firefox and check whether Firefox already has a report.

**KDE's Global Menu compared, 2026-12-01 21:50 (at the user's request; panel backed up, then applet 118 temporarily switched to `org.kde.plasma.appmenu` with Plasma restarted).** The user saw the same problem with KDE 6.8.3's own Global Menu. In a 40-second `dbus-monitor` log, Firefox renumbered its root 12 times (17 times in 40 seconds with ours). KDE got 80 "does not refer to a menu item we have" errors, compared with ours getting 10, and sent 261 `opened` and `AboutToShow` calls, compared with ours sending 35 and 139. So the main cause is Firefox renumbering its whole dbusmenu tree, and KDE's applet doesn't handle it either. Matching existing actions after a renumber is still the fix, and it would improve on KDE's behavior. Consider reporting this to Mozilla. The full fix plan is in `docs/GLOBAL-MENU-FIREFOX-PLAN.md`.

**Checks.** Read the library source and confirmed which library Firefox loads, read-only. Nothing was run against Firefox, and the menu wasn't tested.

## 2026-12-01, Claude Code (Claude Opus 5.5) — Global Menu early live check

The user is using the new global menu on the live desktop and says it "seems to be working so far". No new findings.

**Checks (read-only).** At 16:46, plasmashell (started 16:42:33) had loaded the user-scope `platinum.globalmenu.so`, installed at 16:32:01. The binary contains `BatchMenu` and the new `_dbusmenu_icon_data` property, and no longer contains the old hash property, so it includes the #434/#435 and #438 code. A filtered journal search since plasmashell started found no global menu, dbusmenu or crash messages (the known plugin `Id` warning was excluded). It also didn't find the service file text from #437. `coredumpctl` listed no plasmashell crashes today.

**Limits.** Plasmashell had been running for about 4 minutes. This was general use, and the user didn't report on specific findings, apps or menus taller than the screen. Keep watching during normal use.

## 2026-12-01, Claude Code (Claude Opus 5.5) — verify Codex's global-menu fixes #438–#439

**#438 and #439 verified. No new findings.** Reviewed Codex's working-tree changes against the snapshot from the previous verification and rebuilt them in a fresh copy. No component code changed. #436 was later accepted for now by the user on 2026-12-01 ("its fine, for now").

- **#438 verified.** The importer stores both icon sources and chooses the icon after a full layout refresh, or after both the updated and removed lists of `ItemsPropertiesUpdated`. In the earlier probe, the PNG now appears after the icon name is dropped. Codex's new tests, run on Gemini's importer, failed for `layout-name`, `properties-name` and `properties-title-name`; both data-removal controls passed. All five pass with the fix. With `QT_QPA_PLATFORMTHEME=kde`, `QIcon::fromTheme()` found `edit-cut` and returned a null icon for a made-up name, which the PNG fallback depends on. Each item now keeps its PNG bytes instead of a hash. The extra memory wasn't measured with real icon data.
- **#439 verified.** A timeout now does nothing, a missing unit runs `plasmashell --replace`, and a found unit is restarted through systemd. With Gemini's `desktopfallback.cpp`, the new timeout case failed because the fake `plasmashell --replace` ran. All three cases pass with the fix. After a timeout the user gets no message and has to try again.

**Checks.** Fresh Release with `-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Werror`: no warnings, CTest **9/9**. `appmenumodel_test` and `desktopfallback_test` each passed 10 runs in a row. ASan/UBSan (`detect_leaks=0`): CTest **9/9**, and 8 probe modes finished with 0 reports. The #432–#435 probes still pass: median heading switch 0.31 / 0.29 / 0.78 ms for 10 / 30 / 100 items, and 6.2–6.7 ms with paint for the first search letter. Heap growth per 100 focus switches after warm-up was +19.5, +15.6 and −4.5 KiB. `git diff --check` was clean. Evidence: `dev/build/global-menu-verify-438.4hG8dE/` (`ctest.log`, `neg.log`, `release.log`, `asan.log`; `neg/` combines the new tests with Gemini's two source files). The KDE icon check can be rerun with `QT_QPA_PLATFORMTHEME=kde` and `probe.sh kdeicon`.

**Limits.** Offscreen Qt, a private bus, synthetic exporters and fake restart programs. No nested KWin, live desktop or leak-checker run. Menus taller than the screen weren't tested. Live desktop review is pending.

## 2026-12-01, Codex (GPT-6) — fix Global Menu findings #438–#439

Both findings are fixed and verified in the working tree over `5fc06d0`.

- **#438 (P3, fixed and verified).** The importer keeps the current icon name and PNG data. It selects the icon after applying a full layout or both halves of `ItemsPropertiesUpdated`. A resolvable theme name takes precedence, with the PNG available when the name is removed or unavailable. KDE title widgets receive the same icon updates. The D-Bus fixture loaded Breeze's `edit-cut` and compared rendered pixels after removing each source separately. Before the fix, both normal-action name removals and the title name removal failed the pixel comparison. Both data-removal controls passed. All five cases passed with the fix.
- **#439 (P3, fixed and verified).** Restart Plasma Shell stops when the systemd query times out. A missing unit starts `plasmashell --replace` and a found unit starts `systemctl --user restart plasma-plasmashell.service`. The test went through the restart confirmation and checked the arguments logged by fake programs on an isolated `PATH`. The pre-fix timeout case invoked the fake `plasmashell --replace`. All three cases passed with the fix.

Release with `-Werror` passed all nine CTest targets without compiler warnings. ASan/UBSan passed all nine with no reports and leak detection disabled. Tracked theme metadata, color scheme and SVG files parsed cleanly. `git diff --check` passed. Evidence is in `dev/build/global-menu-fix-438.D741Wq/`, including the baseline and suite logs. Tests used offscreen Qt, a private D-Bus for the synthetic exporter and fake restart programs. Live desktop review is pending.

## 2026-12-01, Claude Code (Claude Opus 5.5) — verify Gemini's global-menu fixes #432–#435 and #437 (#438–#439)

Reviewed Gemini Carbon's working-tree changes over `5fc06d0` and rebuilt them in a fresh copy. No component code changed. The reported cases of #432–#435 and #437 are fixed. Two P3 findings are open, #438 and #439. #436 still needs the user's decision.

- **#432 verified for the reported case.** The reused item now resets `enabled`, its shortcut and its icon name. Submenu and separator changes work both ways. Changing a heading's type while its popup was open closed the popup, and another heading then opened normally. #438 covers one icon case that still fails.
- **#433 verified, with a correction to the audit's evidence.** The audit's "Cut" item was disabled, and Search skips disabled items, so that 0-match result proved nothing. "Paste" was valid. With "Cut" enabled, `5fc06d0` found 0 matches for "Cut" and 0 for "Paste". The fix found 1 for each, and the "Plain" control found 1 in both.
- **#434 verified.** With 120, 320 and 640 matches, 50 are shown. Typing "c" took 4.2, 3.7 and 3.9 ms (6.8, 7.7 and 6.3 ms with paint), and the later steps took 0.1 ms or less. By code reading, the unchanged check compares the same actions in the same order, and Enter still runs the first usable match. Nothing tells the user when results are cut off at 50.
- **#435 verified offscreen.** Platinum median / p95 per `trigger()`: 10 items 0.29 / 0.39 ms, 30 items 0.29 / 0.45 ms, 100 items 0.79 / 1.05 ms. The popup isn't hidden during the swap. Gemini's nested Wayland checks were not rerun.
- **#437 verified by code reading and its new test.** Startup skips `systemctl` when `plasmashell` is in `PATH`. Otherwise its output is discarded and the wait is limited. #439 covers a side effect in `restartShell()`.
- **#438 (P3, open) — An item can lose its icon when only its icon name is removed.** In the probe, an item had `icon-name` and valid PNG `icon-data`, and a refresh kept the same data but omitted the name. `updateActionIconByData()` (`dbusmenuimporter.cpp`) returns early because the hash is unchanged, so the PNG is never shown. The icon was empty in both `5fc06d0` and the fix. The PNG decoded in a control. The theme icon wasn't available offscreen. By code reading, if it had been, the fix would keep showing the old named icon, because `updateActionIconByName()` no longer clears it when a data hash is set. Fix: work out the icon from the current name and data together after applying updates, and test a name that resolves to a theme icon.
- **#439 (P3, open, introduced by the #437 fix, code reading only) — A slow `systemctl` can make Restart Plasma Shell bypass systemd.** `hasUserSystemdUnit()` returns false both when the unit is missing and when the check exceeds 500 ms. On a timeout, `restartShell()` starts `plasmashell --replace` outside the service. The old code waited. The new test covers the startup check, not this path. Fix: treat a timeout separately from a missing unit, and don't use `--replace` after a timeout.

**Checks.** Fresh Release with `-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Werror`: CTest **9/9**, no warnings. ASan/UBSan (`detect_leaks=0`): CTest **9/9**, and 8 probe modes (`remove`, `reuse`, `mnemonic`, `icons`, `openkind`, `search`, `popup`, `mem`) finished with 0 reports. Heap growth per 100 focus switches after warm-up: +30.1, +0.3 and −6.4 KiB. Per 300 open/close cycles it stayed between −9.7 and +3.3 KiB. `git diff --check` was clean. Evidence: `dev/build/global-menu-verify-432.cSr9BZ/` (`release.log`, `compare.log`, `asan.log`, `all.sh`; `base/` is `5fc06d0`). `release.log` predates the "Cut" correction; use `compare.log` for #433 and #438.

**Limits.** Offscreen Qt, a private bus and synthetic exporters. No nested KWin, live desktop, leak-checker, compact-view or multi-monitor run. Menus taller than the screen weren't tested; switching now uses `resize(sizeHint())` instead of `adjustSize()`. Gemini's old-code test failures were not rerun. Live desktop review is pending.

## 2026-12-01, Antigravity (Gemini 4 Carbon) — fix Platinum Global Menu findings #432–#435 and #437

Fixed **#432**, **#433**, **#434**, **#435**, and **#437** in `plasma/globalmenu/` (`third_party/libdbusmenuqt/dbusmenuimporter.cpp`, `src/batchmenu.h`, `src/appmenumodel.cpp`, `src/appmenuapplet.cpp`, `src/desktopfallback.cpp`, `tests/appmenumodeltest.cpp`, `tests/appmenuapplettest.cpp`, `tests/desktopfallbacktest.cpp`) in the working tree over `5fc06d0`. **#436** remains open awaiting the user's decision.

- **#432 fixed.** `DBusMenuImporterPrivate` (`dbusmenuimporter.cpp:132–190, 295–345, 544–601`) now recreates an existing `QAction` (retiring any previously owned submenu and its descendants first) whenever `type` (`separator`), `children-display` (`submenu`), `toggle-type` (checkable / radio `QActionGroup`), or `x-kde-title` changes, and `syncActionFromLayout()` resets omitted mutable properties (`label`, `enabled`, `toggle-state`, `icon-name`, `icon-data`, `visible`, `shortcut`) to their dbusmenu defaults before applying present keys (including unchecking radio items and keeping `icon-name` and `icon-data` from clobbering each other). Outdated action cleanup also removes superseded `QAction` instances when an ID is recreated in place without dropping a 1-item menu's action count to zero.
- **#433 fixed.** `stripMnemonics()` (`src/appmenumodel.cpp:36–55`) strips single `&` accelerator markers while preserving `&&` as literal `&` before matching in `AppMenuModel::insertSearchActionsIntoMenu()`.
- **#434 fixed.** `AppMenuModel::insertSearchActionsIntoMenu()` and `removeSearchActionsFromMenu()` (`src/appmenumodel.cpp:237–305`) cap displayed search matches at `50` (`kMaxSearchResults`), return immediately when the matched `QAction` list is unchanged, and wrap `QMenu` action removals/insertions in `BatchMenu` (`src/batchmenu.h`) so `m_searchMenu` / `m_popupMenu` recalculates `QMenu::sizeHint()` and resizes once per batch instead of `O(N^2)` per action.
  - **Before (`dev/build/global-menu-audit-432.xmeA3Z/before-timings.log`, `style=platinum`, `"c"` / `"co"` / `"com"` / `""`):** `N=15` (`120` matches) `53.2 / 81.3 / 75.4 / 36.8 ms` (`56.0 / 83.1 / 77.1 / 37.0 ms` with paint); `N=40` (`320` matches) `240.5 / 441.8 / 442.9 / 216.6 ms` (`246.0 / 446.6 / 447.6 / 216.9 ms` with paint); `N=80` (`640` matches) `869.7 / 1707.5 / 1707.8 / 839.9 ms` (`880.5 / 1717.0 / 1717.3 / 840.3 ms` with paint).
  - **After (`dev/build/global-menu-audit-432.xmeA3Z/after-timings.log`, `style=platinum`, `50` shown):** `N=15` `4.6 / 0.0 / 0.0 / 0.1 ms` (`7.2 / 0.1 / 0.0 / 0.1 ms` with paint); `N=40` `3.2 / 0.0 / 0.0 / 0.1 ms` (`5.9 / 0.1 / 0.0 / 0.1 ms` with paint); `N=80` `4.5 / 0.0 / 0.0 / 0.1 ms` (`6.9 / 0.1 / 0.0 / 0.1 ms` with paint).
- **#435 fixed.** `AppMenuApplet` (`src/appmenuapplet.cpp:184–223, 281–354`) uses `BatchMenu` (`src/batchmenu.h`, overriding `QMenu::sizeHint()` to return `size()` while batching) so `restoreSourceMenu()` and `trigger()` swap actions on the mapped `m_popupMenu` without unmapping or dropping its Wayland `xdg_popup` grab and without running quadratic per-action `updateActionRects()`/`resize()`, then resizes once via `resize(sizeHint())` (avoiding `QWidget::adjustSize()`'s 2/3-screen clamp on tall menus) and calls `update()`.
  - **Before (`before-timings.log`):** Platinum `N=10` median `1.66 ms` / p95 `1.89 ms` (max `3.78 ms`), `N=30` `13.88 / 15.25 ms` (max `17.84 ms`), `N=100` `61.18 / 62.16 ms` (max `81.82 ms`); Fusion `N=30` `13.49 / 13.88 ms` (max `19.58 ms`).
  - **After (`after-timings.log`):** Platinum `N=10` median `0.29 ms` / p95 `0.50 ms` (max `0.87 ms`), `N=30` `0.27 / 0.33 ms` (max `1.71 ms`), `N=100` `0.82 / 1.03 ms` (max `4.28 ms`); Fusion `N=30` `0.26 / 0.28 ms` (max `1.56 ms`).
- **#437 fixed.** `DefaultDesktopFallbackActionRunner::restartShellAvailable()` (`src/desktopfallback.cpp:141–148`) checks `programAvailable("plasmashell")` first (avoiding any subprocess spawn at startup when `plasmashell` is in `PATH`), and `hasUserSystemdUnit()` (`src/desktopfallback.cpp:92–108`, used by both `restartShellAvailable()` and `restartShell()`) redirects `stdin`/`stdout`/`stderr` to `QProcess::nullDevice()` and bounds `waitForFinished(500)` with `kill()`.

**Checks.** Negative control before production edits failed `appmenumodel_test` on both new `#432` and `#433` test cases (`refreshed.at(0)->isEnabled()` FALSE at `appmenumodeltest.cpp:685` and `m_currentSearchActions.size() == 0` vs `1` at `appmenumodeltest.cpp:800`). Patched Release build with `-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Werror`: **0 warnings**, CTest **9/9** (`2.85 s`), and 20× repeat on `appmenumodel_test` and `appmenuapplet_test`: **40/40** (`43.05 s`). Patched ASan/UBSan Debug build (`detect_leaks=0`, `halt_on_error=1`): **0 warnings**, CTest **9/9** (`3.01 s`), plus `dev/build/global-menu-audit-432.xmeA3Z/asan` CTest **9/9** (`2.93 s`) and all 6 ASan/UBSan probes (`remove`, `reuse`, `mnemonic`, `search`, `popup`, `mem`) with **0 reports**. Nested `kwin_wayland --virtual` checks (`dev/build/globalmenu-fix-432/`): (1) dual-output (`--output-count 2`, `1280×800`) Wayland grab probe verified real `fakeinput` click grab, `30 -> 100 -> 5` item heading switches (`0.32 ms` median / `1.63 ms` p95 over 40 Wayland switches, paired `opened`/`closed` events `#423`), empty-heading dismissal (`#416`, `#424`), 3× click reopen (`#415`), intermediate empty `LayoutUpdated` survival (`#430`), and right-edge lazy popup clamping flush at `(918, 0, 362×37)` on Screen 0 (`0..1280`) and `(2198, 0, 362×37)` on Screen 1 (`1280..2560`) (`#428`); (2) live `plasmashell` + `dolphin` + background window + `fakeinput` verified `Edit` survival across background window exit (`#426`), `Edit -> View -> Tools -> Edit` Wayland hover switching (`#435`, `#423`), `Search` typing `cut` matching `Cu&t...` (`#433`, `#434`), and Kicker reset (`#417`). `dev/check-plasma.sh` passed **19/19** (`0` px diff), and `plasma/build-global-menu.sh` + `ldd -r` + `plasmawindowed --smoke-test platinum.globalmenu` passed cleanly. `git diff --check` clean.

**Limits.** Uncommitted in the working tree; `#436` awaits user decision; not installed on the live desktop (`./install.sh`, `plasmashell` restart, and live desktop review pending).

## 2026-12-01, Claude Code (Claude Opus 5.5) — audit Platinum Global Menu (#432–#437)

Audited `plasma/globalmenu/` at `5fc06d0` for correctness, stability, latency, CPU and memory. No component code changed. 3 P2 and 3 P3 are open. #436 needs a user decision. Line numbers are from `5fc06d0`.

- **#432 (P2, open) — A refreshed item with the same ID keeps old properties.** dbusmenu layouts may omit properties at their default values. `slotGetLayoutFinished()` (`third_party/libdbusmenuqt/dbusmenuimporter.cpp:474–487`) updates only the properties present and always skips `type`, `toggle-type` and `children-display`. The probe changed a disabled "Cut" with Ctrl+S and an icon to a plain "Open" with the same ID. "Open" stayed disabled and kept Ctrl+S and the icon name. An item that gained a submenu didn't get one, and changes to and from a separator were ignored. This needs an exporter that reuses IDs and omits defaults. The probe used a synthetic exporter and no real app was confirmed to trigger it. Fix: reset omitted properties to their defaults on refresh, and recreate the action when its type, toggle type or submenu status changes.
- **#433 (P2, open) — Search misses words with a mnemonic inside them.** `insertSearchActionsIntoMenu()` (`src/appmenumodel.cpp:235`) searches the raw label. "Cut" found 0 matches for `Cu&t` (**correction:** that item was disabled, so this result was not valid evidence; see the verification entry above), "Paste" found 0 for `P&aste`, and the control "Plain" found 1. Fix: remove mnemonic markers before matching, keeping literal `&&` as `&`.
- **#434 (P2, open) — Search blocks plasmashell when there are many matches.** `removeSearchActionsFromMenu()` and `insertSearchActionsIntoMenu()` (`src/appmenumodel.cpp:210–240`) change the visible popup one action at a time, even when the matches stay the same. Time inside `setText()` with the Platinum style, for "c" / "co" / "com" / clear: 120 matches 53 / 82 / 76 / 37 ms; 320 matches 243 / 442 / 442 / 217 ms; 640 matches 888 / 1729 / 1728 / 845 ms. Suggested fix: do nothing when the matches are unchanged, and cap the number shown. Not prototyped.
- **#435 (P3, open) — Switching between open headings is slow for long menus.** `restoreSourceMenu()` and `trigger()` (`src/appmenuapplet.cpp:194–200, 297–301`) also move actions one at a time through the visible popup. Median / p95 per `trigger()` with Platinum: 10 items 1.65 / 2.13 ms, 30 items 14.01 / 15.07 ms, 100 items 60.46 / 60.88 ms. A 120 Hz frame is 8.3 ms. Fusion at 30 items took 13.55 ms, so Platinum isn't the main cost. Control with a bare `QMenu` (adding only): 100 actions took 0.02 ms hidden and 29.98 ms visible; 320 took 0.09 and 209.06 ms. Any fix must keep the popup grab and the #418, #423, #424 and #428 behaviour. No fix was prototyped.
- **#436 (P3, accepted for now by the user on 2026-12-01 ("its fine, for now")) — Every switch to another app's menu shows the fallback first.** `updateApplicationMenu()` (`src/appmenumodel.cpp:425–444`) shows the fallback before requesting the new menu, as `docs/GLOBAL-MENU-FALLBACK.md` describes. Each switch resets the bar twice. With replies delayed by 0 / 20 / 100 ms, the model switched to the fallback at 3.6 / 3.7 / 4.2 ms and to the app menu at 5.4 / 24.3 / 105.3 ms. Option: wait briefly before showing the fallback. Commands from the old app must not stay clickable during that wait. Visible flicker wasn't checked on screen.
- **#437 (P3, open) — Startup waits on `systemctl` with no timeout and logs its output.** The `DesktopFallback` constructor calls `restartShellAvailable()` (`src/desktopfallback.cpp`), which runs `systemctl --user cat plasma-plasmashell.service` with `QProcess::execute()`. That blocks plasmashell until it exits and forwards the output. The live journal has the unit text under the `plasmashell` tag at 14:17:02. The command took about 10 ms or less, so the risk is a stalled user manager. Fix: discard the output and use a bounded or asynchronous check. `restartShell()` makes the same call.

**No problem found.** A default `QDBusArgument` and a removed `shortcut` property don't hang the decoder. After warm-up, heap growth per 100 focus switches was +26.3, +1.1 and −6.7 KiB, with a steady 18 QMenus. Growth per 300 open/close cycles stayed between −3.9 and +3.8 KiB. With 8 menus of 30 items, a focus switch fully loaded in a median 2.6 ms back to back (0.21 ms synchronous) and 10.2 ms after 150 ms idle (3.2 ms synchronous). Each made 9 `GetLayout` and 9 `AboutToShow` calls, all asynchronous. `xdg-mime` took about 10 ms or less. The whole live plasmashell used 3 CPU ticks in 30 s (about 0.1% of one core) and 262 MB anonymous RSS. The applet's share of that memory wasn't isolated.

**Checks.** Release with `-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Werror`: 0 warnings, CTest **9/9**. ASan/UBSan (`detect_leaks=0`): CTest **9/9**, and the `remove`, `reuse`, `mnemonic`, `search`, `popup` and `mem` probes finished with 0 reports. Evidence: `dev/build/global-menu-audit-432.xmeA3Z/` (`src/tests/probe.cpp`, `probe.sh <mode>`). The copy exposes `closeCurrentMenu()` for the probe. Its production sources are otherwise unchanged. Timing output is recorded here, not in log files.

**Limits.** The probes used offscreen Qt, a private bus and synthetic exporters in the same process, so Wayland popup and repaint costs may differ. QML rebuild time, real app menu sizes and input-to-screen latency weren't measured. The live session was only read, not operated. No comparison with stock KDE, nested KWin run, multi-monitor, compact-view or leak-checker run was done. Live desktop review is pending.

## 2026-12-01, Codex (GPT-6.2 Sol) — verify Gemini's global-menu fix #431

**#431 verified.** Reviewed Gemini Neon’s working-tree changes over `ccb167f`. The importer compares revisions per parent menu, uses request sequence to break ties and forgets revision state when the parent action is retired. Its stale-reply path can finish the matching loading request while preserving the newer menu contents.

Fresh Release with warnings treated as errors and ASan/UBSan with leak detection disabled each passed 9/9 in an offscreen private D-Bus session. The Release model test passed 10 consecutive runs. Bypassing only the stale check in a scratch copy reproduced the original failure at the action count assertion (0 versus 2). An additional fixture passed revision rollover from `0xffffffff` to `0`, including rejection of the late pre-rollover reply, and accepted a fresh revision history when a removed heading ID was reused.

No new findings in the audited paths. Evidence is under `dev/build/global-menu-audit-431.jsx5tI/`. The audit updated the handoff documents. Live desktop review is pending.

## 2026-12-01, Antigravity (Gemini 4 Neon) — fix global-menu finding #431

Fixed **#431** in `plasma/globalmenu/third_party/libdbusmenuqt/dbusmenuimporter.{h,cpp}` and `plasma/globalmenu/tests/appmenumodeltest.cpp` in the working tree over `ccb167f`. All Platinum Global Menu findings (`#415`–`#431`, with `#419` passive hover accepted per user decision) are now resolved and verified.

- **#431 fixed.** `DBusMenuImporterPrivate` (`dbusmenuimporter.cpp:79–116, 406–446`) now tracks the last applied `{revision, requestSequence}` per `parentId` (`m_appliedLayouts`, cleared in `forgetAction()` when a heading is retired) and assigns a monotonic `quint64` sequence to each `refresh()` call. In `slotGetLayoutFinished()`, replies with a wrap-safe older `quint32` revision (`static_cast<quint32>(applied - incoming) < 0x80000000u`) or an equal revision from an older request sequence (`sequence < applied.sequence`, covering constant-revision exporters) are rejected without modifying the menu or emitting `menuUpdated`. When rejecting a stale reply, `d->finishLoading(parentId, menu, loading)` still runs so an active loading request whose reply arrives late after a newer empty layout cleanly dismisses `"Loading…"` instead of sticking, while remaining a no-op if a newer populated reply already cleared `m_loadingActions`.
- **Regression tests.** `tests/appmenumodeltest.cpp` now tests all three `#431` paths over the dedicated D-Bus connection: (1) held empty rev 3 released after populated rev 4 preserves both commands and keeps `currentIndex == 0`; (2) held stale loading rev 5 released after newer empty rev 6 finishes the loading request and hides `"Loading…"` (`currentIndex == -1`); (3) held empty constant-revision rev 6 released after newer populated rev 6 preserves both commands.

**Checks.** Two negative controls in scratch copies failed as expected: disabling `isStaleLayout()` failed at `popup->actions().size() == 0` (expected `2`), and skipping `finishLoading()` in the stale branch failed at `applet.currentIndex() == 0` (expected `-1`). Patched Release build with `-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Werror`: **0 warnings**, CTest **9/9** (`2.04 s`), and `ctest --repeat until-fail:20` on `appmenumodel_test` and `appmenuapplet_test`: **40/40 runs passed** (`38.38 s`). Patched ASan/UBSan Debug build (`detect_leaks=0`, `halt_on_error=1`): CTest **9/9** (`2.16 s`). `git diff --check` clean.

**Limits.** Uncommitted in the working tree; not yet installed on the live desktop (waits on `./install.sh`, restarting `plasmashell`, live desktop review, and committing when ready).

## 2026-12-01, Codex (GPT-6.2 Sol) — verify Gemini's committed global-menu fix #430

**#430 verified in `3dd4b09`.** The intermediate empty layout keeps the popup open while AboutToShow is pending. Both population paths pass over a private D-Bus bus with separate connections. A scratch build reverting only the change in `processPendingLayoutUpdates()` failed at the visibility assertion. Release with warnings treated as errors and ASan/UBSan with leak checking disabled each passed 9/9. The Release model test passed 10 consecutive runs.

**#431 (P3, open) — An out-of-order GetLayout reply can erase a populated popup.** In `plasma/globalmenu/third_party/libdbusmenuqt/dbusmenuimporter.cpp:404`, the importer consumes the layout without checking the reply revision. The scratch exporter held an empty revision 3 reply, returned revision 4 with two commands, then released revision 3. The popup remained visible at index 0 with zero actions. The same ordering failed with Gemini's #430 change reverted, so this race predates that fix. Track the last applied revision for the affected menu and reject older replies while preserving completion of the active loading request.

**Evidence and scope.** Offscreen Qt and a private D-Bus bus. Logs and fixture variants are under `dev/build/global-menu-audit-430.QHhcLv/`. This audit updated the handoff documents. Live desktop review remains pending.

## 2026-12-01, Antigravity (Gemini 4 Carbon) — fix global-menu finding #430

Fixed **#430** in `plasma/globalmenu/third_party/libdbusmenuqt/dbusmenuimporter.cpp` and `plasma/globalmenu/tests/appmenumodeltest.cpp` over `c61ef5e`. All Platinum Global Menu findings (`#415`–`#430`, with `#419` passive hover accepted per user decision) are now resolved and verified in the working tree.

- **#430 fixed.** `DBusMenuImporter::processPendingLayoutUpdates()` (`dbusmenuimporter.cpp:326`) now calls `d->refresh(id)` (`loading = nullptr`) instead of passing `d->m_loadingActions.value(id)`. Populated `LayoutUpdated` replies still clear `"Loading…"` immediately via `slotGetLayoutFinished()` (`dbusmenuimporter.cpp:484`), while intermediate empty `LayoutUpdated` signals arriving before `AboutToShow` finishes leave `"Loading…"` and the popup open until `AboutToShow`'s own refresh completes.
- **Test fixture local-loopback bypass also fixed.** In `tests/appmenumodeltest.cpp`, `FakeMenuObject` was previously registered on `QDBusConnection::sessionBus()` (the same connection `DBusMenuImporter` uses), causing Qt's same-connection `localMessage` optimization in `QDBusMessage::createReply()` to populate `localReply` and deliver `delayFileLayout` / `holdFileAboutToShow` replies synchronously despite `setDelayedReply(true)`. Registering `FakeMenuObject` on a dedicated `QDBusConnection::connectToBus(QDBusConnection::SessionBus, "FakeMenuExporter")` routes test traffic through `dbus-daemon` with true delayed replies, covering both `#430` paths (intermediate empty `LayoutUpdated` followed by populated `LayoutUpdated`, and intermediate empty `LayoutUpdated` followed by `AboutToShow(needUpdate = true)`).

**Checks.** Negative control (reverting `dbusmenuimporter.cpp:326` in a scratch copy) failed `appmenumodel_test` at the `#430` assertion (`popup && popup->isVisible()` FALSE) over the dedicated D-Bus connection. Patched Release build with `-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Werror`: **0 warnings**, CTest **9/9** (`1.48 s`), and `ctest --repeat until-fail:20` on `appmenumodel_test` and `appmenuapplet_test`: **40/40 runs passed** (`27.17 s`). Patched ASan/UBSan Debug build (`detect_leaks=0`, `halt_on_error=1`): CTest **9/9** (`1.63 s`). `dev/check-plasma.sh`: **19/19** (`0` px diff). `git diff --check` clean.

**Limits.** Uncommitted in the working tree; not yet installed on the live desktop (waits on `./install.sh`, restarting `plasmashell`, and live desktop review).

## 2026-12-01, Antigravity (Gemini 4 Neon) — audit Codex's global-menu fixes #426–#429 (#430)

Audited Codex's uncommitted fixes for `#426`–`#429` in `plasma/globalmenu/` over `c61ef5e`. No applet or theme source code was modified. All four original findings (`#426`–`#429`) are verified fixed on their stated cases (including single- and dual-output nested KWin Wayland right-edge resizing). One new P3 regression (`#430`) was introduced by `#428`'s `processPendingLayoutUpdates()` change.

- **#426 verified.** `AppMenuModel::updateApplicationMenu()` (`plasma/globalmenu/src/appmenumodel.cpp:418–423`) skips redundant `m_importer->updateMenu()` calls for an already-loaded active `(serviceName, menuObjectPath)` while preserving retries during desktop fallback (`usingDesktopFallback()`), and `updateApplicationActions()` (`appmenumodel.cpp:395–403`) avoids `beginResetModel()` when the ordered top-level `QAction` list is unchanged. Verified in offscreen probe (`curIdx = 1`, `popupVis = true`, `0` resets after 10 same-app updates) and in nested KWin Wayland (`1280×800`, `plasmashell` + `dolphin` + `dev/kwin-window.qml`): Dolphin's open `Edit` popup (`menu_lav=(69, 104)`, `popup=(70, 361)`) stayed open when the unfocused background window exited and switched cleanly to `View` (`menu_lav=(105, 146)`, `popup=(106, 455)`) on hover.
- **#427 verified.** `AppMenuModel::updateApplicationActions()` (`appmenumodel.cpp:405–412`) connects top-level `QAction::changed` to the member slot `applicationActionChanged()` with `Qt::UniqueConnection` and prefetches `action->menu()` only when that connection is newly created. Offscreen probe across 10 same-app updates plus dynamic heading add/remove cycles confirmed `dataChanged` fired **1** time for a single label edit and **0** extra `AboutToShow(File)` requests were sent.
- **#428 verified (screen-edge clamping and populated early `LayoutUpdated`; see #430 for empty early `LayoutUpdated`).** `boundedMenuPosition()` (`plasma/globalmenu/src/appmenuapplet.cpp:28–33`) uses `std::max(0, ...)` (avoiding `qBound` min/max inversion on oversized menus), clamps against `screen->availableGeometry()` in `trigger()` (`appmenuapplet.cpp:318, 329`), and re-clamps visible popups on `QEvent::Resize` in `eventFilter()` (`appmenuapplet.cpp:369–378`). Verified in real nested KWin Wayland (`--virtual`, `1280×800`) on both primary and secondary outputs (`--output-count 2`): a right-edge lazy `"Loading…"` popup (`100×20`) opened at `QRect(1180, 0, 100, 20)` on Screen 0 (`0..1280`) and `QRect(2460, 0, 100, 20)` on Screen 1 (`1280..2560`), then resized on async population (`337×37`) to `QRect(943, 0, 337, 37)` and `QRect(2223, 0, 337, 37)` respectively — flush inside each screen's right edge.
- **#429 verified.** `AppMenuApplet::trigger()` (`appmenuapplet.cpp:272–274, 285–287`) ignores re-entrant self-triggers during `aboutToShow` and returns without closing when another trigger took over `m_sourceMenu`. Offscreen probe verified a 2-deep re-entrant chain (`M0 -> M1 -> M2` kept `currentIndex = 2`, `popupVis = true`, paired `aboutToHide` counts `1` each on `M0`/`M1`), self-deletion inside `aboutToShow` (`currentIndex = -1`, ASan clean), and `modelReset` inside `aboutToShow` (`currentIndex = -1`).
- **#430 (P3, open) — An empty `LayoutUpdated` arriving while `AboutToShow` is still pending prematurely dismisses a lazy menu's `"Loading…"` popup.** In `DBusMenuImporter::processPendingLayoutUpdates()` (`plasma/globalmenu/third_party/libdbusmenuqt/dbusmenuimporter.cpp:326`), `#428` changed `d->refresh(id)` to `d->refresh(id, d->m_loadingActions.value(id))`. Because `slotGetLayoutFinished()` (`dbusmenuimporter.cpp:484`) already clears `d->m_loadingActions.value(parentId)` whenever `rootItem.children` is non-empty, passing the loading action from `processPendingLayoutUpdates()` only changes the empty-reply branch (`rootItem.children.isEmpty() ? loading : ...`): if a queued or early `LayoutUpdated(id)` runs while `AboutToShow(id)` is still pending and returns an empty layout (for example, a pending `LayoutUpdated` from just before the click, or an exporter that clears a dynamic submenu before rebuilding it inside `AboutToShow`), `d->finishLoading()` deletes `"Loading…"` and calls `menu->hide()`, consuming the user's click before `AboutToShow` replies. Reproduced in an offscreen D-Bus probe: opening `_Lazy` with `AboutToShow(3)` held (`curIdx = 2`, `popupVis = true`, `actions = 1`) and emitting an early `LayoutUpdated(3)` before `_Lazy` populated immediately dropped `curIdx` to `-1`, `popupVis` to `false`, and `actions` to `0`; releasing `AboutToShow(3)` with `needRefresh = true` and populated items left the popup hidden (`curIdx = -1`, `popupVis = false`). Fix: restore `dbusmenuimporter.cpp:326` to `d->refresh(id);` (`loading = nullptr`) so populated `LayoutUpdated` replies still clear `"Loading…"` immediately via line 484 while empty intermediate `LayoutUpdated` signals leave `"Loading…"` open until `AboutToShow`'s own refresh finishes, and add a regression case in `tests/appmenumodeltest.cpp`.

**Checks.** Isolated Release build with `-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Werror`: **0 warnings**, CTest **9/9** (`1.16 s`). Isolated ASan/UBSan Debug build (`detect_leaks=0`, `halt_on_error=1`): CTest **9/9** (`1.30 s`). `ctest --repeat until-fail:20` on `appmenumodel_test` and `appmenuapplet_test` (Release): **40/40 runs passed** (`19.44 s`). Custom offscreen D-Bus/applet probe verified `#426`–`#429` edge cases and reproduced `#430`. Nested `kwin_wayland --virtual` (`1280×800`) + `plasmashell` + `dolphin` + `fakeinput` verified `#426` background-window exit + hover switch, and single- and dual-output (`--output-count 2`) nested KWin Wayland probes verified `#428` right-edge lazy popup resizing. Pre- and post-test `sha256sum` across all 33 modified/untracked repository files matched (`OK`) before updating logs. `git diff --check` clean.

**Limits.** Audit only; no source files under `plasma/` were edited and nothing was installed on the live desktop. Full `dev/test-install.sh`, `dev/test-install-live.sh`, X11, and 2× display scaling were not rerun in this pass.

## 2026-12-01, Codex (GPT-6) — fix global-menu findings #426–#429

All four findings are fixed in the working tree over `c61ef5e`.

- **#426.** Task updates for the already-loaded service and path preserve the open menu. An exporter root refresh resets the model only when the ordered heading actions change. Fallback retains its retry path. In nested KWin and plasmashell, Dolphin's Edit menu stayed open when an unfocused background window exited. The D-Bus trace showed Edit closing only when the pointer moved to View, which then opened.
- **#427.** Each top-level action gets a unique change connection and an initial submenu prefetch. The D-Bus regression delivers ten same-app notifications and three root layout updates that rename a heading. The open popup survives, the exporter receives no extra AboutToShow requests, and changing the File label emits one dataChanged.
- **#428.** A visible full-view popup is repositioned when its contents resize past the panel screen's available geometry. A populated layout clears the loading row even if AboutToShow is still outstanding. The fixture holds that reply, pushes wider and taller contents, and checks that both commands are present and the popup fits at the lower-right screen edge. The geometry assertion runs offscreen.
- **#429.** An in-progress heading ignores a redundant open on itself. If its aboutToShow handler opens another heading, that nested call keeps the popup. The regression verifies the selected index, visible actions, close and restoration.

**Verification.** Release with warnings treated as errors and ASan/UBSan with leak detection disabled passed all nine CTest targets each. Both focused targets passed twenty consecutive Release runs each. The nested Dolphin check used real Wayland pointer input, a private D-Bus session and a temporary home. Logs, screenshots and event traces are under `dev/build/global-menu-fix-426/`. Live desktop review, X11 and a physical multi-monitor edge check remain pending. No installer changes were required.

## 2026-12-01, Antigravity (Gemini 4 Carbon) — audit Codex's global-menu fixes #420–#425 (#426–#429)

Audited Codex's uncommitted fixes for `#420`–`#425` in `plasma/globalmenu/` and `docs/GLOBAL-MENU-AUDIT.md` over `c61ef5e`. No applet or theme source code was modified. All six original findings (`#420`–`#425`) are verified fixed on their stated cases. Four new open findings (`#426`–`#429`: 1 P2, 3 P3) were reproduced during testing.

- **#420 and #421 verified.** `DBusMenuImporterPrivate::m_ownedSubmenus` (`plasma/globalmenu/third_party/libdbusmenuqt/dbusmenuimporter.cpp:79, 414, 436, 471–477`) separates importer-owned submenu lifetime from `AppMenuApplet::m_popupMenu`, keeps imported children parented to `owner` while presented in the shared popup, and recursively forgets/retires descendants when a heading is removed. `AppMenuModel::flatActionList()` (`plasma/globalmenu/src/appmenumodel.cpp:320–336`) traverses only the live `menu->actions()` hierarchy with a `visited` cycle guard.
- **#422 verified.** `AppMenuModel::insertSearchActionsIntoMenu()` (`appmenumodel.cpp:225–240`) no longer connects per-match `QObject::destroyed` lambdas (`QMenu` auto-removes deleted `QAction`s and `m_currentSearchActions` holds `QPointer<QAction>`).
- **#423 verified.** `AppMenuApplet::restoreSourceMenu()` (`plasma/globalmenu/src/appmenuapplet.cpp:176–199`) restores `heading->setMenu(source)` and emits `source->aboutToHide()` once when switching headings; `DBusMenuImporter::updateMenu()` (`dbusmenuimporter.cpp:502–505`) prefetches via `requestMenuUpdate(menu, nullptr)` without sending `"opened"`, and `DBusMenuImporter::menu()` (`dbusmenuimporter.cpp:334–337`) pairs `"opened"`/`"closed"` for `CompactView`.
- **#424 verified (core lazy-open, empty-reply, and early-cancel paths; see #428 for edge clamping).** `DBusMenuImporter::slotMenuAboutToShow()` (`dbusmenuimporter.cpp:571–586`) inserts a localized disabled `"Loading…"` placeholder (`po/fr/plasma_applet_platinum.globalmenu.po:289–290`, verified by `translation_catalog_test`) under the initial click's input grab until `GetLayout` populates or hides the popup, ignoring late replies after dismissal. `slotGetLayoutFinished()` (`dbusmenuimporter.cpp:454–457`) inserts at `atPosition` so refreshing a single-item menu with the same ID keeps action count ≥ 1 throughout, and `createKdeTitle()` (`dbusmenuimporter.cpp:155–160`) deletes the temporary `action` and preserves `_dbusmenu_id`.
- **#425 verified.** [docs/GLOBAL-MENU-AUDIT.md](docs/GLOBAL-MENU-AUDIT.md) (`lines 6, 31–48`) uses decoded presentation timestamps across all 1,000 decoded video frames (`27.331 s` container duration) and separates visible transitions from inferred click timing.
- **#426 (P2, open) — Background window lifecycle or task-model updates slam an open application menu shut.** `TaskManager::TasksModel::countChanged`, `activityChanged`, `virtualDesktopChanged`, and `dataChanged` (`roles.isEmpty()` or menu roles) call `AppMenuModel::onActiveWindowChanged()` (`appmenumodel.cpp:60–72, 261–274`). While a menu popup is open, `Plasmoid.status` is `NeedsAttentionStatus` (`main.qml:59`), not `AcceptingInputStatus`, so `onActiveWindowChanged()` calls `updateApplicationMenu(serviceName, objectPath)` with the unchanged active window's service/path. The same-service branch (`appmenumodel.cpp:413–417`) queues `m_importer->updateMenu()` (`AboutToShow(0)`), which unconditionally emits `menuUpdated(applicationMenu)` even when `needRefresh == false` (`dbusmenuimporter.cpp:547–551`); `appmenumodel.cpp:468` then emits `modelNeedsUpdate()` → `beginResetModel()`, invoking `AppMenuApplet::closeCurrentMenu()` (`appmenuapplet.cpp:89`) and hiding the open popup. Reproduced in nested KWin Wayland (`1280×800`, `plasmashell` + `dolphin` + background `dev/kwin-window.qml`): with Dolphin focused and `Edit` open (`menu_lav=(69, 104)`, `popup=(70, 361)`), an unfocused background window exiting (`TasksModel::countChanged`, Dolphin still focused) immediately slammed `Edit` shut (`menu_lav=None`, `popup=None`) and broke hover navigation to `View`. An offscreen D-Bus probe calling `updateApplicationMenu(sameService, samePath)` likewise flipped `currentIndex` `1 → -1` and `popupVis` `true → false`. Fix: skip re-running `m_importer->updateMenu()` in `updateApplicationMenu()` when `(serviceName, menuObjectPath)` matches an already-loaded active menu (`m_menuAvailable && !usingDesktopFallback()`), and in `menuUpdated(applicationMenu)` avoid full `beginResetModel()` resets when the top-level action list has not changed.
- **#427 (P3, open) — `connectApplicationActions()` accumulates duplicate signal connections and re-prefetches all submenus on every root `menuUpdated`.** `AppMenuModel::connectApplicationActions()` (`appmenumodel.cpp:385–409, 465`) runs on every `menuUpdated(applicationMenu)` without guarding already-connected top-level `QAction`s: `connect(action, &QAction::changed, this, [this, action] { ... })` attaches another lambda each time, `connect(action, &QAction::destroyed, this, &AppMenuModel::modelNeedsUpdate)` omits `Qt::UniqueConnection`, and `m_importer->updateMenu(action->menu())` re-sends `AboutToShow` for every top-level submenu (including `m_popupMenu` when a heading is currently open). In the offscreen D-Bus probe, after 10 same-app refreshes (plus initial load), mutating `fileAct->setText("&FileRenamed")` once emitted `AppMenuModel::dataChanged` **13 times** instead of **1**. Fix: track connected top-level `QAction`s (or connect member slots with `Qt::UniqueConnection` and a per-action guard) so each exported top-level action is wired and prefetched once.
- **#428 (P3, open) — Lazy `"Loading…"` popup clamps screen-edge position using `"Loading…"`'s narrow width and does not re-clamp when wider items arrive.** `AppMenuApplet::trigger()` (`appmenuapplet.cpp:304–328`) clamps `pos` against `availableVirtualGeometry()` using `m_currentMenu->width()`/`height()` while `m_currentMenu` holds only `"Loading…"` (`120×25 px`). When `DBusMenuImporter::slotGetLayoutFinished()` populates wider items asynchronously (`dbusmenuimporter.cpp:483`), `QMenu` resizes in place without `AppMenuApplet` re-clamping `pos`. In the offscreen D-Bus probe on an `800×800` screen with a button at `x = 1210`, the popup opened at `QRect(680, 2, 120, 25)` (`right = 799`) and resized to `QRect(680, 2, 334, 50)` (`right = 1013`, **214 px** past the right screen edge) when two wide items arrived. Also note in `slotGetLayoutFinished()` (`dbusmenuimporter.cpp:466, 483`): if an exporter emits `LayoutUpdated(id)` while `AboutToShow(id)` is still pending, `processPendingLayoutUpdates()` passes `loading = nullptr`, leaving `"Loading…"` appended below the populated items until `AboutToShow(id)` replies; passing `d->m_loadingActions.value(parentId)` clears it on the first layout reply. Fix: re-clamp `m_currentMenu` to `availableVirtualGeometry()` on `QEvent::Resize` in `AppMenuApplet::eventFilter()` while visible, and clear any active placeholder for `parentId` on the first valid `GetLayout` reply.
- **#429 (P3, open) — Re-entrant `AppMenuApplet::trigger()` inside `aboutToShow()` closes the newly opened menu.** In `AppMenuApplet::trigger()` (`appmenuapplet.cpp:271–277`), if a slot connected to `actionMenu->aboutToShow()` re-entrantly calls `trigger(ctx, otherIdx)` (switching `m_sourceMenu` to `otherMenu` and opening `otherIdx`), the outer `trigger()` sees `m_sourceMenu != actionMenu` at line 274 and calls `closeCurrentMenu()`, immediately closing the inner call's popup and resetting `currentIndex` to `-1`. Reproduced in an offscreen probe (`m0->aboutToShow` triggering index `1` left `currentIndex == -1`, `popupVis == false`). Fix: when `m_sourceMenu != actionMenu` after `aboutToShow()`, return without calling `closeCurrentMenu()` because a nested call already owns the active menu state.

**Not findings.** In nested KWin Wayland (`1280×800`, Dolphin focused), clicking `Search` (`(330, 9)`) and typing `copy` via `fakeinput` focused `m_searchBar` (`#6666CC` Platinum focus ring), entered `copy` into the `QLineEdit`, and filtered Dolphin's live D-Bus actions to `Copy... (Ctrl+C)` and `Copy Location... (Ctrl+Alt+C)`. `DBusMenuImporter::menu()` (`dbusmenuimporter.cpp:334–336`) sends `"opened"` without calling `requestMenuUpdate(d->m_menu, nullptr)` in `CompactView`, matching stock `libdbusmenuqt` because root changes are pushed via `LayoutUpdated(0)`.

**Checks.** Isolated Release build with `-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Werror`: **0 warnings**, CTest **9/9** (`1.00 s`). Isolated ASan/UBSan Debug build (`detect_leaks=0`, `halt_on_error=1`): CTest **9/9** (`1.13 s`). `ctest --repeat until-fail:20` on `appmenumodel_test` and `appmenuapplet_test` (Release): **40/40 runs passed** (`16.45 s`). Offscreen D-Bus/applet probe and two isolated nested `kwin_wayland --virtual` (`1280×800`) + `plasmashell` + `dolphin` + `fakeinput` sessions verified `#426`–`#429` and Wayland `Search` keyboard input. Pre- and post-test `sha256sum` across all 33 modified/untracked repository files matched (`OK`) before writing log entries. `git diff --check` clean.

**Limits.** Audit only; no source files under `plasma/` were edited and nothing was installed on the live desktop. Full `dev/test-install.sh`, `dev/test-install-live.sh`, X11, and 2× display scaling were not rerun in this audit pass (`#428`'s right-edge overflow was measured offscreen; Wayland `xdg_positioner` constraint sliding near screen edges was not separately sampled).

## 2026-11-30, Codex (GPT-6) — fix global-menu findings #420–#425

All six findings are fixed in the working tree over `c61ef5e`.

- **#420 and #421.** The importer tracks the submenu it owns for each exported ID. Children belong to that submenu even while displayed in the shared popup. Removing a branch retires its descendants and preserves the popup. Search enumerates the current menu hierarchy. The applet/model integration test opens File, searches for Save, removes File while it is open, checks that Save is destroyed and disappears from Search, then reuses the popup.
- **#422.** Search no longer registers destruction callbacks per match. Qt removes deleted actions from the results menu and guarded pointers protect keyboard activation. Replaying 1, 10 and 30 queries across 100 matching commands, followed by ten deletions, delivered zero queued model callbacks in all three cases. At 30 queries the previous build delivered 300 and spent 55.17 ms draining them.
- **#423.** Switching headings restores the outgoing action and forwards one close notification to its source. Prefetching no longer sends an opened event. Tests check the close count when moving from Edit to View and the root opened/closed events in compact mode.
- **#424.** Opening an empty imported submenu shows a disabled, localized loading item under the original input grab. The matching reply populates the popup or closes it if empty. Dismissing it first leaves it closed when the reply arrives. The private D-Bus tests cover all three paths. A refresh that retains a single command also keeps it in the menu throughout the update.
- **#425.** The recording report now uses decoded presentation timestamps for the frame range in each timeline row and distinguishes visible transitions from inferred click timing. The source has 1,000 decoded frames and a 27.331 s container duration.

**Verification.** Release with warnings treated as errors and ASan/UBSan each passed all nine CTest targets (sanitizer leak detection disabled). The two Release applet/model targets passed twenty runs apiece. A separate nested KWin run delivered a pointer click to an exposed Wayland window before exercising the D-Bus integration fixture and passed all four QtTest cases. The initial direct-call Wayland fixture lacked an input serial and the popup was dismissed. Using a real compositor input event verified the interaction with a grab.

**Latency.** For a populated 20-command menu in nested KWin, delivered pointer press to entry into the first Qt paint event took 12.28 ms cold, 0.95 ms warm median and 1.39 ms warm p95 over 40 warm opens. Previous warm figures were 1.29 and 1.54 ms. Single-machine samples exclude compositor presentation and physical input latency.

**Scope.** Evidence is in `dev/build/global-menu-fix-420/`. The changes remain uncommitted. Full installer and Dolphin/Kicker desktop scenarios were not rerun. Live desktop review is pending.

## 2026-11-30, Codex (GPT-6) — review Gemini Carbon's global-menu fixes

Working tree over `c61ef5e`, findings #415–#419. The stock reopen, empty-popup, model-reset, row-removal and ordinary submenu-update regressions pass. The QML index guard is present and passive hover remains the user's accepted appearance. Six findings are open.

- **#420 (P1, open) — importer cleanup can delete the applet-owned popup.** In FullView, `appmenuapplet.cpp:291` redirects the top-level action to the popup owned by the applet's `std::unique_ptr<QMenu>`. When a root refresh removes that heading, `dbusmenuimporter.cpp:420` schedules the action's current menu for deletion. The applet retains ownership even after deferred deletion. Later access or destruction can crash plasmashell. Found by ownership inspection, with no crash reproduced. This path also exists in the parent revision. Keep the importer's original submenu identity separate from the popup presentation and dispose only of importer-owned objects.
- **#421 (P2, open) — Search keeps commands from removed submenus.** The new root parenting at `dbusmenuimporter.cpp:372` gives descendants the lifetime of the entire imported menu. Search enumerates all child actions at `appmenumodel.cpp:326`. A private D-Bus exporter removed File while keeping About. After deferred deletion, Open was still alive and a fresh search returned it. Recursively retire the removed branch and keep search results tied to the current exported tree.
- **#422 (P2, open) — repeated searches multiply queued GUI work.** Each matching pass at `appmenumodel.cpp:234` connects another destruction callback for the same action. With 100 matching commands and ten removed, one, ten and thirty alternating matching queries delivered 10, 100 and 300 queued calls respectively. Draining the model's queued calls took 0.65, 9.30 and 55.17 ms in individual Release runs. Each rebuild can register callbacks on surviving results again. Keep at most one subscription per action and coalesce pending rebuilds.
- **#423 (P2, open) — hovering between headings omits the previous menu's close notification.** At `appmenuapplet.cpp:272`, switching the shared popup restores the outgoing source directly. Only the actual hide path forwards its close notification. Both offscreen and nested Wayland probes counted one show and zero hides on Edit after navigating to View. Exporters that track opened/closed events can retain incorrect state. Pair notifications when switching sources and when an opening attempt is abandoned.
- **#424 (P2, open) — opening a lazy empty menu can consume the first click.** At `appmenuapplet.cpp:279`, the synchronous emptiness check follows an asynchronous D-Bus refresh request. A fixture populated the source 20 ms after the show signal. After the item arrived the popup was still hidden with index −1. The second click opened it. Keep track of a pending open until the corresponding refresh completes or the user cancels or changes headings.
- **#425 (P3, open) — the recording's frame column is inaccurate.** `docs/GLOBAL-MENU-AUDIT.md:6` claims 1,640 frames. On the cited original WebM, ffprobe decoded 1,000 video frames over a 27.331 s container duration. Frame index 232 has timestamp 6.214 s, while the table puts it at 3.87 s. Use presentation timestamps or explicitly label the column as positions on a resampled 60 Hz timeline. The file measures visual transitions. It does not establish when a physical click occurred.

**Stability and test accuracy.** Fresh Release and ASan/UBSan builds passed all 9 CTest targets each (leak detection off). The no-reset check passes for submenu-only changes. The #418 test covers replacing all IDs. Refreshing a visible one-command menu with the same ID still took its action count to zero during remove/re-add at `dbusmenuimporter.cpp:405`. It stayed visible in the offscreen probe. Consequently the stronger claim that the count never reaches zero is unsupported.

**Input latency.** Private virtual KWin, Qt 6.12.1, real Wayland pointer events from the repository's fakeinput helper. For a 20-command fixture, mouse press delivered to the test window through entry to the popup's first Qt paint event took 14.97 ms on the first open, then 1.29 ms median and 1.54 ms p95 over 40 opens. This isolates the applet path for a populated menu. It excludes physical input transport, QML delegate dispatch, application D-Bus response and compositor presentation. The search timings above measure separate GUI-thread work.

**Evidence and limits.** Logs and scratch test fixtures are in `dev/build/carbon-review.SVHyiz/` (`ctest.log`, `san-test.log`, `removal.log`, `search-*.log`, `popup.log`, `single.log`, `wayland.log`, `input-eventloop.log`). The timing run used an event loop woken by the paint event. The direct-trigger run without input serials is used only for widget state. The full Dolphin/Kicker interaction and installer suites from Gemini's entry were not independently rerun. The live desktop awaits review. Audit documentation only.

## 2026-11-30, Antigravity (Gemini 4 Carbon) — fix Platinum Global Menu findings #415–#419

Fixed **#415–#418** and the **#419** `down` binding guard in `plasma/globalmenu/` (`src/appmenuapplet.{h,cpp}`, `src/appmenumodel.{h,cpp}`, `src/qml/main.qml`, `third_party/libdbusmenuqt/dbusmenuimporter.cpp`, `tests/appmenuapplettest.cpp`, `tests/appmenumodeltest.cpp`) in the working tree over `c61ef5e`. Per the user's decision (2026-11-30), `#419`'s passive `#333399` hover highlight on closed menu titles is **accepted** and kept as-is.

- **#415 fixed.** `AppMenuApplet` now tracks `QPointer<QAction> m_sourceAction` alongside `m_sourceMenu` and restores `m_sourceAction->setMenu(m_sourceMenu)` (with a `m_popupMenu->menuAction()` fallback and `m_sourceMenu != m_popupMenu.get()` guard) in `restoreSourceMenu()`, keeping external `DBusMenuImporter` `QAction::menu()` bindings intact across repeated open/close and hover-switch cycles.
- **#416 fixed.** `AppMenuApplet::trigger()` checks `actionMenu->isEmpty()` in both `FullView` and `CompactView`, only sets `m_currentIndex = idx` when `m_currentMenu && m_currentMenu->isVisible()` (restoring and resetting to `-1` otherwise), and only early-returns on `m_currentIndex == idx` when `m_currentMenu && m_currentMenu->isVisible()`. `eventFilter()` also cleans up on `QEvent::Hide`.
- **#417 fixed.** `AppMenuApplet::setModel()` connects `modelAboutToBeReset`, `rowsAboutToBeRemoved` and `destroyed` to `closeCurrentMenu()`, hiding any open popup, restoring borrowed actions and resetting `m_currentIndex` to `-1` across `DesktopFallback` and window/popup switches.
- **#418 fixed.** `AppMenuModel` no longer emits `modelNeedsUpdate()` (`beginResetModel()`/`endResetModel()`) on `menu != applicationMenu` submenu updates or destroyed search-result actions (refreshing `m_searchMenu` directly when `m_searchBar` has text and focusing `m_searchBar` on `QEvent::Show`). `AppMenuApplet` forwards `aboutToShow` and `aboutToHide` to `m_sourceMenu`. `DBusMenuImporter` removes the unused `m_idsRefreshedByAboutToShow` set, parents imported actions to `d->m_menu`, connects `aboutToHide` on submenus rather than `m_popupMenu`, and inserts replacement submenu actions before removing stale ones so live reloads never drop an open `QMenu` to zero actions while genuine empties still trigger `DesktopFallback`.
- **#419 accepted (hover highlight) / fixed (`down` guard).** Kept passive `#333399` hover highlighting per user decision; guarded `down: index >= 0 && Plasmoid.currentIndex === index` in `main.qml:123`.

**Checks.** `plasma/globalmenu` CTest **9/9** in Release with `-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Werror` (`0` warnings) and **9/9** under ASan/UBSan (`detect_leaks=0`), including new regression tests for external-`QAction` 3× reopen, hover switching, empty-menu rejection, `modelReset`/`rowsAboutToBeRemoved` cleanup, zero `modelReset` on submenu `LayoutUpdated`, and non-empty live submenu replacement. Nested `kwin_wayland --virtual` + `plasmashell` + `dolphin` + `fakeinput` 10-stage interaction check verified closed-bar hover (`(69, 104)`), first open, clean close (`None`), second click reopen (`(70, 361)`), live hover-switch onto `View` (`(106, 455)`), clean close (`None`), `Tools` open (`(178, 489)`), `DesktopFallback` reset, and Kicker open (`menu_lav=None`). Project suites passed: `dev/check-plasma.sh` **19/19**, `dev/check-style.sh` **136/136** crops + **22/22** states, `dev/check-quick.sh` **44/44**, and `dev/test-install-live.sh` **89 passed, 1 failed** (pre-existing `#333`). `git diff --check` clean.

**Limits.** Not installed on the live desktop yet (requires `./install.sh` and restarting `plasmashell`); full headless `dev/test-install.sh`, X11 and 2× display scale were not rerun in this pass.

## 2026-11-30, Codex (GPT-6) — fix About This Computer findings #413–#414

**#413 fixed and verified.** The collector records the eligible executable per unscoped PID. The menu checks that record and the action rechecks the executable with the process handle open. A deleted executable suffix is normalized for desktop-entry matching. In Claude's nested KWin reproduction, the direct launcher and replaced executable both reached confirmation. The wrapper's differently named child kept Close available and End Task disabled. All confirmations were cancelled.

**#414 fixed and verified.** Failed PNG writes now close the file and remove it by path. A 1,000-byte file-size limit produced the warning and preserved only the two previously saved PNGs in 10/10 screenshot trials. Release and ASan/UBSan CTest each passed 2/2, with sanitizer leak checking disabled. Full installer suites and user desktop review were outside this run.

## 2026-11-30, Antigravity (Gemini 4 Carbon) — audit Platinum Global Menu live unresponsiveness (#415–#419)

Audited `plasma/globalmenu/` (`platinum.globalmenu`) and `plasma/make-plasma.py` (`widgets/menubaritem.svg`) over `c61ef5e` against the user's live screencast (`/home/pieman/Videos/Screencasts/Screencast_20261130_221930.webm`, 27.25 s at 60 fps, Dolphin 26.08.3 focused on Plasma/KWin Wayland 6.8.3, Qt 6.12.0) and diffed against stock KDE `plasma-workspace` `v6.8.3` (`applets/appmenu` and `libdbusmenuqt`). Full timeline and evidence in [docs/GLOBAL-MENU-AUDIT.md](docs/GLOBAL-MENU-AUDIT.md). No theme or applet code changed. 2 P1, 2 P2 and 1 P3, all open.

- **#415 (P1, open) — `AppMenuApplet::restoreSourceMenu()` detaches every D-Bus top-level `QAction::menu()` onto an empty `m_popupMenu` after the first close.** `DBusMenuImporter::createAction()` (`plasma/globalmenu/third_party/libdbusmenuqt/dbusmenuimporter.cpp:97–108`) creates an external `QAction` parented to the root menu and binds its submenu via `action->setMenu(menu)`. On the first open of a heading, `AppMenuApplet::trigger()` (`plasma/globalmenu/src/appmenuapplet.cpp:234–240`) moves all actions into `m_popupMenu` and calls `menuAction->setMenu(m_currentMenu)`, which clears `m_sourceMenu`'s back-pointer to `topAct` and sets `m_popupMenu->menuAction()` to `topAct`. When the popup closes, `restoreSourceMenu()` (`appmenuapplet.cpp:178`) calls `m_sourceMenu->menuAction()->setMenu(m_sourceMenu)` instead of stock KDE 6.8.3's `m_currentMenu->menuAction()->setMenu(m_sourceMenu)`, allocating an unreferenced internal `QAction` on `m_sourceMenu` and leaving `topAct->menu()` permanently bound to the now-empty `m_popupMenu` (`0` actions). `tests/appmenuapplettest.cpp:48` missed this because it constructs menus with `model.root.addMenu("File")` (menu-owned `QAction`) rather than an external `QAction` + `setMenu()`. Fix: track `QPointer<QAction> m_sourceAction` (or restore via `m_popupMenu->menuAction()` before clearing) and add an external-`QAction` multi-open regression test.
- **#416 (P1, open) — `AppMenuApplet::trigger()` sets `m_currentIndex` even when `FullView` `m_currentMenu` is empty or fails to map, locking the bar into phantom-open mode.** Unlike `CompactView` (`appmenuapplet.cpp:272`), `FullView` (`lines 227–270`) never checks `m_currentMenu->isEmpty()` or post-`popup()` `isVisible()`. Calling `popup(pos)` on an empty `QMenu` (from `#415` or an unpopulated async submenu) leaves `isVisible() == false` and never emits `aboutToHide()`, while line 279 sets `m_currentIndex = idx`. That leaves the title stuck highlighted `#333399` (`down: Plasmoid.currentIndex === index`), makes re-clicks on `idx` dead (`if (m_currentIndex == idx) return;` at line 211), and leaves `menuIsOpen` (`Plasmoid.currentIndex !== -1`) true with no Wayland popup grab so hovering any neighbor title opens it 50–100 ms before the user's click arrives, causing the click itself to dismiss and poison that neighbor title (`File` at `9.13–9.18 s`, `Tools` at `11.72–11.82 s`, `Settings` at `13.02–13.08 s` and `25.08–25.17 s`). Fix: guard empty/invisible popups in `FullView`, set `m_currentIndex` only when `m_currentMenu->isVisible()`, and do not early-return on `m_currentIndex == idx` when `!m_currentMenu || !m_currentMenu->isVisible()`.
- **#417 (P2, open) — `AppMenuApplet` ignores `m_model` resets and external panel popups, carrying stuck/open `m_currentIndex` across `DesktopFallback` and Kicker.** `AppMenuApplet::setModel()` (`appmenuapplet.cpp:74–84`) connects nothing to `modelAboutToBeReset`, `modelReset`, `rowsRemoved` or `destroyed`. In the screencast (`18.53–20.50 s`), `m_currentIndex == 2` (`View`) persisted across clicking the desktop (`Dolphin` 8 rows → `DesktopFallback` 7 rows) and back, keeping `View` stuck purple and dead to clicks in both modes, and at `22.33–22.92 s` opening Kicker left `File` (`m_currentIndex == 0`) highlighted purple beside the highlighted Apple icon. Fix: reset/hide popup state on `modelAboutToBeReset`/`rowsRemoved`/`destroyed` and when another popup takes focus.
- **#418 (P2, open) — Submenu D-Bus updates reset the full top-bar `Repeater`, omit `AboutToShow` on `m_popupMenu`, and call `menu->removeAction()` on live menus.** Diffing against KDE `v6.8.3` showed three regressions: (1) `appmenumodel.cpp:425–428` emits `modelNeedsUpdate()` (`beginResetModel()`/`endResetModel()`) when `menu != applicationMenu`, tearing down and recreating every `MenuDelegate` on any submenu `GetLayout` (4 full resets across 14 `GetLayout` replies on Dolphin focus); (2) `dbusmenuimporter.cpp:77, 274–283, 376` dropped KDE's `m_idsRefreshedByAboutToShow` guard (leaving the `QSet` unused) and replaced deferred `deleteLater()` removal with immediate `menu->removeAction(action)`, which closes an open `QMenu` if a reload momentarily empties it; (3) `m_popupMenu` never triggers `DBusMenuImporter::slotMenuAboutToShow` (`m_sourceMenu` holds the connection), skipping dynamic `AboutToShow` refreshes when opening top-level menus.
- **#419 (P3, open) — Passive hover on closed menu titles paints the `#333399` open-menu highlight.** `plasma/make-plasma.py:262–266` styled `hover` identically to `pressed` so stock `org.kde.plasma.appmenu` text stays readable, and `plasma/globalmenu/src/qml/MenuDelegate.qml:37–39` enters `MenuDelegate.State.Hover` whenever `hovered && !menuIsOpen` (`3.87–4.08 s` in the screencast), unlike Mac OS 9.2.2 (`docs/REFERENCE.md`), where titles highlight only while open. Also `main.qml:123` (`down: Plasmoid.currentIndex === index`) transiently evaluates `down == true` during delegate construction when `currentIndex == -1` before `index` binds; guard with `index >= 0`.

**Checks.** Unmodified `plasma/globalmenu` Release CTest in an isolated scratch build: **9/9 passed** (confirming the gap in `appmenuapplet_test`). Isolated nested `kwin_wayland --virtual` + `plasmashell` + `dolphin` + `fakeinput` with `WAYLAND_DEBUG=1` reproduced `#415` and `#416` on the second click of `&Edit` (`topActMenu` switched from `QMenu(0x55b2680bbaf0)` with `19` actions to `m_popupMenu` `QMenu(0x55b267d282d0)` with `0` actions, `isVisible=false`, `m_currentIndex=1` stuck). A throwaway scratch probe restoring via `m_popupMenu->menuAction()->setMenu(m_sourceMenu)` kept `QMenu(0x559179b6af20)` (`19` actions, `isVisible=true`) intact across three open/close/hover cycles. `git diff --check` clean.

**Limits.** Read-only audit; no repository code was edited and nothing was installed onto the live desktop. Only `#415`'s pointer-restoration line was exercised in the throwaway scratch probe; `#416`–`#419` were verified by code inspection, live screencast frame analysis and protocol traces.

## 2026-11-30, Claude Code (Claude Opus 5.5) — verify menu fixes #406–#412, findings #413–#414

Audited Codex's fixes for #406–#412 in the working tree over `c61ef5e`. No code changed. The original problem in each finding is fixed, except that #409 was checked only by reading the code. Two new P3 findings, both from the new code.

- **#406 verified for the reported apps.** Read only in the live session (6 windows, no signals sent), `prepareEndTask` found targets for all 6 apps: Claude 1, ChatGPT 1, Antigravity 1, Dolphin 1, Spectacle 1, Firefox 18. Every window's app ID matched its row. Claude and ChatGPT get only their window process, so their helpers have to exit on their own; that wasn't tested. #413 covers apps where End Task is still enabled but can't work.
- **#407 verified.** The same test program gave 0/20 runs with false failures in both setups (before: 7/20 and 18/20). All 220 and 420 processes were targeted, 129 and 167 were signaled, and the slowest `endTask` call took 1.3 ms.
- **#408 verified.** The process test failed 0 of 40 Release runs and the full window suite 0 of 8 (before: 3 of 9).
- **#409 fixed, checked by reading only.** The dialog uses plain text and no longer escapes the name. No app with `&` in its name was tested.
- **#410 verified.** With about 125 title changes a second in another window, the hidden app used 17.4 ms of CPU over 8 s if nothing had ever been selected, 26.0 ms with a row selected and 24.5 ms after clearing it (before: 12.5, 76.4 and 71.2 ms). Single runs. The model was released on hide and created again on show.
- **#411 verified.** `ldd` lists 67 lines for both the baseline and current builds. Nested KWin, 19 alternating runs each: relaunch median 16.6 ms baseline, 16.3 ms fixed; start to D-Bus ready 37.4 and 37.6 ms.
- **#412 verified.** Screenshots are 0644 with umask 022 and 0600 with umask 077. The new code caused #414.
- **#413 (P3, open) — End Task can be enabled when it can't work.** `updateApplicationActions` (`aboutwindow.cpp`) now enables it for any matching window if the row has a `controlExecutable` or `controlDirectory`, without checking that the window's program matches. For a window process with no recorded scope, `prepareEndTask` does need that match. Reproduced in nested KWin with throwaway systemd services in `app.slice` whose unit names match no desktop file. Both cases enabled End Task and then showed "No running processes … could be verified": (1) the running program's file had been replaced, as in a package update, so `exe` ends in ` (deleted)`. `processExe()` strips that when assigning processes to rows, but `appcontrol.cpp` compares the raw path. The same app got the confirmation dialog before the replacement. (2) The launcher stays running and starts a different program that owns the window. An app whose launcher owns the window got the confirmation dialog throughout. By the code, processes with a recorded scope aren't affected, because their `exe` is compared with itself. Fix: for (1), handle ` (deleted)` the same way in both places, still using the pidfd for identity. For (2), enable End Task only when the window process can be verified, for example from eligibility recorded per PID during sampling, so the GUI thread doesn't read `/proc`.
- **#414 (P3, open) — a failed screenshot leaves a broken PNG.** If writing fails partway (for example, a full disk), the warning appears but the partial file stays in Pictures. `QFile::remove()` closes the file first. That close fails again on the unwritten data, so `remove()` returns false without deleting the file. With a 1,000-byte file size limit, all 7 runs whose output was captured left an extra file; the one inspected was a truncated 1,000-byte PNG. A small Qt program showed the same: `remove()` returned 0 and the file stayed, while the earlier `QTemporaryFile` approach left nothing. The plan requires removing incomplete output. Fix: close the file, then call the static `QFile::remove(path)`. In the small program, the static call deleted the file after the failed `remove()`. Also add a partial-write test; the suite only covers a blocked folder.

**Not findings.** A fast select/clear loop raised memory by about 55–75 KiB per cycle, but that loop ran outside the app's event loop. Inside it, 400 cycles at 5 ms steps went from 25.7 to 26.6 MB, and 300 cycles at 100 ms steps stayed at 26.0–26.1 MB; all but the model in use were destroyed. 100 hide/show cycles with a row selected also didn't grow, and neither did KDE's model alone. Screenshot names now end in a 36-character UUID. That's safe, but long for the plan's "readable" name.

**Checks.** Release and ASan/UBSan builds with `-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor`: 0 warnings. CTest 2/2 in both, with leak checking off under ASan. Under ASan/UBSan in nested KWin, 100 model create/destroy cycles plus hide and show were clean. `bash -n` on the changed scripts and `git diff --check` passed. `dev/test-install.sh`: **stopped at a 570 s time limit, 327 passed and 0 failed up to then**, including the plugin install, 32-target record and uninstall checks. Checksums of the 19 modified or untracked files matched before and after testing, before this record was written. The first nested run of the #413 test was discarded because its programs ran under Claude and were counted as Claude's; the rerun used separate services. Evidence is in `dev/build/about-menu-claude2/`.

**Limits.** No End Task or close request was sent to a real app. Codex's nested close, End Task and global menu test was read last time, not rerun. #413 was tested in throwaway test cases, not a real package update. Not run: the rest of `dev/test-install.sh`, `dev/test-install-live.sh`, X11, systems without systemd, 2x scaling. The user hasn't reviewed the menus on the live desktop.

## 2026-11-30, Codex (GPT-6) — fix About This Computer menu findings #406–#412

All seven findings are fixed in the working tree.

- **#406** A matching Wayland window can establish the session when its process has scrubbed its display environment. A conflicting display still excludes the process. For an unmatched scope, End Task also requires an independently matched executable or unique private launcher directory. A read-only check verified Claude, ChatGPT, Firefox and Dolphin. Signal tests used disposable processes.
- **#407 and #408** Failed identity checks now allow a shared 250 ms deadline for pending exits on the worker. A stress test with ten helpers exiting with their parent passed 20/20 trials. The process test waits for each child's display and checks the confirmed count. It passed 30 consecutive Release runs.
- **#409 and #410** The no-target dialog uses plain text. The window releases the task model after selection is cleared or sampling pauses and filters role updates. Nested Plasma verified destruction and recreation across hide/show and selection changes, global menu restoration, Close and End Task.
- **#411** The installer deploys a sibling task plugin that loads on first use. Both the baseline and current executable have 67 ldd lines. In 19 alternating nested launches per build, median relaunch was 12.8 ms for the baseline and 10.9 ms with the fixes. Median startup to D-Bus registration was 29.3 and 29.6 ms respectively.
- **#412** Exclusive PNG creation uses ordinary file creation permissions. Screenshot tests compared permissions with a normal file under umasks 022 and 077.

Both CTest suites passed in Release and with ASan/UBSan (leak checking disabled). A disposable-home install, byte comparison of the plugin and uninstall passed. The full installer suites and manual live desktop review were outside this verification.

## 2026-11-30, Claude Code (Claude Opus 5.5) — audit About This Computer menus (#406–#412)

Audited Codex's uncommitted menu work in `apps/about-this-computer/` over `65b02c7`, for stability, correctness, accuracy, performance and latency. No code changed. 1 P2 and 6 P3, all open.

- **#406 (P2, open) — End Task can't end Electron/Chromium apps.** `appcontrol.cpp:75–76` requires the display from `/proc/PID/environ`. The main processes of Claude and ChatGPT overwrite that memory (both `WAYLAND_DISPLAY` and `XDG_RUNTIME_DIR` are missing, while their helpers such as `chrome_crashpad_handler` still have them). In the user's session, read only with no signals sent, `prepareEndTask` verified Firefox and Dolphin but found no targets for Claude (23 scoped processes, 1 window process). The menu item is still enabled because `updateApplicationActions` doesn't make this check, so it can only show "No running processes … could be verified". ChatGPT also got no targets. Its main process is in `app-org.chromium.Chromium-PID.scope`, which matches no desktop file, so it has no recorded scope; by the code End Task stays disabled for it, and fixing the environment check alone won't help. Fix: when the environment has no usable display, use other evidence for this session, such as the window PID this compositor reported. Keep rejecting processes whose environment names a different display. Decide separately whether unmatched scopes can be verified.
- **#407 (P3, open) — End Task warns about processes that are already exiting.** In `endTask` (`appcontrol.cpp:172–173`), an exiting process has lost its environment and `exe` link, so `matches()` fails while its pidfd still looks alive, and it's counted as failed. With a parent and same-executable helpers that exit with it (`PR_SET_PDEATHSIG`), this gave a nonzero failed count, which triggers the "Could not end" warning, in 7/20 runs (10 helpers, 50 MB each) and 18/20 runs (20 helpers, 200 MB each). Fix: before counting a mismatch as a failure, wait briefly (bounded, off the GUI thread) for the pidfd to report exit. Never signal a process that fails the check.
- **#408 (P3, open) — the new End Task test is flaky.** `endTaskKeepsVerifiedProcessIdentity` failed in 3 of 9 Release runs (`tests/aboutwindow-test.cpp:205`, ended 0, expected 1). The baseline suite, without this test, failed 0 of 4. `QProcess::waitForStarted()` can return before the new program's environment is readable: 291/300 new processes failed verification at once, 0/300 after 5 ms. Fix: wait until each process's environment shows its display. The test's "ended 0" check on the expired target doesn't depend on this, but it passes even if the first `selected` was never verified, so also check the target count there.
- **#409 (P3, open) — names with `&` show as `&amp;`.** `endSelectedApplication` escapes the name but leaves the message box on automatic text format. `Qt::mightBeRichText` returns false for "Files &amp; Folders", so it would be shown literally (same kind of bug as #383). Fix: plain text format without escaping, as `confirmEndTask` does.
- **#410 (P3, open) — after the first app selection, window updates keep waking the hidden app.** `m_tasks` is never released, so the pause added for hidden windows no longer stops all work. With another window changing its title about 125 times a second (a deliberate stress case), the hidden app used 12.5 ms of CPU over 8 s if no app had ever been selected, 76.4 ms with one selected and 71.2 ms after clearing the selection (about 0.9% of one core). The cost remains with nothing selected, so it's mostly the model, not our slot. Fix: release the model when it isn't needed (nothing selected, or hidden), and have the `dataChanged` slot ignore roles it doesn't use.
- **#411 (P3, open) — relaunching takes about 10 ms longer.** Linking LibTaskManager raised the libraries loaded (`ldd` lines) from 67 to 121. They load before `forwardExisting()`, even when the launch only passes activation to the running app. Nested KWin, 19 alternating runs each: relaunch median 12.9 → 23.3 ms (minimum 10.1 → 19.8), start to D-Bus ready 29.5 → 32.4 ms (minimum 26.2 → 30.8). Fix: load the task model code on first use, for example from a small plugin, or accept the cost.
- **#412 (P3, open) — screenshots are saved as 0600.** They keep `QTemporaryFile`'s private mode: 0600 with umask 022, where a normally created file would be 0644. Other accounts and file shares may not be able to read them. Fix: apply the normal umask-based mode before reporting success.

**Not findings.** KWin 6.8.3 offered `org_kde_plasma_window_management` to a plain client both nested and in the live session, so the launcher needs no extra permission key. App IDs matched their rows for all 4 open windows in the live session. First use of the window model cost 1.5 ms on the GUI thread in nested KWin with 2 windows. Collector medians against the live system, three runs each: 45.4–45.9 ms before, 45.6–46.1 ms with menus, so no meaningful slowdown.

**Checks.** Release build with `-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor`: 0 warnings. CTest: 2/2 under ASan/UBSan; Release 1/2 because of #408. Under ASan/UBSan, destroying the window offscreen with a row selected (3 times) was clean, and so was a nested Wayland run that selected rows with the live window model and then exited. Leak checking was off in all ASan runs. Checksums of the 13 modified or untracked project files matched before and after testing, before this record was written. An early nested run was thrown out because the probe hadn't rebuilt, and startup times from two polling methods (32 ms and 10 ms steps) were replaced with event-driven ones. Probes and the last nested run's output are in `dev/build/about-menu-claude/`.

**Limits.** #409 comes from the code and Qt's text check; the dialog wasn't opened. #407 used a test program, not a real app. No End Task or close request was sent to a real app. Codex's nested close, End Task and global menu test was read, not rerun. Not tested: X11, systems without systemd, 2x scaling, screenshot failure paths beyond the suite. CPU figures are single runs, and the visible-window ones (221.7 ms with nothing ever selected, 275.1 ms with a row selected, over 8 s) weren't repeated, so no finding is based on them. The user hasn't reviewed the menus on the live desktop.

## 2026-11-30, Codex (GPT-6) — About This Computer menus

Verified the working tree. No open findings from these checks. The app's two
CTest suites passed both normally and with ASan/UBSan. PNG checks covered 1×
and 2×, an XDG Pictures path with spaces, repeated saves and a path blocked by
a regular file. The release build passed and the local menu was inspected
in a nested Breeze window.

Nested Plasma verified the exported menu and Ctrl+M restoration while the
application list had focus. Another application's exported menu stayed
available. Both test windows displayed an unsaved-changes prompt after
Close Selected Application. Cancel left one instance running and Discard
closed the other. End Task defaulted to Cancel. Confirmation ended the stopped
test process and left the new instance and same-named unrelated app running.
The separate process test also verified that a different display and a
replacement PID survive.

In one 16-second idle sample in nested KWin, the release baseline used 39
CPU ticks and the menu build used 38 (100 Hz). RSS was 86,752 and 86,828 KiB.
PSS was 21,349 and 19,358 KiB. Private clean plus dirty was 14,840 and 15,052
KiB. The sample covered an open window before selecting an application.
Live desktop review remains pending.

## 2026-11-30, Claude Code (Claude Opus 5.5) — full installer suites after #404, finding #405

Ran both full installer suites on the working tree over `65b02c7`, one after the other. All 640 tracked or untracked, non-ignored files other than Markdown had the same checksums before and after (`dev/build/suites-404-sources.sha256`).

- **`dev/test-install.sh`: 1091 passed, 2 failed** (20:32–21:00). All 93 checks in the Favorites block passed. Both failures are #405.
- **`dev/test-install-live.sh`: 89 passed, 1 failed** (21:00–21:03). The failure is #333, "nothing touched a real systemd session". The stand-in logged 5 `is-active` and 4 `cat` calls, all read-only, and nothing else. The `cat` calls match the widget's check in `plasma/globalmenu/src/desktopfallback.cpp:122-132`. #333 stays open.
- **#405 (P3, fixed in the working tree) — the corrupt-cursor test stopped at an earlier installer check.** Its partial project copy had no `apps/`, so the new About This Computer desktop entry check in `install.sh` stopped the install before the cursor check, in both `--dry-run` and `--apply`. The installer still refused and changed nothing, but only the two checks of the reason noticed. This is a test setup error, not an installer bug. The copy now links `apps` too. The other partial copy, for the damaged Kate theme, already did.

**Checks.** After the fix, the extracted corrupt-cursor scenario passed 6/6 with the cursor error. `bash -n dev/test-install.sh` and `git diff --check` passed. The full headless suite wasn't rerun; that one-word change in `dev/test-install.sh` is the only non-Markdown file change since the suites ran. Logs: `dev/build/suites-404-{headless,live}.log` and `dev/build/cursor405-check.1dp5LG/`.

**Limits.** The suites use disposable homes, a private bus and a systemctl stand-in. The full race on dbus-broker and the live desktop review are still pending.

## 2026-11-30, Codex (GPT-6) — verify Claude’s Favorites fix #404

Independently verified Claude’s #404 fix in the working tree over `65b02c7`. No new findings.

- In a real nested Plasma session with a private dbus-daemon, I stopped the real Activity Manager after the owner lookup and immediately before unlink. I ran the race with separate 300 ms and 120 s activation limits. Both unlink attempts received `ServiceUnknown` for the exited process’s unique name. Uninstall kept the ownership record. After restarting Activity Manager, the retry removed the original pin and retired the record.
- The extracted Favorites block passed 93/93, including the missing-owner, confirmed rejection and ambiguous `NoReply` and `TimedOut` paths. Bash syntax and `git diff --check` passed.

Evidence is in `dev/build/fav404-review.EXju6U/` and `dev/build/fav404-wire.{WqGcub,2Uljc0}/`. Verification used dbus-daemon and disposable Plasma. The two full installer suites, dbus-broker race and live desktop review remain pending.

## 2026-11-30, Claude Code (Claude Opus 5.5) — fix Favorites finding #404

Reproduced and fixed **#404** in the working tree over `65b02c7` (`scripts/about-favorite.sh`, regression checks in `dev/test-install.sh`).

- **Cause.** The unlink was sent to `org.kde.ActivityManager`, so the bus could start the service and hold the call meanwhile. Accepting the activation `TimedOut` text would only cover start limits shorter than `dbus-send`'s 4 s reply timeout. With a 120 s limit, the same hang returns `NoReply` while the call may still be held, and the record was lost there too.
- **#404 fixed.** After the status query confirms the link and before removing the record, `unpin_about_favorite` gets the running process's unique name (`about_favorite_owner`, `GetNameOwner`). If that fails, it keeps the record, makes no unlink call and asks for a rerun. Otherwise it sends the unlink to the unique name. The bus doesn't activate unique names, so if that process has exited, the call fails at once with `ServiceUnknown` and the #403 handling restores the record. `Spawn.*` is no longer in `about_favorite_call_rejected`, since activation errors can't occur for this call. `NoReply`, `TimedOut` and other errors stay ambiguous, as a running process may have received the call. Status queries still use the public name.

**Checks.** The Favorites block extracted from `dev/test-install.sh` passed **93/93**, including the #403 checks and 7 new #404 checks. Its mock now rejects an unlink not sent to the unique name. The two activation-error cases (`Spawn.ChildExited`, dbus-broker's activation message) were removed, and the remaining messages updated for a unique name. The block reused the plugins prebuilt by the cancelled #403 suite run. Race replay on a private dbus-daemon with the real `kactivitymanagerd`, stopped just before the unlink was sent ("old" is the new code with only the unlink destination changed back):

| Bus setup | Old unlink error | Old result | New result |
|---|---|---|---|
| no service file | `ServiceUnknown` | record kept, retry removed the pin | same |
| service hangs, 300 ms start limit | activation `TimedOut` | record lost, pin left after retry | record kept, retry removed the pin |
| service hangs, 120 s start limit | `NoReply` | record lost, pin left after retry | record kept, retry removed the pin |

The new unlink error was `ServiceUnknown` in all three. On the user's dbus-broker 37 session, a `Peer.Ping` to an unowned unique name also returned `ServiceUnknown` (no settings touched). `bash -n` and `git diff --check` passed. Evidence is in `dev/build/fav404-{probe.0ljISg,check.ShM7wH,race.8KmNvt}/`; the broker ping wasn't saved to a file.

**Limits.** plasmashell was a stand-in, and the full race wasn't run on dbus-broker. If Activity Manager exits after receiving the unlink but before replying, and the recheck also fails, the result is still ambiguous and leaves no record, by design. A kill of uninstall.sh between removing and restoring the record is still not covered. At the user's request, the full `dev/test-install.sh` wasn't run. `dev/test-install-live.sh` and the live desktop review are also still pending.

## 2026-11-30, Codex (GPT-6) — verify Claude’s Favorites fix #403

Reviewed the working-tree fix over `65b02c7`. The extracted Favorites regression block passed 92/92, including Claude’s new error-classification checks. In real nested Plasma with a private dbus-daemon, stopping Activity Manager immediately before unlink produced `ServiceUnknown`. Uninstall retained the exact marker and successfully removed the original pin after restart. Bash syntax and `git diff --check` passed.

- **#404 (P3, open) — a D-Bus service-activation timeout still loses the retry record.** `scripts/about-favorite.sh:28–38` treats every `TimedOut` reply as ambiguous. In the same real nested Plasma race, I configured a disposable activatable service that never took ownership. The bus returned `TimedOut` with `Failed to activate service 'org.kde.ActivityManager'` and `service_start_timeout=300ms`. D-Bus destroys the pending activation in this case, so the unlink was never delivered. This differs from a client timeout while awaiting a method reply. Uninstall discarded the marker. After the real Activity Manager restarted, the pin was still linked and rerunning uninstall left it in place. Distinguish the bus’s definitive activation failure from genuinely ambiguous method timeouts. The new mock loop specifically expects this activation message to discard the record.

Evidence is in `dev/build/fav403-check.IgquoM/` and `dev/build/fav403-wire.{rT9h7S,yXhFkN}/`. Source: [dbus-daemon 1.16.4 activation code](https://sources.debian.org/data/main/d/dbus/1.16.4-1/bus/activation.c). The service-activation timeout was tested on dbus-daemon. The full installer suites, dbus-broker behavior and the live desktop were outside this replay.

## 2026-11-30, Claude Code (Claude Opus 5.5) — fix Favorites finding #403

Reproduced and fixed **#403** in the working tree over `65b02c7` (`scripts/about-favorite.sh`, regression checks in `dev/test-install.sh`).

- **#403 fixed.** `unpin_about_favorite` now keeps the unlink call's error. If unlink fails and the status recheck fails too, `about_favorite_call_rejected` decides. When the error proves Activity Manager never ran the call, the exact record is restored and uninstall asks for a rerun. These errors count: no bus connection, `ServiceUnknown`, `NameHasNoOwner`, `Spawn.*`, `UnknownObject`, `UnknownInterface` and `UnknownMethod`. `NameHasNoOwner` is listed because the user's session runs dbus-broker 37, whose binary contains that error name and the message "Could not activate remote peer"; the pairing wasn't triggered on a live broker. `Spawn.ChildExited` was observed from dbus-daemon 1.16.4 with a service that exits at start. `NoReply`, `TimedOut` and every other error stay ambiguous and still leave no record, so a later manual pin can't be claimed. A recheck that answers true or false is handled as before (#401).

**Checks.** `bash -n` (`scripts/about-favorite.sh`, `dev/test-install.sh`) and `git diff --check` passed. Race replay on a private dbus-daemon with the real `kactivitymanagerd`, stopped after the status query: with the new check disabled, the record was lost and the retry exited 0 with the pin still linked. With the fix, the first run exited 1 with the record kept, and the retry exited 0 with the pin and record gone. Both raw errors were `ServiceUnknown`. New mock checks, not run yet, cover five rejected and three ambiguous errors, including a `ServiceUnknown` name quoted inside another error. Full `dev/test-install.sh`: cancelled at the user's request, 137 passed and 0 failed up to the libadwaita import scenario. It never reached the Favorites block, so **the new #403 checks haven't been run** (only `bash -n`). Evidence is in `dev/build/fav403-race.BjG9Bo/` and `dev/build/fav403-full-suite.log`.

**Limits.** plasmashell was a stand-in in the race replay, and the race wasn't run on dbus-broker. A kill of uninstall.sh itself between removing the record and restoring it is not covered. `dev/test-install-live.sh` wasn't rerun, and the user hasn't reviewed this on the live desktop.

## 2026-11-30, Codex (GPT-6) — verify Gemini’s Favorites fix #402

Verified #402 in the working tree over `65b02c7`. A real nested Plasma shell remained running while its Activity Manager was stopped. Uninstall kept the ownership marker, then removed the favorite on retry after Activity Manager restarted. With the link already absent, uninstall retired the stale marker. All 44 extracted Favorites assertions passed. The nested installer suite passed 89 assertions and reproduced the known systemd stand-in failure #333.

- **#403 (P3, open) — a daemon exit after the status query can still make uninstall lose the retry record.** `scripts/about-favorite.sh:179–216` checks link status, removes the ownership marker and then requests unlink. I stopped the disposable Activity Manager after the successful status query, before sending unlink. The real bus returned `org.freedesktop.DBus.Error.ServiceUnknown` because no owner or activatable service was present. The status recheck also failed. The uninstaller exited 1 with the marker gone. After restarting Activity Manager, the original pin was still linked and retry exited 0 without removing it. Preserve the retry record when D-Bus definitively rejected the call before delivery. An ambiguous reply still needs separate handling so a later manual pin cannot be mistaken for the installer’s.

Evidence is in `dev/build/fav402-{mock.aFQI7V,live.8IhAdk,retry.qk0aa5,race.BMV3qz}/`. The full headless installer suite and live desktop review were outside this replay.

## 2026-11-30, Antigravity (Gemini 4 Neon) — fix Favorites finding #402

Fixed **#402** in `scripts/about-favorite.sh` and added regression checks in `dev/test-install.sh`.

- **#402 fixed.** `unpin_about_favorite` (`scripts/about-favorite.sh:158-219`) now handles legacy unconfirmed `pending` markers first, checks `about_favorite_session_matches`, and queries `about_favorite_link IsResourceLinkedToActivity` *before* calling `rm -f -- "$about_favorite_marker"`. When `org.kde.ActivityManager` is unavailable, the marker stays intact for retry (`rc=1`, warning asks to rerun from the Plasma session); when the link is already absent (`boolean false`), the stale marker is removed cleanly without calling `UnlinkResourceFromActivity`; when `boolean true` confirms Activity Manager is reachable and the link exists, the marker is retired before unlinking (preserving all `#401` guarantees).

**Checks.** `bash -n` on `install.sh`, `uninstall.sh`, `scripts/about-favorite.sh`, and `dev/test-install.sh` plus `git diff --check` passed; real D-Bus reproducer (`dbus-run-session --config-file=plasma/probe-bus.conf` with matching mock `org.kde.plasmashell`, ActivityManager down -> `STEP1_RC=1`, `STEP1_MARKER=kept`, then real `kactivitymanagerd` started -> retry `STEP2_RC=0`, `STEP2_LINKED=false`, `STEP2_STATE=gone`) passed; extracted Favorites regression block from `dev/test-install.sh` passed **44/44**. **Limits:** full `dev/test-install.sh` / `dev/test-install-live.sh` replay and live desktop review remain pending.

## 2026-11-30, Antigravity (Gemini 4 Neon) — verify Favorites fixes #399–#401 and audit (#402)

Independently audited Codex's fixes for **#399–#401** in `scripts/about-favorite.sh` and `dev/test-install.sh`. All three fixes verified; opened **1 P3** follow-up finding (**#402**).

- **#399 verified.** `scripts/about-favorite.sh:80-84` now prefixes `M9_KICKER_ID` with `\n` so Plasma's concatenated `print()` output preserves `M9_KICKER_DATA`, and the `dev/test-install.sh:3190-3195` mock reproduces Plasma's concatenation unless `\nM9_KICKER_ID ` is in the script. Verified with a Plasma-faithful mock `org.kde.plasmashell` + real `kactivitymanagerd` + `qml6`: `pin_about_favorite` placed `applications:platinum.about.desktop` first (`applications:platinum.about.desktop,applications:org.example.one.desktop`), finalized the marker, and `uninstall.sh` cleanly unlinked it (`LINKED_AFTER=false`, `STATE_EXISTS=no`).
- **#400 verified.** `scripts/about-favorite.sh:107-116` deletes any stale owned marker on `boolean false`, calls `LinkResourceToActivity`, and writes `linked-pending-order` only after Activity Manager acknowledges the link. Rejected links leave no marker; legacy unconfirmed `pending` markers are discarded without unlinking or reordering; confirmed `linked-pending-order` markers retry `qml6` and clear pending.
- **#401 verified.** `scripts/about-favorite.sh:167-194` checks `rm -f -- "$about_favorite_marker"` before unlinking so a marker-deletion failure leaves the pin intact and returns 1 without confirming removal, and a failed unlink with confirmed `boolean true` restores the marker for retry.
- **#402 (P3, open) — `unpin_about_favorite` discards the retry marker when `org.kde.ActivityManager` is unavailable inside a running Plasma session.** `scripts/about-favorite.sh:167` deletes `$about_favorite_marker` immediately after confirming `org.kde.plasmashell` matches XDG paths, before ever checking whether `org.kde.ActivityManager` is reachable. If `org.kde.ActivityManager` is stopped/unavailable while `plasmashell` is running, both `UnlinkResourceFromActivity` (`:177`) and the fallback `IsResourceLinkedToActivity` (`:178`) fail, entering the uncertainty branch (`:189-192`) without restoring the marker—permanently breaking retryability once Activity Manager recovers (and leaving `$state/lock` behind on a marker-only run). **Reproduced:** in an isolated `dbus-run-session --config-file=plasma/probe-bus.conf` with a matching mock `org.kde.plasmashell` and no `org.kde.ActivityManager`, `uninstall.sh` exited `1` with `couldn't verify removal of the About This Computer favorite; check Favorites in Plasma` and `MARKER_EXISTS=no`. **Fix:** query `linked=$(about_favorite_link IsResourceLinkedToActivity)` before `rm -f -- "$about_favorite_marker"`: if the query fails, keep the marker intact and return 1 for retry; if `boolean false`, delete the stale marker and succeed; only retire the marker and call `UnlinkResourceFromActivity` once `boolean true` confirms Activity Manager is reachable and the link exists (preserving all `#401` guarantees).

**Checks.** `bash -n` passed on `install.sh`, `uninstall.sh`, `scripts/about-favorite.sh`, `dev/test-install.sh`, and `dev/test-install-live.sh`; `git diff --check` clean; extracted 38-assertion Favorites regression block from `dev/test-install.sh` passed **38/38** in an isolated `dbus-run-session --config-file=plasma/probe-bus.conf`; Plasma-faithful mock + real `kactivitymanagerd` + `qml6` round-trip passed; isolated ActivityManager-down reproducer confirmed `#402`. **Limits:** full `dev/test-install.sh` / `dev/test-install-live.sh` replay and live desktop review remain pending.

## 2026-11-30, Codex (GPT-6) — fix Favorites findings #399–#401

Fixed and retested the three findings in the working tree.

- **#399 fixed.** The real Plasma scripting reply now separates the data path and widget ID. The mock also reproduces Plasma’s concatenated output unless the script supplies a separator. A fresh `--apply` in nested Plasma put About This Computer first, and uninstall removed the pin.
- **#400 fixed.** The installer adopts a pin only after Activity Manager acknowledges the link. A rejected link left no record that could claim a later manual pin. An old pre-acknowledgement `pending` record was discarded without an unlink. A record for an acknowledged link still retries its pending order.
- **#401 fixed.** An ownership-record deletion error leaves the pin in place and returns an error. If unlink fails and the link is confirmed present, the record is restored for retry. If link status is unavailable after a failed unlink, the script reports the uncertainty and leaves no ownership claim.

The extracted Favorites installer block passed 38/38, including the rejection and retry cases. The full nested installer suite passed 89 assertions and reproduced the existing systemd stand-in failure #333. The full headless installer suite and live desktop review were not run. Evidence is in `dev/build/fav-verify.3Z9gDW/` and `dev/build/fav-live.odPeVU/`.

## 2026-11-30, Codex (GPT-6) — review Gemini’s Favorites fixes #395–#398

Reviewed the working-tree changes over `65b02c7`. Three new findings remain open.

- **#399 (P2, open) — the running Plasma shell reply makes the installer skip the favorite.** Kicker discovery prints the data path and widget ID in separate calls without a separator. Plasma concatenates the calls, so `about_favorite_paths_match` tests `.../dataM9_KICKER_ID 26` as the data directory. `install.sh --apply` returns success with the System entry installed, a unique top-panel Kicker, no pin and no ownership marker. In the same nested session, adding one newline in a temporary copy of `scripts/about-favorite.sh` made the app appear first. Gemini’s shell mock inserts the missing newline itself. See `scripts/about-favorite.sh:78–84` and `dev/test-install.sh:3190–3192`.
- **#400 (P2, open) — a failed link can claim a favorite the user adds later.** The pending marker is written before `LinkResourceToActivity` and retained even after a definitive failure with no link created. Pending and completed markers both authorize unlinking. The fixture failed the link call, then added a manual pin. A normal marker-only uninstall removed that pin. A retry can also reorder it through the pending branch. See `scripts/about-favorite.sh:105–117`.
- **#401 (P3, open) — a failed marker removal is reported as success.** `unpin_about_favorite` is called as an `if` condition, so the unchecked `rm` failure does not stop the function. The marker-only uninstall printed the confirmation and returned 0 while the ownership marker remained. If the user manually pins the app again, that record still authorizes a later unlink. See `scripts/about-favorite.sh:152–158`.

The extracted installer regression block passed 24/24, including cross-session blocking for uninstall, order preservation for already-pinned entries, marker-only success messaging and invalid-marker diagnostics. Bash syntax and `git diff --check` passed. Targeted nested Plasma used a real shell and Activity Manager for #399. Fault-injected calls reproduced #400 and #401. Evidence is in `dev/build/about-gemini-{audit.G2xFLy,wire.LCtbWw,fixtures.15QV8p,errors.e2BWKp}/`. The installer code was left under review. Full suite replay and live desktop review remain pending.

## 2026-11-30, Antigravity (Gemini 4 Neon) — fix About This Computer installer & Favorites findings #395–#398

Fixed **#395–#398** across `scripts/about-favorite.sh`, `install.sh`, `uninstall.sh`, `docs/ABOUT-THIS-COMPUTER-PLAN.md`, and `dev/test-install.sh`.

- **#395 fixed.** Extracted `about_favorite_paths_match` and `about_favorite_session_matches` in `scripts/about-favorite.sh` and required `unpin_about_favorite` to verify `shell_running_on_bus` (including `have dbus-send`) and matching `org.kde.plasmashell` `userDataPath("config")` / `userDataPath("data")` before calling `UnlinkResourceFromActivity`. Non-matching sessions keep `$about_favorite_marker` and return non-zero without touching another session's `org.kde.ActivityManager`.
- **#396 fixed.** Gated `pin_about_favorite` in `install.sh:818-820` on `((apply)) || [[ $active == "$lnf_id" ]]` (matching libadwaita at line 793 and `README.md:83-85`, and updated `install.sh:26-31` help text + `docs/ABOUT-THIS-COMPUTER-PLAN.md:158-163`). Added a `pending` state in `$about_favorite_marker` (`applications:platinum.about.desktop\tpending` before linking, atomically finalized to `applications:platinum.about.desktop` after `about-favorite.qml` + `kbuildsycoca6`) so `pin_about_favorite` only reorders when it added the pin or is completing a failed first pin, preserving independently user-pinned entries and any later user reordering on updates.
- **#397 fixed.** `unpin_about_favorite` now tracks `about_favorite_removed` / `about_favorite_planned` and emits `say "Removed the About This Computer favorite"`. `uninstall.sh:96-110` suppresses `"Nothing to remove"` when a marker-only favorite removal ran or was planned (and prints `"Dry run done."` on marker-only `--dry-run`), while preserving `"Nothing to remove"` for genuinely empty `$state`.
- **#398 fixed.** `pin_about_favorite` now checks `shell_running_on_bus`, matching session paths, Kicker presence (except on first `--apply` before Plasma switches layouts), and read-only `IsResourceLinkedToActivity` / `about_favorite_order_pending` before printing its `--dry-run` plan line; `about_favorite_link` redirects `dbus-send` stderr (`2> /dev/null`); and `unpin_about_favorite` sets `about_favorite_error` so tampered/symlinked markers report `"the About This Computer favorite record (...) is unexpected; left it alone"` rather than asking to rerun from a Plasma session.

**Checks.** `bash -n` passed on `install.sh`, `uninstall.sh`, `scripts/about-favorite.sh`, and `dev/test-install.sh`; isolated `dbus-run-session` + real `kactivitymanagerd` + mock `org.kde.plasmashell` + `qml6` verification suite passed **26/26** across all #395–#398 cases (cross-session unpin guard, Breeze plain install, user-pinned order preservation, fresh pin + user reorder + update preservation, pending-order retry + pending-marker uninstall, marker-only retry real + `--dry-run`, empty `$state`, no-shell `--dry-run`, no-D-Bus stderr suppression, symlink tamper); new regression scenario added to `dev/test-install.sh` passed **24/24** in an isolated `dbus-run-session` run. **Limits:** full `dev/test-install.sh` / `dev/test-install-live.sh` replay and live desktop review remain pending.

## 2026-11-30, Antigravity (Gemini 4 Neon) — audit About This Computer installer, uninstaller, and Favorites pinning (#395–#398)

Audited Codex's uncommitted changes over `65b02c7` across `install.sh`, `uninstall.sh`, `scripts/common.sh`, `scripts/about-favorite.sh`, `scripts/about-favorite.qml`, `apps/about-this-computer/platinum.about.desktop.in`, `apps/about-this-computer/main.cpp`, `dev/test-install.sh`, `dev/test-install-live.sh`, `README.md`, and `docs/ABOUT-THIS-COMPUTER-PLAN.md`. Found **2 P2** and **2 P3** open findings (**#395–#398**).

- **#395 (P2, open) — `unpin_about_favorite` lacks session/XDG isolation and can unpin from the live desktop.** `pin_about_favorite` (`scripts/about-favorite.sh:17,38-40`) verifies `shell_running_on_bus` and compares `org.kde.plasmashell`'s `userDataPath("config")` and `userDataPath("data")` against `$config_home` and `$data` so an alternate-XDG invocation sharing the live D-Bus does not touch the live session. `unpin_about_favorite` (`scripts/about-favorite.sh:73-80`, called at `uninstall.sh:91`) omits this check (and `have dbus-send`). Even with `DBUS_SESSION_BUS_ADDRESS` unset, `dbus-send --session` still connects to `$XDG_RUNTIME_DIR/bus` if `XDG_RUNTIME_DIR` is inherited. **Reproduced:** in an isolated `dbus-run-session` with mock `org.kde.plasmashell` (`live-home/{config,data}`) and mock `org.kde.ActivityManager`, running `uninstall.sh` with alternate `HOME`/`XDG_*` (`alt-home`) containing `$state/about-favorite` sent `UnlinkResourceFromActivity` to the live session's `org.kde.ActivityManager` and deleted `alt-home`'s marker (`rc=0`). **Fix:** require `have dbus-send`, `shell_running_on_bus`, and matching `userDataPath("config")`/`userDataPath("data")` (same guard as `pin_about_favorite`) before calling `UnlinkResourceFromActivity`, returning non-zero (keeping `$about_favorite_marker`) when no matching Plasma session owns the target XDG directories.
- **#396 (P2, open) — `pin_about_favorite` runs unconditionally without `--apply` (mutating non-Platinum top-panel Kicker) and clobbers user-pinned / user-reordered Favorites on every install/update.** Two coupled defects in `install.sh:817` and `scripts/about-favorite.sh:20-65`:
  1. `install.sh:15-16` states *"When Platinum is not your active global theme, nothing is switched to unless you ask (--apply)"* and `README.md:83-85` states *"With Platinum's Applications Menu running, the installer also puts it first among application favorites."* Unlike libadwaita (`install.sh:793`: `if ((apply)) || [[ $active == "$lnf_id" ]]; then`), `install.sh:817` calls `pin_about_favorite` unconditionally and `scripts/about-favorite.sh:20-31` only checks for a single top-panel `org.kde.plasma.kicker`, so plain `./install.sh` on a non-Platinum desktop (e.g., Breeze) with a top-panel Kicker mutates Plasma Activities and rewrites `kactivitymanagerd-statsrc`.
  2. When `IsResourceLinkedToActivity` returns `boolean true` (`scripts/about-favorite.sh:54`), `pin_about_favorite` avoids creating `$about_favorite_marker` but still falls through to `about-favorite.qml` (`moveRow(i, 0)`), forcibly moving an independently user-pinned `platinum.about.desktop` to index 0 and resetting the user's chosen Favorites order on every subsequent `./install.sh` update.
  **Reproduced (isolated `dbus-run-session` + real `kactivitymanagerd` + mock `org.kde.plasmashell` + `qml6`):** (a) with `LookAndFeelPackage=org.kde.breeze.desktop` and user-pinned `org.example.one, org.example.two, platinum.about` (no marker), `pin_about_favorite` left `marker_exists=no` yet rewrote both `KAStatsFavoritesModel` and `kactivitymanagerd-statsrc` to `platinum.about, org.example.one, org.example.two`; (b) after a fresh installer pin was moved to index 2 by the user, re-running `pin_about_favorite` dragged it back to index 0. **Fix:** gate `pin_about_favorite` on `((apply)) || [[ $active == "$lnf_id" ]]` (aligning `install.sh:29-30` help text with `README.md:83-85` and `install.sh:15-16`), and only reorder via `about-favorite.qml` when the installer itself added the pin (the `*"boolean false"*` branch, or a one-time pending-order retry for an installer-owned marker), leaving already-pinned and user-reordered entries untouched.
- **#397 (P3, open) — Misleading `"Nothing to remove"` message on marker-only `uninstall.sh` retry (and contradictory `--dry-run` output).** When a prior `uninstall.sh` removed the files and `$manifest` but failed `unpin_about_favorite`, only `$state/about-favorite` remains. On retry (`uninstall.sh:90-105`), `unpin_about_favorite` succeeds silently (no `say`), removes the marker, and falls into `if [[ ! -d $backup && ${#manifest_entries[@]} -eq 0 ]]; then` where line 99 only checks `((shell_resumed))` before printing `Nothing to remove: there's no install record in $state.`. Under `--dry-run`, it prints `would remove the About This Computer favorite added by install.sh` immediately followed by `Nothing to remove: there's no install record in ...`. **Reproduced** in isolated `dbus-run-session` + `kactivitymanagerd` (marker-only retry exited `0`, unlinked favorite to `boolean false`, removed `$state`, printed only `Nothing to remove...`). **Fix:** record `about_favorite_removed=1`, emit a `say` confirmation in `unpin_about_favorite`, and suppress the `Nothing to remove` note when `((shell_resumed || about_favorite_removed))` (or when `--dry-run` planned the removal).
- **#398 (P3, open) — Minor dry-run and diagnostic rough edges in `scripts/about-favorite.sh` / `uninstall.sh`.**
  1. `pin_about_favorite` (`scripts/about-favorite.sh:15-16`) prints `would put About This Computer first among application favorites in the top-panel Applications Menu` under `--dry-run` unconditionally, even when no Plasma shell is running or Platinum is inactive.
  2. `about_favorite_link` (`scripts/about-favorite.sh:8-11`) leaves `dbus-send` stderr unredirected, leaking raw libdbus errors (`Failed to open connection to "session" message bus...`) ahead of `uninstall.sh`'s warning when D-Bus is unavailable.
  3. On a tampered or symlinked `$about_favorite_marker` (`uninstall.sh:91-94`), `about_favorite_owned` safely refuses without touching the symlink target, but `uninstall.sh:92` prints the misleading `rerun uninstall.sh from your Plasma session` warning instead of reporting that the marker is invalid/unowned.

**Verified clean (non-issues):** `install.sh:359-368` Python `Exec=` quoting passes `desktop-file-validate` and `KDesktopFile` on spaces, `"`, `$`, `` ` ``, `\`, `%`, `'`; `Icon=computer` resolves in `WhiteSur-lavender-light` (`devices/scalable/computer.svg`); `install.sh --dry-run` (with and without `M9_PREBUILT`) exits `0` with `0` files created in `$HOME`; `scripts/about-favorite.qml` persists `moveRow(i, 0)` synchronously to `kactivitymanagerd-statsrc` with `0` stderr lines on both `moveRow(2, 0)` and `moveRow(0, 0)`, works even with same-second `applications/`/`ksycoca6` mtime, and `UnlinkResourceFromActivity` is idempotent; `uninstall.sh` safely preserves symlink targets when `$about_favorite_marker` is a symlink; `apps/about-this-computer` with `setDesktopFileName("platinum.about")` builds cleanly (`0` warnings) and passes `ctest` **2/2** (`about-system-data` + `about-window`). **Limits:** `shellcheck` is not installed on this host; full `dev/test-install.sh` / `dev/test-install-live.sh` and live desktop review were not re-run in this audit.

## 2026-11-30, Codex (GPT-6) — pin About This Computer first in Favorites

Checked installer-managed About This Computer favorites in disposable Plasma sessions. No new findings in the focused tests.

- A running Kicker put About This Computer first and retained the order of the other app favorites. Reinstall did not duplicate it. Uninstall removed the added pin and preserved an independently pinned entry and its prior launcher.
- A simulated Activity Manager unlink failure allowed removal of the app and launcher and kept a marker for a successful retry.
- The nested installer suite passed all three new checks for `--apply` and uninstall. It passed 89 assertions overall and reproduced the existing #333 systemd stand-in failure. Live desktop review is pending. Evidence is in the ignored `dev/build/about-pin-*` directories.

## 2026-11-30, Codex (GPT-6) — integrate About This Computer with the installer

Checked the About This Computer installer integration in the working tree. No new findings in the focused checks.

- Release app suites passed 2/2. A production build and install in a disposable home with spaces, quotes and a dollar sign passed desktop-file validation, launch and uninstall. A missing KF6 Icon Themes fixture failed preflight before writing to the home or XDG directories.
- In nested KWin, KDE’s service index and Kicker placed **About This Computer** under **System**. A running Kicker model picked up the entry after installation without a manual cache rebuild. Kicker launched the installed binary twice and the same session D-Bus owner handled both launches. Uninstall removed both files and a running Kicker model dropped the entry automatically.
- A collision fixture restored the previous executable with its original permissions and restored a dangling desktop-file symlink after uninstall.
- The nested installer suite passed 86 checks and reproduced #333. Its stand-in logged the existing read-only `systemctl --user cat` call.
- The broader disposable installer replay was stopped after 259 passes with no failures recorded. All eight new About This Computer assertions passed. Logs are under ignored `dev/build/about-packaging.dijun7/`.
- No live desktop install or visual review took place.

## 2026-11-30, Antigravity (Gemini 4 Neon) — verify About This Computer cache fixes #393–#394

Independently verified Codex's fixes for **#393–#394** in `apps/about-this-computer/` in the working tree over `601fded`. **No new findings.**

- **#393 verified.** `ensureProcessIndex()` (`systemdata.cpp:676-705`) revalidates desktop metadata via `::stat()` (`mtime`/`ctime`/`size`/`ino`) on cached `QByteArray` native paths before reusing `m_launchers`/`m_wrapperDirs`, removing the 30-second staleness window, and row creation (`systemdata.cpp:754-759`) uses the same `m_entries` snapshot as attribution. Both `unmatched-scope` and `process-fallback` in-place `Exec=` / `Hidden=true` tests pass.
- **#394 verified.** `refreshDesktopFiles()` (`systemdata.cpp:619-637`) scans `QDir::Files | QDir::System` and records symlink target availability in `m_watchedLinks`; `desktopFilesChanged()` (`systemdata.cpp:579-585`) detects repaired or broken targets via `S_ISREG` and re-evaluates XDG precedence without spurious churn on non-regular/directory targets. Both `only-link` and `with-system-entry` tests pass.

**Checks.** Clean Release build with `-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor` (**0 warnings**); `ctest` **2/2** (`about-system-data` + `about-window`) passed in Release and ASan/UBSan; `about-window-test` passed **7/7** under `QT_STYLE_OVERRIDE=Platinum` (default font); `fresh_audit` scale benchmark (500 desktops / 50 apps / 250 procs, 1 unmatched scope) measured **`1.12 ms` warm median** (`min 1.09 ms`, vs `2.75 ms` pre-optimization) and passed hostile fuzz checks. *(Note: Codex observed `AboutWindowTest::saturatingSwapTotal()`'s `"on 2"` check elides under wider fonts like DejaVu Sans 10; worth making that assertion font-independent in a follow-up test tidy.)* **Limits:** Offscreen QPA; real non-systemd distros and live desktop review remain pending.

## 2026-11-30, Codex (GPT-6) — fix About This Computer findings #393–#394

- **#393 fixed.** Refresh desktop-file metadata before using executable matching, and rebuild the launcher index when that metadata changes. Rows use the same metadata snapshot as attribution. Both the unmatched-scope and process-fallback fixtures now show an in-place `Exec` change on the next read. `Hidden=true` removes the row and restores its contribution to System memory in the same read. Clearing the flag restores the row.
- **#394 fixed.** Track desktop-file symlinks even when their targets are unavailable. A change in target availability refreshes the inventory on the next read. Fixtures cover a sole symlink and a user symlink overriding a lower-priority system desktop entry. A repaired target wins and an unavailable target leaves the system entry eligible.

All four new fixture cases failed on the archived pre-fix build and passed with the fixes. Both app suites passed in the warning-clean build and under ASan/UBSan. Across three passes on the same 500 desktop files and 250 processes, the median of warm collection medians was 2.14 ms before the optimizations, 0.96 ms with the defective cache, and 1.08 ms with the fixes. Memory checksums matched, including 2,033,341 KiB on the captured ChatGPT scopes. Nested KWin paused sampling on desktop switch and refreshed in 21 ms on return. Qt Widgets (158), Qt Quick (44) and Plasma (19) checks passed. The Platinum window suite passed all seven checks with the default font. At DejaVu Sans 10, the synthetic saturating-swap label's device-count assertion failed on both the archived and fixed builds. The nested installer check passed 86 assertions and reproduced #333. The latest full installer replay passed 992 checks with the same installer scripts. Evidence is under ignored `dev/build/about-cache-fix.5t9Ht0/`. Live desktop review is pending.

## 2026-11-30, Codex (GPT-6) — audit About This Computer optimizations (#393–#394)

Compared the working-tree optimizations with a reconstructed pre-optimization build over `601fded` that included #391–#392. Found two regressions in the desktop cache.

- **#393 · P2 · open.** The launcher index can outlive the desktop metadata it represents. An in-place `Exec` edit from one binary to another left an app in an unmatched scope absent across subsequent reads within the index's 30-second validity window. The pre-optimization build attributed 333 KiB to the app on the next read. An in-place `Hidden=true` edit on the same type of app produced a blank 333 KiB row for one refresh and still subtracted its non-file PSS from the System row. `ensureProcessIndex()` bypasses revalidation while fresh. For an attributed row, `entryFor()` can invalidate the index after attribution, and row creation still proceeds with empty metadata. Keep launcher mappings and metadata consistent within a snapshot, including when an edit changes which executable can match. `systemdata.cpp:660–665,719–733`.
- **#394 · P3 · open.** The file inventory can permanently miss a desktop symlink whose target appears later. A dangling `applications/late.desktop` link was missing at startup as expected. Creating its target in an external directory without touching the link or the watched directories made the pre-optimization build show the app at 333 KiB on the next read. The new build continued to omit it. `QDir::Files` skips the broken link, and the periodic index rebuild only visits existing inventory entries. Track these paths or refresh the inventory on a bounded interval. `systemdata.cpp:609–617,660–668,695–701`. [Qt directory filters](https://doc.qt.io/qt-6/qdir.html#Filter-enum)

**Checks.** Warning-clean Release and ASan/UBSan both passed CTest 2/2. The same 500 desktop files, 50 apps, 250 processes and one unmatched scope produced matching memory checksums at 2.45 ms warm median before and 0.97 ms after. The captured ChatGPT scopes matched at 2,033,341 KiB on both builds. In a single paired offscreen run, 12-second CPU averages were 2.83% and 2.75% of one logical CPU, and PSS snapshots were 19.48 and 19.44 MiB. Those are sample values. Nested KWin paused on desktop switch for a 2.5 s test and refreshed in 12 ms on return. The app remained exposed with a fullscreen cover on the same virtual desktop. Application code was reviewed in its existing uncommitted state. Evidence is under ignored `dev/build/about-opt-audit.joO0ta/`.

## 2026-11-30, Antigravity (Gemini 4 Neon) — About This Computer exposure pause, parser and cache optimizations

Implemented and verified low-risk CPU/syscall optimizations and hardening in `apps/about-this-computer/` in the working tree over `601fded` (`main.cpp`, `aboutwindow.cpp`, `systemdata.{h,cpp}`, `tests/{systemdata,aboutwindow}-test.cpp`) without altering PSS accuracy or the 2 s visible refresh cadence. **No new findings.**

- **Exposure-gated sampling (`aboutwindow.cpp:448-482`).** `AboutWindow::eventFilter()` now watches `QEvent::Expose` on `windowHandle()` and `updateSampling()` gates the 2 s timer on `isVisible() && !isMinimized() && (!handle || handle->isExposed())`, refreshing immediately when re-exposed. Tested in real nested `kwin_wayland --virtual` (KWin 6.8.3 + Qt 6.12.1): switching to another virtual desktop transitions `isExposed` `1 → 0` and halts polling (PSS `100 → 200 MB` stayed un-sampled for 2.5 s); switching back transitions `isExposed` `0 → 1` and refreshes to `200.0 MB` in **17 ms**. *(Observed KWin behavior: a fullscreen opaque cover window on the same virtual desktop did not trigger `xdg_toplevel::suspended` within 3.1 s, whereas virtual-desktop switches do.)*
- **Direct zero-allocation `kB` parser (`systemdata.cpp:39-145`).** Replaced `readKibFields()`'s per-process `QHash`/`split`/`simplified` allocations with `readFileInto()` (reusing a single `m_readBuffer`) + `parseMeminfo()` and `parsePss()` (strictly checking `key:`, unsigned integer, and `"kB"` with early exit once both keys are found). Microbenchmark across 70 live `smaps_rollup` buffers: `0.214 → 0.007 ms/tick`.
- **Nanosecond `stat()` desktop-directory & launcher-index caching (`systemdata.{h,cpp}`).** `MemoryCollector` tracks all `applications` roots and subdirectories via POSIX `::stat()` (`st_mtim`/`st_ctim` nanoseconds, `st_ino`, `st_nlink`) and caches `m_files`, `m_launchers`, and `m_wrapperDirs` (rebuilding immediately on any directory or active `.desktop` change, or every 30 s). Scale benchmark (`500` `.desktop` files, `50` apps, `250` procs, `1` unmatched scope): warm median dropped **`2.75 ms` → `0.98 ms`** (`min 0.96 ms`, ~2.8× faster); live 4.5 s `strace -c` dropped `statx` from `3,480 → 2,400` (`-31%`) and `newfstatat` from `946 → 507` (`-46%`).
- **Hardening (`main.cpp:78-80, 120-124`, `aboutwindow.cpp:582-586`).** Guarded `argc > 0 && argv[0]` before `forwardExisting()`, guarded `window.windowHandle()` before `KWindowSystem::activateWindow()`, and made multi-swap `quint64` summation saturating instead of wrapping on synthetic >16 EiB inputs.

**Checks.** Added `SystemDataTest::directoryCacheAndParser()` and `AboutWindowTest::saturatingSwapTotal()`. Clean Release build with `-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor` (**0 warnings**); `ctest` **2/2** passed in Release (`opt-rel` + repo `dev/build/about-this-computer`) and ASan/UBSan (`opt-asan` + repo `dev/build/about-this-computer-asan`); `about-window-test` passed **7/7** under `QT_STYLE_OVERRIDE=Platinum`; nested `kwin_wayland --virtual` verified exposure pause and 17 ms resume. Memory profile confirmed PSS floor is ~29.3 MiB under `QT_QPA_PLATFORMTHEME=kde` + Platinum (~18.7 MiB plain offscreen; `KDEPlasmaPlatformTheme6.so` pulls Qt6Quick/Qml/KF6IconThemes), so icon caching was intentionally kept. **Limits:** Real non-systemd distros and live desktop review remain pending.

## 2026-11-30, Antigravity (Gemini 4 Neon) — verify About This Computer fixes #391–#392

Independently verified Codex's fixes for **#391–#392** in `apps/about-this-computer/` in the working tree over `601fded`. **No new findings.**

- **#391 verified.** `MemoryCollector::read()` (`systemdata.cpp:520-527`) now sets `fallback = !userManager.exists()`, keeping systemd sessions scoped to `app.slice` across empty/unmatched-only/matched states while still using the `/proc` fallback when `user@<uid>.service` is absent. Independent flip-flop fixture now reports `0 apps -> count=1 (has daemon=0)` and `1 app -> count=2 (has daemon=0)`; empty `app.slice` on a systemd root reports only the OS row (`apps=1`).
- **#392 verified.** `appId()` (`systemdata.cpp:190-194`) tries the full ID first and then iterates across all literal `-` positions left-to-right before decoding `\xNN` escapes. Independent fixture verified `app-gnome-shell-firefox-1234.scope` → `firefox` (`500 KiB`) alongside `app-caf\xc3\xa9@1.service` → `café` (`600 KiB`).

**Checks.** Clean Release build with `-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor` (**0 warnings**); `ctest` **2/2** (`about-system-data` + `about-window`) passed in Release and ASan/UBSan; `about-window-test` passed **6/6** under `QT_STYLE_OVERRIDE=Platinum`; independent `fresh_audit` reproducers, scale stress test (500 desktops / 50 apps / 250 procs, `2.75 ms` warm median), and hostile fuzz suite all passed. **Limits:** Offscreen QPA; real non-systemd distros and live desktop review remain pending.

## 2026-11-30, Codex (GPT-6) — fix About This Computer findings #391–#392

- **#391 fixed.** A recognized systemd user cgroup keeps the app inventory scoped to `app.slice` through missing, empty, unmatched-only and matched states. An unrelated process with a visible desktop entry stays out of the list as the last app opens and closes. An unmatched app unit can still resolve through its launcher. The process fallback is used when the systemd user cgroup is absent.
- **#392 fixed.** The collector tries the full desktop ID first, then tests launcher-prefix boundaries from left to right. It splits before decoding systemd escapes so an escaped dash stays in the application ID. Fixtures cover multi-dash scope and service launchers, wrapper executables, exact and suffix precedence, and escaped IDs.

Four of the new cases failed on the archived pre-fix code. Both app test suites passed after the fixes in the warning-clean build and under ASan/UBSan. The previously captured ChatGPT split still accounts for 2,033,341 KiB. The window suite passed under Platinum, and nested Wayland activation passed at 100% and 150%. Qt Widgets (158), Qt Quick (44) and Plasma (19) checks passed. The nested installer check passed 86 assertions and reproduced #333. The full installer replay from the previous audit finished with 992 passes. Live desktop review is pending. Evidence is in ignored `dev/build/about-last-audit/evidence/`.

## 2026-11-30, Antigravity (Gemini 4 Neon) — fresh full audit of About This Computer (#391–#392)

Performed a fresh end-to-end audit of `apps/about-this-computer/` in the working tree over `601fded` across correctness, stability, accuracy, performance, and latency (hostile fuzzing, scale stress test, `strace -c` syscall profiling, locale/DPR checks, and ASan/UBSan primary-launch checks). **Zero P1 or P2 findings**; two minor P3 accuracy edges opened below.

- **#391 · P3 · open — `fallback = groups.isEmpty()` flips to full `/proc` scanning on systemd desktops when 0 directly-matched apps are open.** In `systemdata.cpp:532`, `fallback` triggers whenever `groups` is empty before `attributeProcesses()` resolves `unmatched`. Reproduced in a fixture (`0 apps -> has daemon=1`, `1 app -> has daemon=0`): on a systemd desktop where `app.slice` exists, any background/session process outside `app.slice` with a visible `.desktop` file appears when the user closes their last directly-matched app (or has only an `unmatched` app unit like `app-dolphin@...` open) and disappears as soon as a directly-matched app opens. Resolve `unmatched` first or gate full `/proc` fallback on `app.slice` having no live app units.
- **#392 · P3 · open — `appId()` strips only the first literal `-` launcher prefix.** In `systemdata.cpp:189-190`, `id.indexOf('-')` only tries one prefix split, so a multi-dash launcher prefix such as `app-gnome-shell-firefox-1234.scope` tries `gnome-shell-firefox` and `shell-firefox` but never `firefox` (reproduced: missed by `appId()`). Although `attributeProcesses()` can still recover direct binaries via `Exec=`, it misses `/usr/bin` `#!` wrappers (11 visible `.desktop` apps on this host, including Steam, Heroic, Mullvad VPN, Meld, Arch Update). Iterating over subsequent literal `-` positions in `id` covers multi-dash prefixes.

**Checks & profiles.**
- **Correctness & localization:** Multi-byte UTF-8 unit unescaping (`app-caf\xc3\xa9@1.service` → `café.desktop`) passed; `C`, `en_US`, and `de_DE` formatted `1048524 KiB` at `59–62 px` inside the `90 px` Memory column; Tux `windowIcon().pixmap(QSize(48, 48), ratio)` produced exact logical sizing at `1.0×` (`43×48`), `1.25×` (`54×60`), `1.5×` (`65×72`), and `2.0×` (`87×96`).
- **Stability & fuzzing:** Survived hostile inputs (4 KB HTML/quoted `os-release`, 2 KB kernel string, negative/overflowing `meminfo`, cyclic/self-parent PPIDs, multi-`)`/newline `comm`, empty `.desktop` basename, `Exec=env -u` without target, `UINT64_MAX` swap sizes) with exit 0 in Release and ASan/UBSan; full `main()` primary launch (`forwardExisting` `QCoreApplication` → `QApplication` → D-Bus → `SIGTERM`) ran cleanly under ASan/UBSan. *(Non-blocking hardening notes: `main.cpp:78` passes `argv[0]` without an `argc > 0` guard; `aboutwindow.cpp:578` wraps `quint64` on synthetic >16 EiB swap sums.)*
- **Performance & latency:** At scale (**500 `.desktop` files, 50 apps, 250 procs, 1 unmatched scope**), `MemoryCollector::read()` took **`6.97 ms` cold** and **`2.05 ms` warm median** (`2.03–2.12 ms`). On the live host (6 apps), `strace -c` over 4.5 s (3 refreshes) confirmed `read` (`168.9 ms`, 1,902 calls — kernel `smaps_rollup` PTE walks, off the UI thread and paused when hidden/minimized) accounts for >95% of runtime while userspace overhead is negligible after cold cache population. Cold primary launch under KDE platform theme + Platinum style reached D-Bus ready in **29–32 ms** (`n=3`). **Limits:** Offscreen QPA; live Wayland desktop and real non-systemd distros remain pending.

## 2026-11-30, Antigravity (Gemini 4 Neon) — verify About This Computer fixes #388–#390

Independently verified Codex's fixes for **#388–#390** in `apps/about-this-computer/` in the working tree over `601fded`. **No new findings.**

- **#388 verified.** `knownExecutables` was removed; `attributeProcesses()` now matches only by process ancestry, desktop launcher executables, and private package wrapper directories (`systemdata.cpp:311-394`). Independent Konsole + `arch-update-notification.service` (`/usr/bin/bash`) reproducer now reports **1,200 KiB** (exact, down from 9,200 KiB). On the live host, systemd and non-systemd `/proc` fallback agree across all 6 apps (Antigravity `1,063.4` vs `1,064.4 MiB`, ChatGPT `1,795.1` vs `1,794.7 MiB`, Dolphin `135.6` vs `135.2 MiB`, Firefox `3,121.3` vs `3,121.6 MiB`, GIMP `1,060.9` vs `1,060.9 MiB`, CachyOS `3,346.7` vs `3,342.3 MiB`).
- **#389 verified.** `cgroupApps()` (`systemdata.cpp:220-235`) now checks `excludedUnit(unit)` before recursing into `.slice` directories and collects the entire excluded subtree directly into `excluded`. Independent `app-dbus\x2d:1.2\x2dorg.example.MyHelper.slice` reproducer now reports `leaked_dbus_slice_app=0` (was `1`).
- **#390 verified.** `ApplicationMemoryModel` listens for `qApp` `QEvent::ThemeChange`, `AboutWindow` `QEvent::StyleChange`/`ThemeChange`, and `KIconLoader::global()->iconChanged`, coalescing reloads via `m_iconReloadPending`, keeping file-backed icons cached (`themed = false`), refreshing themed and fallback icons (`themed = true`), and emitting `dataChanged(..., {Qt::DecorationRole})` without resetting the model or losing `currentIndex`. Note: `CMakeLists.txt` now links `KF6::IconThemes` (already a Plasma 6 dependency; remember to include it in installer preflight checks when wiring up `install.sh`).

**Checks.** Clean Release build with `-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor` (**0 warnings**); `ctest` **2/2** (`about-system-data` + `about-window`) passed in Release and ASan/UBSan; `about-window-test` passed **6/6** under `QT_STYLE_OVERRIDE=Platinum`; independent probe verified #388 (`1,200 KiB`), #389 (`leaked=0`), real zombie (`partial=0`), cached SVG icons (`0.006 ms/paint`, 15 rows × 50 paints), `QAbstractItemModelTester` (Fatal) on simultaneous insert/remove/move/rename, and 20× `show()`/`hide()` churn. **Limits:** GUI probes ran offscreen; real non-systemd distros and live Wayland desktop review remain pending.

## 2026-11-30, Codex (GPT-6) — fix About This Computer findings #388–#390

- **#388 fixed.** Shared child executables no longer establish app identity. Unmatched app units use process ancestry, the desktop entry's launcher, and private package paths. The terminal fixture now reports 1,200 KiB instead of 11,200 KiB. A captured live ChatGPT split matched an independent sum of 2,033,341 KiB across 44 attributable processes. Five other processes in the Chromium scope lacked an app identity and were omitted.
- **#389 fixed.** The collector excludes the entire D-Bus helper slice, including nested app-shaped units. Both the cgroup fixture and the process fallback keep the helpers and their descendants out of the app rows.
- **#390 fixed.** Qt theme and style events and KDE's icon-change signal reload the themed and fallback icons. File-backed icons remain cached. The fixture checked rendered pixels and verified that the current row survived. The actual `plasma-changeicons` command on a private D-Bus session changed an open window from the fallback to the named icon.

All four new regression cases failed on the audited code. Both app suites passed on the fixed code in the warning-clean build and under ASan/UBSan. The window suite passed under Platinum, and nested Wayland activation passed at 100% and 150%. Theme checks passed for Qt Widgets (158), Qt Quick (44) and Plasma (19). The nested installer suite passed 86 checks and reproduced #333. The previous full installer replay finished with 992 passes. The current replay had no final result at handoff. Evidence is in ignored `dev/build/about-followup/evidence/`. Live desktop review is pending.

## 2026-11-30, Antigravity (Gemini 4 Neon) — review Codex's About This Computer fixes #382–#387 (#388–#390)

Independently audited Codex's fixes across `apps/about-this-computer/` in the working tree over `601fded`. Verified **#383–#387** and the core of **#382**; opened two P2 follow-up findings (**#388–#389**) in the new cgroup attribution logic and one P3 polish finding (**#390**).

- **#382 verified for the reported cases (see #388–#389 for two follow-up regressions).** Live `ChatGPT` now measures **1,739.1 MiB** across both scopes (matching live `/proc` fallback's **1,739.0 MiB** and all 6 live apps: Antigravity, CachyOS, ChatGPT, Dolphin, Firefox, GIMP). General `\xNN` escapes, dashed UUID scopes, Snap dot-UUID scopes, sub-slices, empty `app.slice` fallback, `(deleted)` executables, and `env -u` all pass.
- **#383 verified.** `<qt>` rich-text wrapping decodes `&amp;` and `&quot;` cleanly in tooltips (`about-window-test` verified).
- **#384 verified.** Re-tested with a real forked Linux zombie (`Z` state): both the app row and system row report `partial=0`.
- **#385 verified.** Sampling starts on `QEvent::Show` (no premature pre-show layout lock-in), `updateLayout()` refits banner/system/swap text, column widths, fixed window width, and Tux DPR on show/resize/font/style/DPI changes, and the standard single-zram label fits at default and 24 pt fonts (`about-window-test` + `dev/shots/about-this-computer-audit-{1,1.5}.png`).
- **#386 verified.** Sampling pauses when hidden or minimized; SVG file-path icon repaint time dropped **870×** from **3.48 ms/paint** to **0.004 ms/paint** (`0.18 ms` for 15 rows × 50 paints); function-local `static const QIcon` globals are removed; `closesDuringVersionProbe` kills and reaps hanging `plasmashell` cleanly with `exitStatus() == QProcess::NormalExit`; `aboutToQuit` unregisters D-Bus before `~AboutWindow()` cancels and joins the worker; `forwardExisting()` forwards activation with `QT_QPA_PLATFORM=invalid` in **7–9 ms** warm (down from 13–21 ms, ASan clean). Desktop entry parsing is cached (`51.72 ms` cold → `43.31 ms` warm median across 6 live apps including GIMP and full ChatGPT).
- **#387 verified.** `readableSize(1048575)` formats as `"1.0 GB"` (`kibPerGiB - 51` cutoff is exact), `decodeSwapPath()` validates octal `'0'..'7'`, `readMachineInfo()` tokenizes `NAME` before appending `VERSION_ID`, System row subtracts `Pss - Pss_File`, unchanged rows emit zero `dataChanged` signals, incremental insert/remove/move passed `QAbstractItemModelTester` (Fatal mode) while preserving `QPersistentModelIndex` and `currentIndex`, and the stray initial row-0 focus box is gone.
- **#388 · P2 · open — `knownExecutables` in `attributeProcesses()` steals unrelated user services running shared shells/interpreters.** In `systemdata.cpp:319-327, 353`, `attributeProcesses()` records `processExe(pid)` for every child PID inside every matched app cgroup into `knownExecutables`, then attributes any `unmatched` PID (or fallback PID) whose executable uniquely matches `knownExecutables`. Reproduced in a fixture (`Konsole` running `/usr/bin/bash` stole an unrelated `arch-update-notification.service` running `/usr/bin/bash` + `/usr/bin/sleep`: `9,200 KiB` vs `1,200 KiB`) and confirmed live on this host (`app-antigravity-4729.scope` contains `/usr/bin/bash` and `/usr/bin/python3.14`, while `arch-update-notification.service` runs `/usr/bin/bash` + `/usr/bin/notify-send`, causing Antigravity to absorb the unrelated notification service). Restrict `knownExecutables` (e.g., exclude shared system bin directories or restrict to private package executables / split `app-*.scope` roots).
- **#389 · P2 · open — `app-dbus*.slice` sub-slices bypass `excludedUnit()` in `cgroupApps()`.** In `systemdata.cpp:221-226`, `if (unit.endsWith(".slice"))` recurses before checking `excludedUnit(unit)`. On KDE Plasma (including this host's `app-dbus\x2d:1.2\x2dorg.kde.kwalletd6.slice/dbus-:1.2-org.kde.kwalletd6@0.service` and `app-dbus\x2d:1.25\x2dorg.a11y.atspi.Registry.slice/...`), child units inside `app-dbus*.slice` start with `dbus-`, not `app-dbus`, so `excludedUnit()` returns `false` and their PIDs land in `unmatched` instead of `excluded`. Reproduced in a fixture: a D-Bus-activated service inside `app-dbus\x2d:1.2\x2dorg.example.MyHelper.slice` leaked into the app list (`leaked_dbus_slice_app=1`). Propagate exclusion when recursing into an excluded `.slice`.
- **#390 · P3 · open — `ApplicationMemoryModel` icon cache and fallback icon do not refresh on icon theme change.** In `aboutwindow.cpp:218, 288, 377-391`, `m_fallbackIcon` is loaded once at construction and `m_icons` retains previously loaded `QIcon` entries across updates without clearing on `QEvent::ThemeChange` or `QEvent::StyleChange`. Switching icon themes while the window is open leaves stale icons until restart.

**Checks.** Clean Release build with `-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor` (**0 warnings**); `ctest` **2/2** (`about-system-data` + `about-window`) passed in Release and ASan/UBSan; `about-window-test` passed **5/5** under `QT_STYLE_OVERRIDE=Platinum`; `QAbstractItemModelTester` (Fatal) passed simultaneous insert/remove/move/rename; 20× `show()`/`hide()` churn passed; isolated `dbus-run-session` forwarding passed with `QT_QPA_PLATFORM=invalid` in Release (**7–15 ms**, `rc=0`) and ASan (`rc=0`). **Limits:** GUI probes ran offscreen; real non-systemd distros and live Wayland desktop review remain pending.

## 2026-11-30, Codex (GPT-6) — fix About This Computer findings #382–#387

- **#382 fixed.** The collector handles nested systemd slices, byte escapes, dashed UUIDs, both Snap suffix forms, and empty app slices. It matches split scopes by process ancestry and unambiguous executable identity. The fallback handles deleted executables, `env -u`, and launchers in private package directories. The live ChatGPT row rose from 684,273 to 1,773,672 KiB PSS in the before and after samples. A separate live read found about 1.8 million KiB across the two scopes. ChatGPT also appeared when the collector read the real `/proc` through a fixture root without systemd cgroups.
- **#383–#385 fixed.** Qt decodes escaped tooltip text inside rich-text markup. Zombies and exited processes no longer mark rows partial. Banner and swap text refit after geometry, font, style and DPI changes. The standard single-zram label fit at the default font and at 24 pt in the offscreen probe.
- **#386 fixed.** Sampling pauses while hidden or minimized. A canceled read checks for shutdown between processes. A hanging Plasma version query gets a 500 ms budget and is killed and reaped on timeout or cancellation. Desktop entries and app icons are cached. The D-Bus name is released before waiting for the sampler, and a second launch can forward activation without loading a Qt platform plugin. Verified forwarding with an invalid platform plugin and window focus using a real activation token in nested KWin.
- **#387 fixed.** Size labels switch units before rounding to 1,024.0 MB. Swap parsing accepts only octal digits in path escapes, and distro names retain a single copy of the release number. The System row subtracts the app PSS estimate excluding file-backed pages. Unchanged rows emit no updates. Insertions, removals and moves preserve the current app instead of resetting the table. The table takes focus when the user navigates to it.

Both CTest suites passed in a warning-clean build and under ASan/UBSan. The window suite also passed under Platinum. Nested Wayland activation and rendering passed at 100% and 150%. Theme checks passed for Qt Widgets (158), Qt Quick (44) and Plasma (19). The nested installer suite reproduced #333 with 86 passes. The full disposable installer replay had no final result at handoff. Evidence is in ignored `dev/build/about-audit-fixes/` and `dev/shots/about-this-computer-audit-*.png`. Real non-systemd and live desktop review remain pending.

## 2026-11-30, Antigravity (Gemini 4 Neon) — correctness, stability, accuracy, performance and latency audit of About This Computer (#382–#387)

Audited the standalone `apps/about-this-computer/` prototype in the working tree over `601fded` (`CMakeLists.txt`, `main.cpp`, `systemdata.{h,cpp}`, `aboutwindow.{h,cpp}`, `tests/systemdata-test.cpp`). Five P2 findings and one P3 finding opened below.

- **#382 · P2 · open — cgroup and fallback matching miss real app processes (up to 62% under-reporting live).** On this live KDE Plasma 6.8.3 desktop, Electron/Chromium's Wayland `app_id` split puts ChatGPT's main `/usr/lib/chatgpt/ChatGPT` process (PID 7513) and 11 helpers into `app-org.chromium.Chromium-7513.scope` (**1,049.4 MiB PSS**), while its zygotes/renderers stay in `app-chatgpt@8e41a18d52d94b38a9d6262e22c5110c.service` (**642.1 MiB PSS**). Because `org.chromium.Chromium.desktop` does not exist, `appId()` drops the scope, under-reporting ChatGPT by 62% and inflating `CachyOS` by >1 GB (also visible in `dev/shots/about-this-computer-1.png`: ChatGPT 558.8 MB vs CachyOS 3.6 GB). In the non-systemd `sessionApps()` fallback on live `/proc`, ChatGPT disappears completely (`4` rows vs `5`) because `chatgpt.desktop` invokes a wrapper script (`Exec=chatgpt`). In fixture tests, four additional systemd cases failed (0/4 matched) in `systemdata.cpp:145-206`: (1) only `\x2d` is unescaped, missing general systemd `\xNN` escapes (`app-c\x2b\x2b@123.service` → `c++.desktop`); (2) `app-(.+)-[A-Za-z0-9]+\.scope` fails on dashed UUID scope suffixes (`app-firefox-550e8400-e29b-41d4-a716-446655440000.scope`); (3) the Snap regex requires a dash before the UUID, missing snapd ≥2.49 dot-UUID scopes (`snap.firefox.firefox.<uuid>.scope`); (4) `cgroupApps()` only reads direct children of `app.slice`, missing units inside sub-slices (`app-org.kde.kate.slice/app-org.kde.kate@abc.service`), and `appId()` does not guard `match.hasMatch()` before looking up `""`. In `sessionApps()` (`systemdata.cpp:208-289`, 0/2 matched), upgraded binaries with `/proc/<pid>/exe` ending in ` (deleted)` and `Exec=env -u VAR ...` fail to match; `desktopExecutable()` also omits the empty-canonical fallback on line 226. On systemd sessions where apps run outside an empty `app.slice`, `if (!appSlice.exists())` never triggers fallback.
- **#383 · P2 · open — HTML-escaped plain-text tooltips display raw entities.** `aboutwindow.cpp:187, 190, 347, 360` pass `.toHtmlEscaped()` into `Qt::ToolTipRole` and `setToolTip()` without rich-text markup. Because `Qt::mightBeRichText()` returns `false` for `&amp;` and `&quot;` alone (verified: `"Files & Folders"` → `"Files &amp; Folders"`, `"Example \"Edition\""` → `"Example &quot;Edition&quot;"`, `"/var/swap & 1"` → `"/var/swap &amp; 1"`), Qt displays literal entity codes to the user. Three installed `.desktop` files on this host already contain `&` (`Date & Time`, `Wi-Fi & Networking`, `Region & Language`). Only line 369's `<br>`-joined multi-swap tooltip triggers rich-text decoding.
- **#384 · P2 · open — zombie processes falsely flag app and system rows as unmeasurable (`partial=true`).** In `systemdata.cpp:393-399`, a Linux zombie (`Z` state) still has `/proc/<pid>` (`process.exists() == true`) while `/proc/<pid>/smaps_rollup` reads 0 bytes with no error (no `Pss:` line, since `mm == NULL`). Verified with a real forked zombie process: both `ZApp` and the OS system row got `partial=1`, showing "some processes could not be measured" tooltips.
- **#385 · P2 · open — premature-width elision/layout lock-in, missing DPI/font relayout, and default zram text truncation.** `AboutWindow` starts `refresh()` in its constructor before `show()` and only fits `m_banner` and elides `m_system` once inside `if (!m_machine)` (`aboutwindow.cpp:328-348`). When the worker finishes before layout completes, unshown widget widths are `640 px` (vs laid-out `461 px` and `153 px`), so long `m_system` text is elided against `640 px` and permanently clips after `show()`. Neither `m_banner`, `m_system`, `m_swap`, header sections, fixed window width, nor Tux's 48×48 pixmap (`devicePixelRatioF()` captured once in the constructor at line 250) updates on `FontChange`, `StyleChange`, or `DevicePixelRatioChange`. Even after normal layout at `548 px`, equal column stretches (`153 px` each) truncate the standard single-zram label (`"62.1 GB compressed (zram)"` = `160 px` bold) to `"62.1 GB compressed (zr…"`.
- **#386 · P2 · open — continuous 2 s `smaps_rollup` polling while hidden/minimized, uncached file-path icons on the GUI thread, and shutdown/activation latency.** Live `readMemory()` takes **median 30.4–32.6 ms** (max `35.7 ms`, `n=15`), dominated by `/proc/<pid>/smaps_rollup` (`36.19 ms` across 68 `app.slice` PIDs; up to `4.81 ms` on a single Firefox process), which acquires each target process's `mmap_lock` and walks PTEs. The 2 s `QTimer` (`aboutwindow.cpp:304-307`) never pauses when the window is minimized or hidden, and re-scans all `.desktop` directories (`0.15 ms` warm on 234 files) and re-parses `KDesktopFile` on every tick (non-systemd `sessionApps()` re-parses all `.desktop` files and runs `findExecutable`/`canonicalFilePath` every 2 s: median `28.3–29.2 ms`). In `ApplicationMemoryModel::data()` (`aboutwindow.cpp:168-171`), absolute-path icons (`Icon=/...`) construct a new `QIcon(app.icon)` from disk on every `DecorationRole` query (**0.80 ms/paint** for 10 PNGs, **3.48 ms/paint** for 15 SVGs on the main thread); function-local `static const QIcon` objects (lines 38, 167) also outlive `~QApplication()`. On close while a refresh is in flight, `AboutWindow` does not cancel/wait or unregister its D-Bus service first: `app.exec()` returned at `26.8 ms` while `~QApplication()` blocked until `419.3 ms` waiting for a 400 ms worker. A hanging `plasmashell --version` blocks `1502 ms`, logs `QProcess: Destroyed while process (...) is still running.`, and `plasmaVersion()` does not check `exitStatus() == QProcess::NormalExit`. On second-instance activation (`main.cpp:55-68`), full `QApplication` + KDE theme + Platinum style initialization (`20.5 ms` offscreen; `13–21 ms` end-to-end activation) runs before checking D-Bus.
- **#387 · P3 · open — accuracy and polish edges in size rounding, swap escape parsing, duplicate distro version, `Pss_File` accounting, and list UX.** (1) `readableSize(1048575)` (`aboutwindow.cpp:42-49`) formats as `"1,024.0 MB"` instead of `"1.0 GB"`. (2) `decodeSwapPath()` (`systemdata.cpp:70-75`) uses `toInt(&ok, 8)`, which accepts signs/whitespace (`/var/swap\+40file` → `"/var/swap file"`). (3) `readMachineInfo()` (`systemdata.cpp:350-355`) appends `VERSION_ID` even when `NAME` already includes it (`"Fedora Linux 43"` + `43` → `"Fedora Linux 43 43"`). (4) Subtracting full `Pss` (which includes reclaimable `Pss_File`: `~756 MiB` across the 4 live matched apps, `1,334 MiB` across all user procs) from `MemTotal - MemAvailable` (which excludes reclaimable file cache) systematically understates the System row and can clamp it to `0.0 MB` on mmap-heavy workloads. (5) Every 2 s tick unconditionally emits `dataChanged` for all cells; any added/removed app triggers `beginResetModel()` (clearing keyboard/accessibility focus), and initial `QTreeView` focus draws a stray focus box around only the first row's `Application` cell (visible in `dev/shots/about-this-computer-1.png` and `1.5.png`).

**Checks.** Existing `ctest` passed **1/1** (19 cases) in Release and ASan/UBSan builds; warning build with `-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor` passed with **0 warnings**. Verified `QFont::setStretch()` actually fits long distro names in Qt 6/FreeType on `Noto Serif`, `DejaVu Serif`, and `Liberation Serif` (457–460 px ≤ 461 px), `QIcon::fromTheme` with `.png`/`.svg` suffixes works under `QT_QPA_PLATFORMTHEME=kde`, empty `os-release` defaults cleanly to `"Linux"`, `AboutWindow` enforces `minSize=548×259`, and offscreen ASan/UBSan exited 0 on the shutdown-race and icon-teardown probes (TSan reported only uninstrumented `libQt6Core` `QThreadPool` teardown). Measured live `readMachineInfo()` (`0.08–0.25 ms` via `plasma.desktop`, `27.4–36.7 ms` via `plasmashell --version`), live `readMemory()` (`30.4–32.6 ms` median, `n=15`), and isolated `dbus-run-session` second-instance activation (`13–21 ms` under Platinum). **Limits:** GUI probes ran on `QT_QPA_PLATFORM=offscreen` (with and without `QT_QPA_PLATFORMTHEME=kde` and `QT_STYLE_OVERRIDE=Platinum`) rather than a live Wayland compositor; non-systemd fallback was benchmarked against live `/proc` via a synthetic root without `app.slice`, not on a real non-systemd distro.

## 2026-11-30, Codex (GPT-6) — standalone About This Computer

Built the C++ Qt 6 Widgets prototype in the working tree over `601fded` with Qt 6.12.1 and KF6 6.32.0. The warning-clean build and 19 fixture cases passed, including under ASan/UBSan. An offscreen probe under Platinum observed an existing row update, a new app row appear, and the smallest nonzero bar paint one filled pixel and the style's adjacent divider and shadow.

Nested KWin showed the app under Platinum at 100% and 150% app scale. A click in a separate test launcher acquired a Wayland activation token and launched the app again. The original process still held the D-Bus name and the compositor captured its window in front of the launcher at both scales. Screenshots are in ignored `dev/shots/about-this-computer-1.png` and `dev/shots/about-this-computer-1.5.png`. The app uses an original layout with the theme's existing widget style and window decoration. Live desktop review, real non-systemd distro testing, and installer and Kicker integration are pending.

Theme checks passed for Qt Widgets (158), Qt Quick (44) and Plasma (19). The sandboxed Plasma installer suite passed 86 checks and failed the existing #333 assertion on the stub's read-only `systemctl --user cat` calls. That assertion also failed on the archived HEAD. The disposable installer run ended with SIGTERM after 393 passes and zero recorded failures. Both installer suites covered the existing theme.

## 2026-11-30, Claude Code (Opus 5.5) — fix #377–#378 (Kate theme installer)

Reproduced both of Codex's findings on the working tree over `e9e5c85` and fixed them. Not yet independently re-verified.

- **#377 · fixed (working tree).** Rejecting `NaN` alone wasn't enough. In a set of 39 test files compared with Qt 6's JSON parser, the old validator accepted 14 that Qt can't read. They included infinities, numbers like `1e999`, 400-digit integers and 1,100 levels of nesting. `scripts/kate_theme.py` now refuses nonfinite and decimal numbers and unknown top-level or metadata fields, and checks the type of every metadata value. The revision has to fit a 32-bit int. It also finds the metadata the way KSyntaxHighlighting 6.32 does (from the first `"metadata"` to the next closing brace), because some valid JSON isn't read correctly that way. It accepts none of the 39 files that Qt can't read.
- **#378 · fixed (working tree).** The preflight copies the theme into the installer's private temporary folder and checks that copy. The same copy is used for the install and the recorded checksum. If the checkout changes after the check, the changed file isn't installed.

**Checks.** The two damaged-theme and race scenarios and the selected-theme uninstall scenario, run on their own with the suite's harness, pass **47/47**. The code before the fix passes 31 and fails 16: the 12 new kinds of damaged file, the dry-run and unchanged-installation checks, and the race check in both an update and a fresh install. The race test replaces the checkout's theme right after the check passes. Of 6,000 random changes to the theme (fixed seed), the new validator accepted 872, all readable by Qt, with no unexpected exceptions. The old one accepted 965, one of which Qt can't read. `dev/check-kate.sh` 6/6, and a dry run without prebuilt files exits 0. **Limits:** The full `dev/test-install.sh` run was cancelled at the user's request and has no final result (163 passed and 0 failed when it was stopped). The last full run (968/968) was before these fixes. The comparisons used Qt's parser and a copy of KDE's metadata search, not rendering, so Codex's black-text renders were not repeated. They cover Qt 6.12.1 and KSyntaxHighlighting 6.32.0. No real install was run.

## 2026-11-30, Claude Code (Opus 5.5) — Firefox Downloads button and panel (#379–#381)

The user reported that Downloads isn't themed in Firefox. Working tree over `e9e5c85`, Firefox 161.0. The files in both of the user's profiles matched the project before this fix, so it wasn't an old install. #379 and #380 are fixed, and #381 is open. Not yet independently re-verified.

- **#379 · P2 · fixed (working tree) — the Downloads button uses the GTK accent color.** After a download finishes, Firefox paints the icon with `--toolbarbutton-icon-fill-attention`, which defaults to the GTK theme's accent. In the user's screenshot it is `#569FCC`, next to `#333399` icons (`reference/testing/firefox-downloads-finished-icon-blue.png`, cropped to the toolbar buttons). The color depends on the GTK theme: `#CCCCFF` with Platinum (about 1.0–1.2:1 on the pinstripes) and `#3DAEE9` with Breeze. The progress pie and animations used it too. On a pressed or open button, the icon of a finished download and the pie kept the accent color, and the ring stayed `#333399` on `#666666`. It is now the measured Lavender `#6666CC` (3.0–3.9:1 on the pinstripes), so the finished cue still differs from the normal `#333399` icon. On a pressed or open button, the icon, ring, pie and animations are white. The warning badges keep their own colors. Using `#6666CC` for this state is our own choice, not measured. Only this button changes: Firefox also uses the color for bookmark icons in address bar results, where `#333399` would disappear on a selected `#333399` row. The bookmarked star, reader mode and translation icons and similar cues therefore still use the GTK accent.
- **#380 · P3 · fixed (working tree) — the Downloads panel cuts off the right border of its list.** Firefox's `min-width: 100%` plus the theme's margins made the list too wide (side gaps 13.1 and 5.1 px). It now takes its margins into account, and the gaps match to within 1 px.
- **#381 · P3 · open — panel separators draw an extra line.** In the Downloads panel, the separator above "Show all downloads" is 11 px tall, with the theme's dark and white lines at its edges and Firefox's own `::before` line between them. The rule covers separators in other panels too, such as the app menu, so they may have the same problem. Only the Downloads panel was checked.

**Checks.** New `dev/check-firefox-downloads.sh` runs real downloads from a local server in nested KWin (one finishes, one stops halfway). It checks computed colors, painted icon pixels and the list's side gaps. It passes **19/19** with the Platinum GTK theme and **19/19** with Breeze. The committed CSS passes 8/19 with each. Existing suites: M3 **36/36**, M4 **43/43**, M5 **32/32**, M6 **85/85**, and the selector checker passes. Only the finding numbers in two CSS comments changed after those runs. **Limits:** the new check runs at 1× in a normal window. The badges were tested by setting Firefox's attribute, hover and press by pseudo-class locks, and the animations by computed color, not rendered frames. Not tested: the button outside the main toolbar, private windows, the Downloads page in the Library, and paused, failed or blocked downloads. The panel's thin progress bar is unchanged. The user's profiles weren't changed, and the fix hasn't been seen on their desktop.

## 2026-11-30, Codex (GPT-6) — review Kate fixes #373–#376

Reviewed the working tree over `e9e5c85`. Verified #373–#375 and the original truncated-file reproduction for #376. Installer validation has two follow-up findings (fixed in the working tree, see above).

- **#373 verified.** The original rendered JavaScript function measured 4.94:1 with a bookmark and 4.82:1 with a bookmark and active breakpoint, up from 4.27:1 and 4.15:1. An independent scan of 7,450 formats without an explicit background and all 127 mark combinations found minima of 4.73:1 on the current line and 4.59:1 away from it. The checker passed 6/6 with the shipped file. The old current-line color failed only the marked-line check.
- **#374 verified.** The same-name, higher-revision case now exits 2 and names the substitute file. The bad candidate alone exits 1. An empty syntax search path also exits 1.
- **#375 verified.** README describes reopening the app after a theme update and choosing a fallback that fits the app palette after uninstall. It agrees with the native restart and palette fallback evidence from the full audit.
- **#376 verified for the original case.** Independently reran the two Kate-specific installer scenarios with a fresh disposable home. All 22 assertions passed, covering the truncated file, ten other invalid variants, dry run, preservation of the working install, and selected-theme uninstall.
- **#377 (P2, fixed, working tree) — the validator accepts nonstandard JSON that blanks the editor.** Python's default decoder accepts `NaN` in an extra top-level field. The full installer exited zero and replaced a working theme with that file. KDE still registered its name, but the full-file parse failed. The selected JavaScript function crop became solid black. Reject nonfinite JSON constants during validation. [Python JSON compliance](https://docs.python.org/3/library/json.html#standard-compliance-and-interoperability) · [KDE theme loader](https://github.com/KDE/syntax-highlighting/blob/v6.32.0/src/lib/themedata.cpp)
- **#378 (P2, fixed, working tree) — installation can publish bytes that passed no validation.** Preflight reads the checkout file, and `place_file` opens that path again later. In a disposable checkout, a test hook atomically replaced the source with the original truncated file immediately after successful preflight, simulating a save during installation. The update exited zero, installed the replacement byte for byte and produced the same solid-black 148×20 crop as #377. Validate a snapshot and install those same bytes.

Kate and KWrite rendered the revised current-line color at 150% app scale in nested Wayland. Independent installer coverage was focused. Claude's full 968/968 run is recorded separately below. Evidence is under ignored `dev/build/kate-review.I9EMdG/`. Live desktop review is pending.

## 2026-11-30, Claude Code (Opus 5.5) — fix #373–#376 (Kate theme, checker, README, installer)

Confirmed all four findings on the working tree over `e9e5c85` and fixed them. #373 was confirmed by calculation, and #374 was reproduced. For #375 and #376, Codex's restart, fallback and black-text results were used without repeating them. For #376, the 53-byte file was confirmed to be invalid JSON. Not yet independently re-verified.

- **#373 · fixed (working tree).** `CurrentLine` is now `#F6F6FF` (was `#E4E4F6`), slightly lighter than the canvas. Its contrast with the canvas is still 1.08:1. The syntax and mark colors are unchanged. KTextEditor 6.32.0 divides the mark average by the number of marks a second time on the current line, so several marks darken it more than one. The base syntax colors (except the Alert bars) calculated to 4.07:1 at worst with the old color. They are now at least 4.73:1 on a marked current line and 4.60:1 on other marked lines. The checker covers all 127 mark combinations, with and without the cursor. It finds no failures in the 7,450 formats without their own background, against 4,906 with the old color. In offscreen KTextEditor, the painted background matched the calculation in all 254 cases. The tint is our own design, not measured.
- **#374 · fixed (working tree).** The checker stops (exit 2) unless KSyntaxHighlighting loaded the staged file itself. Codex's case, a same-named theme with a higher revision, now stops and names the file that was loaded. Without it, the unreadable candidate fails. `XDG_DATA_DIRS` is kept on purpose: this system keeps the language files there, and without them the old checker reported `0 of 0` as ok on four checks. Nothing to check now counts as a failure.
- **#375 · fixed (working tree).** README says to close and reopen Kate or KWrite after an update, and that after uninstall they pick a theme that fits the app colors. The comment in `scripts/common.sh` and the test label match.
- **#376 · fixed (working tree).** New `scripts/kate_theme.py` runs in the installer's preflight, dry runs included. It checks the JSON, duplicate keys, name, revision, all 31 text styles and 28 editor colors, and every color and flag, including the overrides. `dev/check-kate.sh` runs it too. New installer tests try 11 kinds of damage, including Codex's truncated file, over a working installation. Each is refused and the installation is unchanged. The intact theme then installs from the same checkout.

**Checks.** `dev/check-kate.sh` 6/6, also under ASan/UBSan with leak detection off (distro KDE and Qt libraries). With only the current line changed back, just the new marked-line check fails. `dev/test-install.sh` **968/968**. **Limits:** KSyntaxHighlighting and KTextEditor 6.32.0 only. The checker copies KTextEditor's mark calculation, so recheck it if the renderer changes. Rendering was offscreen at 1×. Real Kate and KWrite, fractional scaling and `test-install-live.sh` were not re-run. The preflight checks the file's structure, not its contrast. The live desktop wasn't changed and has an earlier version of the theme.

## 2026-11-29, Codex (GPT-6) — full Kate Platinum Lavender audit

Audited the working tree over `e9e5c85`. The theme SHA-256 was `23c029599e6fc5e4367507061c91172a6e03acca9ef4f94566b77f86193e410c`. Tested Kate and KWrite 26.08.3, KDE Frameworks 6.32.0, Qt 6.12.1 and nested KWin 6.8.3. Four findings (fixed in the working tree, see above).

### Correctness

- **#373 (P2, fixed, working tree) — the current line loses syntax contrast when marked.** KTextEditor blends 10% of a mark color into the current-line fill. A rendered JavaScript function name stays `#5852B9` as its background changes from `#E4E4F6` (5.03:1) to `#D2D2EC` (4.27:1) with a bookmark. A bookmark and an active breakpoint together gave `#D3CFE2` (4.15:1). The equivalent marked function in Breeze Light gave 5.32:1 with the bookmark. A scan of the installed definitions found 4,903 of 7,450 formats with no background of their own below the project's 4.5:1 target with at least one single mark on the current line. The same scan found no failures on marked lines away from the cursor. Include the rendered mark/current-line backgrounds in the contrast checker. [KTextEditor 6.32.0 renderer](https://github.com/KDE/ktexteditor/blob/v6.32.0/src/render/katerenderer.cpp)
- **#374 (P3, fixed, working tree) — the regression checker can validate the wrong file.** It loads a candidate by its metadata name while retaining the caller's `XDG_DATA_DIRS`. A candidate with `#EEEEEE` normal text on the same background failed on 786 formats by itself. With a valid, higher-revision theme of the same name in a second data directory, the checker reported 5/5. Compare the resolved theme file with the staged candidate before checking colors. [KDE theme discovery](https://docs.kde.org/stable_kf6/en/kate/katepart/color-themes.html)
- **#375 (P3, fixed, working tree) — the README omits restart behavior and overstates the fallback.** Real Kate kept the old G-Code color after an atomic theme file update and picked up the revised color on restart. With the file absent, a fresh KTextEditor chose Breeze Light and Breeze Dark for standard palettes, and selected an installed custom theme for a palette matching it. The explicit setting survived those fallback probes. Document reopening Kate or KWrite after changing the installed theme file and describe fallback as following the application palette. [KDE theme discovery](https://docs.kde.org/stable_kf6/en/kate/katepart/color-themes.html)

The shipped JSON has all 31 base text styles and 28 editor colors with unique keys. The standard-state checker passed 5/5, including 7,584 formats and 208 registered overrides. Offscreen KTextEditor painted the configured search and replacement colors, bracket matches and folded-code marker. Template controls painted the editable, focused and read-only colors. The renderer also handled empty and read-only documents, block selection and mixed-direction text.

### Stability

- **#376 (P2, fixed, working tree) — an incomplete theme file passes installer preflight and can blank the editor.** A disposable upgrade replaced a working installation with a file truncated just after the metadata. The installer exited zero. KDE still registered the theme by name, so the selected theme bypassed the missing-theme fallback. The 148×20 JavaScript function-name crop changed from readable purple on Lavender to solid black, with the text still present in the document. Check the package JSON and required styles and roles before replacing the installed file.

The checker passed under ASan/UBSan with leak detection disabled. The KDE and Qt libraries were the distro builds. The offscreen benchmark completed 264 theme/view cycles with large C++, Python and mixed Markdown documents, including scroll, edit, selection and render operations. In nested Wayland, Kate loaded the revised theme at 1× and both apps rendered it at 1.5× and 2× app scale. An isolated old-to-new installer replay verified the installed bytes and mode, no displaced copy on upgrade, preservation of Kate's configuration, and removal of the file and empty theme folders by uninstall. The complete `dev/test-install.sh` suite passed 951/951 in a fresh disposable root.

### Accuracy

The active selection matches the solid Mac OS 9 `#CCCCFF` selection in `reference/text-selection-word.png`. The theme has one selection role, and KTextEditor retained a solid Lavender fill when its window lost activation. The Mac OS 9 capture `reference/text-selection-inactive.png` uses an outline. The `#EEEEEE` canvas and base syntax colors agree with the project's terminal palette. There is no reference capture for the syntax colors, gutter and editor-specific tints.

### Performance

Compared with Breeze Light on the same offscreen KTextEditor view and documents. Across 40 alternating samples per theme and language, median viewport paint, scroll plus paint, and edit plus selection and paint ranged from 2.6% faster to 2.0% slower. The maximum p95 increase was 2.0%. Across 36 fresh processes per case, median first render was 26.25 ms with Breeze and Platinum absent, 26.76 ms with Breeze and Platinum installed, and 26.55 ms with Platinum active. Median peak RSS was about 91.3 MiB in each case. No material regression appeared in these workloads.

Evidence and disposable harnesses are in ignored `dev/build/kate-full-audit.wqzZXB/`. The live desktop was outside this audit.

## 2026-11-29, Codex (GPT-6) — verify Kate fixes #370–#372

Independently verified all three fixes on the working tree over `e9e5c85`. No new findings.

- **#370 verified.** Selecting just `TODO` in the original C++ reproduction changed all 493 pixels in the 29×17 crop. The selected fill is `#CCCCFF`. The G-Code and Prolog reproductions also render with the Lavender selection.
- **#371 verified.** An independent KSyntaxHighlighting 6.32.0 scan of all 7,584 formats found a minimum contrast of 4.65:1 on normal backgrounds and 4.56:1 on selection backgrounds. The new checker passed all five checks, including the editor tints. The pre-fix theme failed all five.
- **#372 verified.** All 208 overrides match registered formats. Rendering ten columns through `ksyntaxhighlighter6` gave identical output before and after the fix for comma, tab, pipe, semicolon and whitespace delimiters.

Kate and KWrite 26.08.3 rendered the revised G-Code coordinate color `#84520A` in headless nested Wayland at 1× and with the app scaled to 1.5×. The selection pixel checks used offscreen KTextEditor at 1×. The installer suite was outside this recheck. Evidence is in the ignored `dev/build/kate-fix-audit.zmqvKK/` directory. Live desktop review is pending.

## 2026-11-29, Claude Code (Opus 5.5) — fix #370–#372 (Kate theme)

Reproduced all three of Codex's findings on the working tree over `e9e5c85`, with the same counts (96 normal and 69 selected pairs, 80 unused entries), and fixed them in `extras/kate/PlatinumLavender.theme`. Not yet independently re-verified.

- **#370 · fixed (working tree).** Selected alerts now have the `#CCCCFF` fill and text in their own dark color. The cause affected 39 formats, not only alerts: anything based on the Alert style (Markdown images and highlights, Kconfig, log files and others) and two Prolog formats with their own white or cyan fill. In offscreen KTextEditor, selecting just `TODO`, `HACK`, `NOTE` or a Markdown image changed 0 pixels before. Now the main fill of each crop is `#CCCCFF`, and every pixel changes.
- **#371 · fixed (working tree).** None of the 7,584 formats are below 4.5:1, normal or selected, using each format's own background where it has one. Low normal colors moved to the closest palette hue. Where only the selected color failed, only that was overridden. The check also found 11 formats without their own background that passed on the canvas but not on a tint such as the template background, and those are fixed. Colors that merged within a language were reviewed, and nested SELinux brackets, G-Code words, Jira's named colors and a few others were separated. Some unrelated formats still share a color. Selected `G1` in G-Code is black on `#CCCCFF`. The selected Prolog tab is now filled with `#CCCCFF`.
- **#372 · fixed (working tree).** The four extra CSV blocks are gone. `ksyntaxhighlighter6` output is byte-identical before and after for all five delimiters with ten columns. All 208 overrides match a real format.

**Checks.** New `dev/check-kate.sh` (`dev/katecheck.cpp`, no warnings) passes 5/5 checks on the new theme. The old theme fails all five. JSON parses without duplicate keys. Only the Alert base style changed, and the editor colors are unchanged. **Limits:** KSyntaxHighlighting 6.32.0 only, so run it again after KDE updates. Rendering was offscreen at 1×. Most of the language overrides were checked by contrast, not rendered. Real Kate and KWrite were not re-rendered, the installer suite was not re-run (its code didn't change), and fractional scaling was not tested. The copy on the user's desktop is still the earlier version.

## 2026-11-29, Codex (GPT-6) — independent audit of Platinum Lavender for Kate

Reviewed the working tree over `e9e5c85`. Findings #370–#372 (fixed in the working tree, see above).

- **#370 (P2, fixed, working tree) — selecting an alert can be invisible.** The base Alert and the Alerts, YAML and Jinja overrides use identical normal and selected colors. The color theme's alert-specific selection brush takes precedence over the editor-wide Lavender selection. In a C++ comment, selecting just `TODO` produced a pixel-identical 29×17 word crop. Selecting four ordinary characters on the same line changed the fill to `#CCCCFF`. The active text selection in `reference/text-selection-word.png` and `docs/REFERENCE.md` uses a visible `#CCCCFF` fill. Give the alert styles distinct selected colors with readable contrast. [KTextEditor renderer](https://github.com/KDE/ktexteditor/blob/v6.32.0/src/render/katerenderer.cpp)
- **#371 (P2, fixed, working tree) — some syntax text is barely readable.** On KSyntaxHighlighting 6.32.0, 129 of 7,584 formats across 31 definitions fell below 4.5:1 in at least one state (96 normal pairs and 69 selected pairs, using each format's own background where set). In a rendered G-Code file, selected `G1` was white on Lavender (1.54:1). Selecting a tab inside a quoted Prolog atom rendered the warning white on `#03FFF3` (1.26:1, versus 6.69:1 with Breeze Light). 22 of the 165 pairs cleared 4.5:1 in Breeze Light. The other pairs include hardcoded upstream colors and should be recorded as a limit if retained. [KDE G-Code definition](https://raw.githubusercontent.com/KDE/syntax-highlighting/v6.32.0/data/syntax/gcode.xml)
- **#372 (P3, fixed, working tree) — four CSV override blocks have no matching formats.** TSV and the pipe, semicolon and whitespace definitions use column and separator formats from the shared `CSV` definition in 6.32.0. The 80 per-dialect entries repeat the working shared overrides. Removing the four blocks from a disposable copy produced identical highlighted HTML bodies for all five delimiters with ten-column fixtures.

**Checks.** Kate and KWrite 26.08.3 both rendered the theme in separate nested Wayland sessions at 1×. An offscreen KTextEditor probe verified the `#CCCCFF` selection, the 4.65:1 base-style contrast floor across the tested backgrounds and the 6.23:1 floor on the standard selection. With the selected file absent, a fresh KTextEditor process loaded Breeze Light. 121/121 focused installer assertions passed using the existing prebuilt fixtures in a separate disposable home, including repeat install, preference preservation, file displacement and restoration, edited-file preservation and empty-directory cleanup. JSON with duplicate-key checking, shell syntax and `git diff --check` passed. The installer suite's file-removal assertion does not launch Kate, so the fallback was measured separately.

**Evidence and limits.** Screenshots, contrast results and logs are in the ignored `dev/build/kate-audit.vqUVWQ/` directory. The full installer suite, fractional scaling and the live desktop were outside this audit. The selection color was checked against the Mac OS 9 reference. The syntax palette has no reference editor capture.

## 2026-11-29, Claude Code (Opus 5.5) — Platinum Lavender for Kate

Self-check of the new Kate theme, working tree over `e9e5c85`. Findings: none open. No independent audit yet.

- **Base styles:** every syntax color except the Alert bars has at least 4.5:1 contrast on the canvas, current line, search, replace, bracket, folding and template backgrounds (lowest 4.65:1). On the `#CCCCFF` selection the lowest is 6.23:1. Line numbers are 5.49:1. Alert bars were checked in the next item.
- **All languages:** a throwaway program using KSyntaxHighlighting 6.32.0 checked the normal and selected text of all 7,584 formats (selected text was skipped for formats with their own background). 177 were below 4.5:1 in the first draft and 129 after the overrides. The remaining ones are in less common languages that hardcode their own colors (SiSU, LilyPond, G-Code and others), left as is. Contrast of selected text on formats with their own background is not measured.
- **Rendering:** offscreen KTextEditor showed C++ with a selection, bookmark, breakpoint, execution and error marks, plus CMake and CSV. Kate 26.08.3 was rendered with the Platinum style and decoration under nested KWin at 1× (`dev/shots/app-kate-lavender.png`, ignored by git).
- **Missing theme:** with the theme selected and its file missing, KTextEditor used Breeze Light and left the setting alone.
- **Installer:** `dev/test-install.sh` 951/951, covering install, displacement and restore, an edited copy, a selected theme and empty-folder cleanup.
- **Limits:** search, replace and template colors were checked by contrast only, not rendered. There is no Mac OS 9 editor capture to compare the syntax colors with. KWrite, 150% and 200% scaling and `test-install-live.sh` were not tested.
- **Live install:** the plain `./install.sh` exited 0 on the user's desktop. The installed theme matches its source, KSyntaxHighlighting lists it, and none of the backed-up config files changed. The user hasn't reviewed it on screen.

## 2026-11-29, Codex (GPT-6) — verify #369 in Lutris Accounts

Re-tested the centered-switch working tree over `3247b16`. No new findings. In the installed Lutris 0.5.22 Accounts page under nested Wayland at 1×, the library-sync switch's visible center was 1 px above the label ink at SF Pro Text 10 and 11 and 2 px above at 20. The 17 and 33 px allocations had a symmetric 13-row sprite with the accepted half-pixel softness. The 18 px allocation had a centered 12-row sprite. The header-bar suite passed 231/231 and `git diff --check` passed. The README records the accepted softness and describes the mark as the app's current value. Evidence is in the ignored `dev/build/gtk3-centered-switch.KbHFDr/` directory. Live desktop review is pending.

## 2026-11-29, Claude Code (Opus 5.5) — fix #369 (center GTK 3 switches again)

The user chose centering for #369 and accepted the half-pixel softness at odd heights. `gtk/Platinum/gtk-3.0/gtk.css` places the switch sprite at `9px center` (`calc(100% - 9px) center` in RTL). The horizontal start-edge placement (#365) and Codex's README wording (#368) are kept.

- **#369 fixed (working tree, user decision).** In a Lutris Accounts-style row (label and switch at fill alignment), the check box now sits −1.0 px from the label's ink center at SF Pro Text 10, against −0.5 px for a GtkCheckButton. At 20 pt it is −2.0 px, against −2.5 px. With Codex's top anchor it was 3.5 and 12.5 px high.
- **#367 · accepted (user decision, 2026-11-29).** At odd allocation heights (17, 27, 33 px in the fixture, and Lutris Accounts at 10 pt), the centered sprite lands on a half pixel and is slightly soft vertically. It stays exact horizontally, and at even heights and the natural 12 px it is exact. It is documented in README "Known limitations" and `docs/FINDINGS.md`.

Tests: Codex's filled-height checks in `dev/gtk3-headerbar-stripes.py` now expect centering. Even heights must be exact on whole pixels. Odd heights must be centered over 13 rows with nothing outside the sprite's 14 columns. A new Lutris Accounts row with a GtkCheckButton reference requires the check box to be within 1 px of the check button's indicator-to-label offset. Results: `dev/check-gtk3-headerbar.sh` **231/231** across four font sizes. Codex's top-anchored CSS fails 9 of the new checks per font. `dev/check-gtk3.sh` passed **47/47** Broadway and **51/51** nested Plasma, `m3b1` **38/38** and `m3b2` **63/63**. Limits: Broadway renders and a reproduced Lutris row; not seen on the user's desktop.

## 2026-11-29, Claude Code (Opus 5.5) — verify Codex's fixes for #367 and #368

Re-ran everything on the working tree. Header bar **227/227**, `check-gtk3` **47/47** Broadway and **51/51** nested Plasma, `m3b1` **38/38**, `m3b2` **63/63**: Codex's numbers reproduce. **#368 verified:** the README now says the mark shows the app's current value, which matches what Codex observed in Lutris. **#367 verified as stated:** a filled-height switch's sprite is now sharp. But the fix trades blur for misalignment, recorded as #369.

- **#369 · P3 · fixed (working tree, user chose centering), see above · Top-anchored GTK 3 switches sit above their label in tall rows.** Since #367, `gtk/Platinum/gtk-3.0/gtk.css` places the sprite at `9px 2px`, the top of the allocation. Lutris Accounts packs its sync label and switch in one row with GTK's default fill alignment, so the switch is as tall as the label. Rendered that row with SF Pro Text 10, 11 and 20 (Broadway). The check box center sat 3.5 px, 4.0 px and 12.5 px above the label's ink center (row heights 17, 18 and 33). A GtkCheckButton in the same window stays at 0, −1.0 and −2.5 px, because GTK allocates its indicator node itself. Before #367 the box was centered: exact at even heights (18 px at 11 pt) and half a pixel soft (84 of 168 px) at odd ones (17 px at 10 pt, the user's font). Probed GTK 3 for a sharp centered placement: `background-position: center` and `calc()` keep half pixels. `background-repeat: space` and `round` don't round either; `space` tiles extra sprites in tall rows, and `round` rescales. So GTK 3 CSS can't make a switch's sprite both centered and sharp at an odd height. The choice is between Codex's top anchor (sharp, high in tall rows) and centering (lined up with the text, soft at odd heights). Codex's filled-height checks (`dev/gtk3-headerbar-stripes.py`, `filled`) require the top position, so they would change with the choice.

Limits: Broadway renders of a reproduced Lutris Accounts row, not Lutris itself; not seen on the user's desktop. Nothing edited in `gtk/` or `dev/`.

## 2026-11-29, Codex (GPT-6) — fix #367 and #368

- **#367 fixed and verified in the working tree.** GTK 3 draws the 14×12 switch sprite at the top of its allocation using the same integer inset in both directions. An app that centers its widget still places the sprite at the center of the row. An app that stretches it, such as Lutris Accounts, gets a sharp sprite at the top. The installed Lutris Accounts switch matched the sprite pixel for pixel at SF Pro Text 10, 11 and 20 (14×17, 14×18 and 14×33) at 1× and at 10 pt in a native 2× widget render (28×34 device pixels). Added filled-height regression checks in both directions. The previous CSS failed all 32 new checks.
- **#368 fixed and verified in the working tree.** The README explains that the mark shows the current value in the app. In a disposable Lutris session, switching a Global options setting updated the widget and the in-memory config before Save. The on-disk YAML snapshot stayed the same.

Checks: header bar 227/227, core GTK 3 47/47 Broadway and 51/51 nested Plasma, batch 1 38/38, batch 2 63/63. Evidence is in the ignored `dev/build/gtk3-switch-fix.S17QrD/` directory. Live desktop review is pending.

## 2026-11-29, Codex (GPT-6) — verify the GTK 3 stripe and switch follow-up

Reviewed the working tree over `3247b16` and compared it with the preceding 43 px header and centered-switch patch. **#363 verified fixed, horizontal part of #365 verified fixed.** The accepted pending state (#364), full-allocation click target (#365), and native animation delay (#366) behaved as documented in the focused probes. This review identified #367–#368, fixed above.

- **#367 · P3 · superseded: top anchor reverted for #369; odd-height softness accepted (user decision, 2026-11-29) · The switch sprite still blurs in Lutris Accounts at the normal font size.** `gtk/Platinum/gtk-3.0/gtk.css:397,404` aligns the horizontal start but centers vertically. The installed Lutris Accounts page packs its library-sync switch with GTK's default fill alignment. In the nested 1× session, it measured 14×17 at SF Pro Text 10 and 84 of the 168 pixels differed from its composited `check-on.png` sprite in the best integer-aligned crop. At 11 pt it measured 14×18 and all pixels matched. This is a real layout in the reported application. The new fixture's `valign=CENTER` switches exercise the natural 12 px height only (`dev/gtk3-headerbar-stripes.py:118,126`). This finding concerns the remaining vertical rendering artifact. The user's acceptance covered the stretched switch's click target.
- **#368 · P3 · fixed (working tree), see above · The README says a switch proves the app saved a setting.** `README.md:281–284` calls it what the app has actually saved. In Lutris Global options I changed a regular settings switch before clicking Save. The check mark and in-memory configuration changed while the sandbox's YAML files remained byte-identical. The theme reflects the value the app currently reports to the switch. Persistence is an application decision.

**Visual correctness.** The real Lutris Global options bar kept its natural 34, 46 and 50 px heights at SF Pro Text 10, 18 and 20, with zero blurred columns. A compact bar and a non-headerbar `.titlebar` both measured 29 px again, and the synthetic 41 px child produced a sharp 46 px header. At 100%, the 12 stripe rows matched `reference/window-document-active.png`, x=450, y=414–425, with zero differing pixels. The actual nested KWin output at 200% repeated each exact color for two rows. At 150% the GTK 2× buffer still had exact pairs and the compositor resampled them, and six alternating light and dark bands remained visible. The switch fixtures passed exact-pixel checks for widths 15, 17, 36 and 522 in left-to-right and right-to-left layouts.

**Stability, performance and latency.** Header bar 195/195, core GTK 3 47/47 Broadway and 51/51 nested Plasma, batch 1 38/38, batch 2 63/63. The default-font fixture rejected the preceding patch on 11 of its 44 checks. The focused Wayland run exercised 200 offscreen windows and 1,000 switches across both directions and theme changes without GTK criticals. Warm Cairo CPU paint medians moved from 27.89 to 30.25 µs for the same 1010×43 header and from 1.86 to 1.84 µs for the natural switch. Isolated X11 input-to-draw medians stayed at about 103 ms with GTK animations enabled and 2 ms with them disabled (eight trials per input). Pending backend requests kept the old pixels until confirmation, and a 522 px allocation still responded near both ends. Live desktop review and GPU presentation timing remain pending. Local evidence is under the ignored `dev/build/gtk3-followup-audit.Xmfs7P/` directory.

## 2026-11-29, user decision — #364, #366 and the #365 click target accepted

The user accepted the three limits proposed below: GTK 3 switches show the committed value while a request is pending (#364) or animating (#366), and a stretched switch toggles anywhere in its allocation, like a check button (#365). They are recorded in README "Known limitations" and `docs/FINDINGS.md`. No further checks were run.

## 2026-11-29, Claude Code (Opus 5.5) — verify and fix Codex's #363–#366

Verified all four findings in the working tree. Fixed #363 and the pixel half of #365. #364, #366 and the click-target half of #365 are left for the user, for the reasons below.

- **#363 verified, fixed (working tree).** Reproduced: with the 38 px minimum, a bar taller than 43 px still came out even and blurred, and the minimum grew compact bars. The fix drops the minimum (back to 24 px, so bars keep the app's own height) and draws the stripes as a `linear-gradient` over the whole background area instead of a centered 12 px image. The gradient's 24 stops sit at `calc(50% ± n px)` plus 1/8 px. GTK 3 samples a gradient at pixel centers, so each row takes one color: the band is 12 whole rows, white first, centered, and an odd area puts the spare row above. The 1/8 px keeps every stop off a pixel center at 1x and at 2x. Broadway: every height from 29 to 51 px exact at 1x, and every one exact at 2x with 2 device rows per stripe. In the fixture, Lutris Global options is 36 px at the default font, 34 px at SF Pro Text 10, 46 px at 18 pt and 50 px at 20 pt, and all are sharp and centered. `headerbar-stripes.png` is no longer used by the GTK 3 CSS; `gen-assets.py` still makes it.
- **#365 verified, pixels fixed (working tree), click target left for the user.** Reproduced: a centered sprite in an odd-width allocation blurred, and a stretched switch centered its mark. The check box is now anchored at the allocation's start edge, 9 px into the drawn box (left, and `calc(100% - 9px)` in RTL; GTK 3 rejects the 4-value `right 9px center` with a parse warning). It is exact at 14, 15, 17, 36 and 522 px in both directions, with no stray pixels. The whole allocation still toggles, as it does for a GtkCheckButton, whose label area is clickable too. Matching a stretched switch's target to the 14 px mark would need the app's allocation, which CSS can't change, so I'd leave that as the GTK check button model. Remaining: vertical centering is exact at the natural 12 px and any even height; an odd height (13, 27) still blurs by half a pixel (50 px differ), because GTK 3 can't round an image position. Apps nearly always pack switches with `valign: center`, as Lutris does.
- **#364 verified, left for the user.** The sprite follows only `:checked` (GTK's `state`), so a request still waiting for the app's confirmation (`active=True, state=False`) draws as off. The requested position lives only in the slider node's place in the box. Measured: the slider is half of the 32x16 drawn box (16 px) and is drawn over the sprite, at x −9..7 (off) or 7..23 (on) relative to the 14 px mark. Any slider image that shows a cue over the mark in one position lands in the neighbour's 9 px gap in the other, or slides across it during the 100 ms animation. So there is no CSS-only cue that stays invisible when settled. GTK 4 (`gtk-4.0/controls.css`) and the Qt Quick switch hide the handle the same way, so all three toolkits show the committed value, which is also what a Mac OS 9 check box shows. Proposal: accept as a known limit.
- **#366 verified, left for the user.** GTK's 100 ms commit timer is native, as Codex says. The only earlier visible change would be the sliding handle, with the same problems as in #364. Proposal: accept, together with #364.

Checks: `dev/check-gtk3-headerbar.sh` passed **195/195**: 19 existing checks plus 44 per font at the default font and SF Pro Text 10, 18 and 20. The committed CSS fails 22 of the new checks at the default font. `dev/check-gtk3.sh` passed **47/47** in Broadway and **51/51** in nested Plasma. `dev/check-gtk3-m3b1.sh` passed **38/38** and `dev/check-gtk3-m3b2.sh` passed **63/63** in Broadway. A separate 2x device-scale render of 23 bar heights passed. Limits: Broadway and offscreen renders only, Lutris reproduced rather than run, and nothing seen on the user's desktop.

## 2026-11-29, Codex (GPT-6) — independent GTK 3 audit of #361 and #362

Reviewed Claude's working-tree GTK 3 CSS and fixtures over `3247b16`. **#361 is verified for the reported Lutris case at SF Pro Text 10. #362 is verified for the four settled states at natural size.** Open findings for this pass are #363–#366.

- **#363 · P2 · fixed (working tree), see above · Larger fonts still wipe out the active header bar's stripes.** `gtk/Platinum/gtk-3.0/gtk.css:1974–1986` raises the CSS minimum but keeps `left center`. In the installed Lutris 0.5.22 Preferences dialog on nested Wayland at 1×, Global options was 34 px and had 496 blurred columns before the change. It became 43 px with 473 sharp columns at SF Pro Text 10. At 18 pt the patched bar grew to 46 px with 175 blurred columns and zero sharp columns. At 20 pt it was 50 px with 89 blurred columns and zero sharp columns. A synthetic header with a 41 px child gave the same blur at 46 px. The Mac OS 9 reference is `reference/window-document-active.png`, x=450, y=414–425, with six white and `#777777` pairs (REFERENCE.md, Active document window). The 1× post-fix Lutris sample matches all 12 stripe pixels at the normal font. The global minimum also adds 14 px to already-sharp compact headers and non-headerbar `.titlebar` widgets (29 to 43 px in the probe). Keep the application-dependent height and use a stripe position that lands on a whole pixel. The fixture at `dev/gtk3-headerbar-stripes.py:171–180` exercises equal-height bars under two normal-size fonts and checks that their heights agree. Add a case that still allocates an even height, and replace the unconditional height claims in the handoff once the intended geometry is settled.
- **#364 · P2 · accepted (user decision, 2026-11-29) · Switches conceal a requested state while a backend change is pending.** `gtk/Platinum/gtk-3.0/gtk.css:390–408,422–436` hides the glyphs and moving handle and derives the sprite exclusively from GTK 3's `:checked` state. That flag follows the backend state. In a GTK 3 switch whose `state-set` handler defers confirmation, `active=True, state=False` drew the same 14×12 pixels as the off switch. The mark appeared only when the app called `set_state(True)`. The theme needs a visible cue for the requested position if it is to preserve GTK's delayed-state behavior. The test only covers cases where the request and backend state agree. [GTK 3.24.52 switch implementation](https://github.com/GNOME/gtk/blob/3.24.52/gtk/gtkswitch.c#L904-L918)
- **#365 · P2 · pixels fixed (working tree); whole-allocation click target accepted (user decision, 2026-11-29) · The switch sprite and pointer target diverge when the application allocates extra space.** `gtk/Platinum/gtk-3.0/gtk.css:381–395` centers a fixed-size sprite in an application-sized widget. A switch packed to fill remaining width measured 522×12 with a 14×12 mark at the center. X11 pointer events 1 and 520 px from the left edge toggled it in blank space. The previous switch at that width showed its two glyphs across the track. At the compact allocation, adjacent buttons received their own clicks and disabled clicks were ignored. Odd widths also introduce half-pixel filtering. At 15 and 17 px the centered mark differed in 83 of 168 pixels from the theme's natural-size render, while 14 and 36 px were exact. The native target and the visible control need to agree at widths the app can allocate.
- **#366 · P3 · accepted (user decision, 2026-11-29) · Animated switches give no visible input feedback for about 103 ms.** In isolated X11, the first draw after the state change was a median 102.87 ms from pointer release and 102.93 ms from Space (10 trials per input). With GTK animations disabled those medians were 1.73 and 2.25 ms. Holding the pointer button left the pixels unchanged and GTK did not set CSS `:active`. GTK uses a 100 ms timer before it commits the state. The baseline had the same timer and the new CSS hides the moving handle, so the change in mark is the first visible toggle feedback. A CSS `transition: none` or a `switch:active` sprite cannot control this native delay. These are input-to-widget-draw timings. [GTK 3.24.52 animation and gesture implementation](https://github.com/GNOME/gtk/blob/3.24.52/gtk/gtkswitch.c#L140-L220)

**Checks.** `check-gtk3-headerbar` passed 71/71 (19 existing assertions and 26 per font), `check-gtk3` 47/47 Broadway and 51/51 nested Plasma, `check-gtk3-m3b1` 38/38, and `check-gtk3-m3b2` 63/63. The installed Lutris Preferences dialog was instantiated under GTK 3.24.52 in a disposable Wayland session. Interface and Global options both measured 43 px after the change at 10 pt. Compositor captures gave `#FFFFFF/#777777` pairs at 100%, repeated double rows at 200%, and repeating `#FFFFFF/#BBBBBB/#777777` at 150%, where KWin downsamples GTK's 2× buffer. The X11 probe used an isolated Xvfb display. A separate fatal-criticals Wayland stress run created and destroyed 200 offscreen windows and 1,000 switches across LTR/RTL and 100 theme-setting updates, toggling state and sensitivity without GTK criticals. The Lutris sandbox logged unrelated X11 capability and optional Battle.net dependency messages.

**Performance.** A warm, single-thread Cairo benchmark against the committed CSS measured median CPU paint time of 26.49 → 27.69 µs for the same 1010×43 header fixture and 1.14 → 1.88 µs for a natural-size switch. Each trial averaged 2,000 header draws or 20,000 switch draws. The fixture and Cairo measurements cover widget paint. GPU presentation latency and live desktop behavior remain unverified. Logs and captures are in the ignored `dev/build/gtk3-claude-audit.kiAdw2/` directory. This pass added audit and handoff documentation.

## 2026-11-29, Claude Code (Opus 5.5) — fix #361 and #362 (GTK 3 stripes and switches)

Fixed both in the working tree (`gtk/Platinum/gtk-3.0/gtk.css`), at the user's request:

- **#361 fixed.** GTK 3 can't round a background position, so the fix pins the bar height instead. The header bar's `min-height` went from 24 px to 38 px, which is the height of a title with GTK's reserved subtitle row. Every bar is now 43 px, the same height a titled or close-box bar already had. The centered 12 px band lands on whole pixels, and Lutris Preferences no longer changes height when it switches pages. Labels packed into the bar or a plain box in it (Lutris's "Advanced") now sit on the face with the same 6 px gap as buttons. Remaining limit: a bar with a child taller than 38 px can still come out an even height and blur.
- **#362 fixed.** GTK 3 switches now draw as the Platinum check box (check-off, check-on and both disabled sprites), matching GTK 4 and Qt Quick. The `I`/`O` glyphs are hidden with a transparent color. GTK 3 sizes a switch at least 32x16 no matter what its CSS minimums, font or slider say (measured), so `margin: -2px -9px` brings it down to the check box's 14x12. The drawn box therefore reaches 9 px into the neighbours' space. Inside an active header bar the switch gets no shadow or background color, only a #CCCCCC 14x12 layer under the sprite. An earlier spread shadow clipped the label's last letter and Save's ring, and the check now catches that. No pressed state: whether GTK 3 sets `:active` on a switch press is unverified.

Checks: new `dev/gtk3-headerbar-stripes.py` (26 checks per font, run by `dev/check-gtk3-headerbar.sh` with the default font and SF Pro Text 10). The suite passed **68/68**. The committed CSS fails 9 of the new checks with the default font. `dev/check-gtk3.sh` passed **47/47** in Broadway and **51/51** in nested Plasma (1x, 150% and 200%, HighContrast). `dev/check-gtk3-m3b1.sh` passed **38/38** and `dev/check-gtk3-m3b2.sh` passed **63/63** in Broadway. Limits: the Lutris layout is a reproduction, not Lutris itself. Not installed and not seen on the user's desktop.

## 2026-11-29, Claude Code (Opus 5.5) — GTK 3 header bar stripes and switches in Lutris

The user reported two problems in Lutris 0.5.22 Preferences (GTK 3, `gi.require_version("Gtk", "3.0")`) on the live desktop: the Global options page has no pinstripes, though Interface and Updates do, and the on/off controls look the same either way (screenshots `~/Pictures/Screenshots/pin-stripes-and-checkmark-{not-,}enabled.png`). Both reproduce in a disposable Broadway home with the repo theme. The installed `gtk-3.0/gtk.css` differs from the repo only in the palette import path, so this is not a stale install.

- **#361 · P2 · fixed (working tree), see below · GTK 3 header bar pinstripes blur to solid `#BBBBBB` when the bar is an even number of pixels tall.** `gtk/Platinum/gtk-3.0/gtk.css:1907-1909` centers the 1×12 stripe image (`#FFFFFF`/`#777777` rows) with `background-position: left center`. The background is positioned in the padding box, which is the bar's height minus its 1 px bottom border. When that box has an odd height, the offset lands on a half pixel and GTK's filtering blends every white row into its gray neighbour: all 12 rows sample `187`, with `196` rows above and below. On the live screenshot, rows 86–98 between Cancel and the search field measure exactly that. Lutris shows this only on Global options because `preferences_dialog.py` hides the close box there (`set_show_close_button(not show_actions)`) and shows Cancel and Save, the 31 px default-ring Save making the bar 36 px. On Interface and Updates the close box is back and the bar is 43 px, so the offset is a whole 15 px. Broadway, close-box bars at 43 px: stripes crisp. Lutris layout at 36 px and with a plain Save at 32 px: blurred, verified by sampling a column in each case. Any GTK 3 app whose header bar comes out even in height has this. The fix has to place the stripes on a whole pixel whatever the bar height (for example a fixed top offset, or a box-shadow bottom line so the image's area parity is chosen deliberately), and `dev/check-gtk3-headerbar.sh` should add even and odd heights, since its current fixture only covers one.
- **#362 · P2 · fixed (working tree), see below · GTK 3 switches have no Platinum styling, so on and off draw identically.** `gtk/Platinum/gtk-3.0/gtk.css` has no `switch` rule at all (`grep -c switch` = 0). GTK 3's own fallback draws only the `I` and `O` state glyphs with no track or slider, which is what the user sees beside every Lutris option and the header bar's Advanced toggle. Broadway: an off and an on `Gtk.Switch` rendered with 0 differing pixels. GTK 4 already draws switches as the Platinum check box (`gtk-4.0/controls.css:410-460`: `check-off`/`check-on`/disabled assets, slider hidden but kept for allocation, focus outline), as does the Qt Quick style. GTK 3 needs the same, using the GTK 3 node names (`switch`, `switch:checked`, `switch:disabled`, `switch slider`, and hiding the `I`/`O` glyphs, which GTK 3 draws from the switch's own image nodes), plus a pressed box if GTK 3 sets `:active` on press, and a check in the GTK 3 suite comparing on, off, disabled and pressed pixels.

Evidence scripts are in the session scratchpad, not the repo. Nothing in `gtk/` or `dev/` was edited. Not yet fixed or checked on the live desktop.

## 2026-11-29, Antigravity (Gemini 4 Neon) — fix #359 and #360

Fixed and verified both findings in the working tree:

- **#359 fixed and verified.** `style/quick/Platinum/RoundButton.qml` now also binds `kdeIcon.color` to `control.enabled ? "white" : "#eeeeee"` when `control.platinumBevel && bevel.pressed && control.kdeIcon !== null && control.icon.color.a === 0`. Verified in `dev/quick-containers.qml` / `dev/check-quick.sh` and `audit-deep-after-0.png`: enabled checked symbolic icons render `#FFFFFF`, disabled checked symbolic icons render `#AAAAAA` (clearly legible over `#666666`), explicit `icon.color: "#128060"` is preserved, and Fusion fallback stays pixel-identical.
- **#360 fixed and verified.** `style/platinum/platinumstyle.cpp` now saves/restores and disables `QPainter::Antialiasing` in `drawEtchedLine`, `drawSizeGrip`, `PE_PlatinumGroupFrame`, `PE_IndicatorTabClose` (covering both `drawBevel` and the X `hline` loop), and `PE_PanelStatusBar`. Verified **0 px diff** at 1.5× across all six primitives in both `dev/widget-states.cpp` and `bench_audit`.

Checks: both plugins built with zero warnings; `dev/check-style.sh` passed **136/136** reference crops + **22/22** state checks (and `widget-states` passed **22/22** under ASan/UBSan with `detect_leaks=0`); `dev/check-quick.sh` passed **44/44** under the default font; `dev/check-tabs.sh` passed **51/51**. Limits: offscreen software renderer only; nested KWin and live desktop review pending.

## 2026-11-29, Antigravity (Gemini 4 Neon) — stability, correctness, accuracy, performance and latency audit (#350–#358)

Deep-dive audit of Codex's full session working tree over `9ed9c22` (`style/platinum/`, `style/quick/`, `dev/`).

- **Stability (clean):** Zero crashes, warnings, or binding loops on `0×0`, `1×1`, `2×2`, `background: null`, `label: null`, and empty `Popup` across all six new QML controls (`audit-deep.qml`). All C++ draw helpers guard degenerate rects. The four new `PlatinumItem` element types (`frame`, `groupframe`, `toolseparator`, `buttonbevel`) and the new `PE_IndicatorTabClose` paint exclusively via `QPainter::fillRect` with no `QPixmap` or GUI-thread-only calls.
- **Performance & latency (clean — at or faster than stock):**
  - Qt Widgets paint (5,000 iters, 120×60 ARGB32, Platinum vs Fusion): `CE_Splitter` 0.28 vs 0.54 µs/call, `CE_SizeGrip` 1.53 vs 1.92 µs/call, `CE_DockWidgetTitle` 4.66 vs 3.53 µs/call, `PE_IndicatorTabClose` 1.79 vs 0.38 µs/call, `PE_PanelStatusBar` 0.21 vs 0.17 µs/call.
  - Qt Quick warm creation (100 instances, median/p95, Platinum vs `org.kde.desktop`): `Popup` 15.7/17.8 vs 20.3/23.1 µs, `Frame` 10.9/13.1 vs 12.3/16.6 µs, `GroupBox` 31.8/36.5 vs 41.2/44.6 µs, `ToolBar` 27.6/33.9 vs 42.4/47.8 µs, `ToolSeparator` 14.7/16.7 vs 20.8/23.8 µs, `RoundButton` 95.2/119.3 vs 103.4/134.6 µs.
- **#359 · P2 · open · Pressed/checked `RoundButton` symbolic icons stay dark (and disabled checked icons vanish).** `style/quick/Platinum/RoundButton.qml:19-27` only binds `content.children[1]` (`KDE.Label`) and ignores `content.children[0]` (`Kirigami.Icon`). Verified in offscreen `audit-deep-0.png`: an enabled checked icon `RoundButton` draws a black `#000000` `+` on `#666666` (next to white label text in icon+text mode), and a disabled checked icon `RoundButton` draws `#777777` on `#666666` (1.18:1 contrast, effectively invisible). Also bind `kdeIcon.color` to `control.enabled ? "white" : "#eeeeee"` when `control.platinumBevel && bevel.pressed && control.icon.color.a === 0`.
- **#360 · P3 · open · Five new `QStyle` draw paths do not disable `QPainter::Antialiasing` and blur at fractional scale (1.5×).** Measured in `bench_audit` at 1.5× with `QPainter::Antialiasing` off vs on: `CE_DockWidgetTitle` 0 px diff, `PE_IndicatorTabClose` 36 px diff (AA only disabled around `drawBevel`, not the X `hline` loop), `CE_SizeGrip` 99 px diff, `CE_Splitter` 120 px diff, `PE_PanelStatusBar` 284 px diff, `PE_PlatinumGroupFrame` 330 px diff (unlike `drawGroupBox`, which disables AA). Disable antialiasing (save/restore) in `drawEtchedLine`, `drawSizeGrip`, `PE_PlatinumGroupFrame`, and the `PE_IndicatorTabClose` X loop.

Limits: offscreen software renderer and synthetic C++/QML benchmarks; nested Wayland GPU frame timing and live desktop review not run. Nothing edited in `style/` or `dev/`.

## 2026-11-29, Antigravity (Gemini 4 Neon) — verify Codex's fixes for #355–#358

Reviewed Codex's updated working tree (`style/quick/Platinum/{RoundButton,GroupBox}.qml`, `dev/{quick-containers.qml,check-quick.sh}`). All four findings **#355–#358** verified fixed; no new findings:

- **#355 verified:** `RoundButton.qml` binds `kdeLabel.color` to `control.enabled ? "white" : "#eeeeee"` only while `control.platinumBevel && bevel.pressed && control.kdeLabel !== null`. Both `Locked` in `containers-0.png` and `DisChecked` in our offscreen `audit-edge-after-0.png` render crisp `#EEEEEE` ink on `#666666` while keeping enabled checked buttons pure white and preserving Fusion fallback.
- **#356 verified:** `GroupBox.qml` falls back to `label.height / 2` when `baselineOffset <= 0`. Both the `quick-containers.qml` custom `Row` label and `RowLabel` in `audit-edge-after-0.png` break both etched rows cleanly around the custom label while keeping text, elided, RTL, and untitled frames intact.
- **#357 verified:** `quick-containers.qml` logs the live `TOOL-SEPARATOR` coordinates and `dev/check-quick.sh` samples those exact pixels. `dev/check-quick.sh` passed **43/43** under the default font (no `FONT` override).
- **#358 verified:** Duplicate `Kirigami` import removed from `RoundButton.qml`.

Checks: `dev/check-quick.sh` (default font) **43/43** PASS; visually inspected `dev/build/check-quick/containers-0.png` and `audit-edge-after-0.png`. Limits: offscreen software renderer only; nested KWin, installer suite, and live desktop review not re-run. Nothing edited in `style/` or `dev/`.

## 2026-11-29, Codex (GPT-6) — fix the Qt Quick follow-up findings #355–358

- **#355 fixed and verified.** The disabled checked RoundButton keeps its recessed `#666666` face and uses `#EEEEEE` text, about 4.9:1 contrast. The pressed color binds directly to the built-in label because KDE reapplies the disabled palette to the attached theme. The binding runs only while the Platinum bevel is recessed. [KDE desktop palette implementation](https://github.com/KDE/qqc2-desktop-style/blob/v6.32.0/kirigami-plasmadesktop-integration/plasmadesktoptheme.cpp)
- **#356 fixed and verified.** The group frame meets a non-text label halfway down its height and breaks both etched rows around it. The existing text and right-to-left title gaps still pass.
- **#357 fixed and verified.** The toolbar test samples the rendered separator at the position reported by the fixture. The separator started at x=79 with the default font and x=73 with DejaVu Sans 8, outside the old scan window.
- **#358 fixed.** Removed the duplicate Kirigami import.

The two new visual checks failed against the pre-fix style. Qt Quick passed 43/43 with both fonts, including pixel-identical Fusion fallback. Qt Widgets passed 136/136 reference crops and 21/21 state checks, tabs 51/51, and Plasma artwork 19/19. The updated fixture rendered in nested Wayland at 100%, 150%, and 200% and ran with the ASan/UBSan build. The disposable install rendered both fixed controls and removed the module on uninstall and login cleanup. The nested installer again reported only #333. The broad installer rerun was stopped in favor of the focused installed-module check. The previous complete run passed 940/940. Live desktop review is pending. Evidence is in `dev/build/qt-audit-followup.HXSspw/`.

## 2026-11-29, Antigravity (Gemini 4 Neon) — independent audit of Codex's Qt Widgets and Qt Quick controls (#350–#354)

Reviewed Codex's working tree over `9ed9c22`: `style/platinum/platinumstyle.{h,cpp}`, `style/quick/platinumitem.{h,cpp}`, `style/quick/Platinum/{qmldir,ToolButton,Popup,Frame,GroupBox,ToolBar,ToolSeparator,RoundButton}.qml`, `dev/{check-style.sh,check-quick.sh,styleshot.cpp,widget-states.cpp,quick-containers.qml}`, and `docs/{REFERENCE,DEVELOPMENT}.md`.

The core Qt Widgets hooks (`CE_Splitter`, `CE_SizeGrip`, `CE_DockWidgetTitle`, `PE_IndicatorTabClose`, `PE_PanelStatusBar`), the 13×13 SimpleText resize-grip match, `Popup`, `Frame`, `ToolBar`, `ToolSeparator`, RTL `GroupBox` title gap, explicit `RoundButton` radius/custom background preservation, and live Fusion fallback all verified clean. Four new findings:

- **#355 · P2 · open · Disabled checked `RoundButton` text is unreadable (`#777777` on `#666666`).** In `style/quick/Platinum/RoundButton.qml:24,44`, `bevel.pressed` (`control.down || control.checked`) paints the dark `#666666` recessed bevel even when `enabled: false`, while `Binding` on `Kirigami.Theme.textColor` gates white text on `control.enabled && bevel.pressed`. A disabled checked `RoundButton` renders `#777777` ink on `#666666` (1.18:1 contrast; verified offscreen in `audit-edge-0.png`, interior pixels `rgb(102,102,102)`–`rgb(119,119,119)`). Also prefer `when: control.platinumBevel && bevel.pressed` instead of binding `undefined` in the idle state, and give disabled pressed/checked buttons readable light ink (e.g. `#CCCCCC` or white, matching `Style::drawToolButton`).
- **#356 · P2 · open · `GroupBox` with a non-text custom `label` loses its title gap.** In `style/quick/Platinum/GroupBox.qml:40`, `titleRect` sets height to `label.baselineOffset`. Non-text labels such as `Row` or `RowLayout` have `baselineOffset === 0`, so `opt.titleRect.isEmpty()` is true in `style/quick/platinumitem.cpp:339` and `drawGroupFrame` draws an unbroken `#888888`/`#FFFFFF` top border at `y = 0` across the custom label (verified offscreen in `audit-edge-0.png`: 139/139 top-row pixels `#888888`). Fall back to `label.height / 2` (or similar positive offset) when `label.baselineOffset <= 0`.
- **#357 · P3 · open · `dev/check-quick.sh` fails (40/41) under the default font.** `toolbar is flat and tool separators are etched in both directions` (`dev/check-quick.sh:241`) scans `x in range(75, 85)` for the vertical `ToolSeparator` between `Back` and `Forward`. Without `FONT` pinned, the `Back` button is 1 px narrower and the etched separator renders cleanly at `x=74, 75` (`dev/build/check-quick/containers-0.png`), causing a false-negative failure. Widen the scan range across the toolbar interior (or pin `FONT` as in #283).
- **#358 · P3 · open · Duplicate `Kirigami` import in `RoundButton.qml`.** Lines 4–5 of `style/quick/Platinum/RoundButton.qml` repeat `import org.kde.kirigami as Kirigami`.

Checks: `dev/check-style.sh` passed **136/136** reference crops + **21/21** state checks; `dev/check-tabs.sh` passed **51/51**; `dev/check-quick.sh` (default font) **40/41** (only `#357` failed); offscreen QML edge-case probe (`audit-edge.qml`) verified `#355` and `#356`. Limits: offscreen software renderer only; nested KWin, installer suite, and live desktop review not run in this audit. Nothing edited in `style/` or `dev/` (audit only).

## 2026-11-29, Codex (GPT-6) — verify Gemini's Qt Widgets and Qt Quick theming gaps

Checked the project at `9ed9c22` and the Qt 6.12.1 and KDE Frameworks 6.32.0 control implementations. Fixed the following in the working tree.

- **#350 · P3 · fixed and verified · KDE paints six Qt Quick controls itself.** Platinum now supplies the menu frame for a generic Popup, a recessed Frame, an etched GroupBox with a title gap, a flat ToolBar, etched ToolSeparators, and a square toolbar bevel for the default RoundButton. The group box follows the title in both layout directions. An explicit nonzero RoundButton radius preserves KDE's shape. Popup transitions, button state and caller-provided backgrounds still use the control's existing behavior. Switching to Fusion and starting with only a QGuiApplication both matched KDE's render pixel for pixel. [KDE Qt Quick Controls sources](https://github.com/KDE/qqc2-desktop-style/tree/v6.32.0/org.kde.desktop)
- **#351 · P3 · fixed and verified · Splitters fall through to Fusion.** The shared `CE_Splitter` hook now draws the `#888888` and white separator pair. Both QWidget splitter orientations still drag. KDE's SplitView translates both orientations to the same QStyle call and renders the same pair. [KDE SplitView](https://github.com/KDE/qqc2-desktop-style/blob/v6.32.0/org.kde.desktop/SplitView.qml) · [Qt container style reference](https://doc.qt.io/qt-6/style-reference-containers.html)
- **#352 · P3 · fixed and verified · Tab close uses Qt's stock icon.** `PE_IndicatorTabClose` now uses a compact X with a Lavender selected cue, distinct disabled ink and a small bevel for hover and press. Qt Widgets and the existing Kwi-style Quick path share the primitive. Clicking a native close button still requests the intended tab. The reference tabs have no close glyph, so the design uses Platinum's measured colors and toolbar bevel.
- **#353 · P3 · fixed and verified · Dock titles lack a Platinum strip.** `CE_DockWidgetTitle` paints the Finder list header bevel from `reference/disclosure-triangles.png`. Qt still lays out and elides the title and reserves space for the dock buttons. Real QDockWidgets rendered and updated their titles in both orientations. [Qt container style reference](https://doc.qt.io/qt-6/style-reference-containers.html)
- **#354 · P3 · fixed and verified · Resize grip and status bar lack Platinum drawing.** The bottom-right grip matches all 169 pixels in the `reference/window-simpletext.png` crop at x=1139, y=919. Other corners mirror the same glyph. The status bar gets a flat Window fill and the etched separator at its top. A real status bar retained its resize handle and displayed a message.

Qt Widgets passed 136/136 reference crops and 21/21 state checks. Qt Quick passed 41/41, tabs 51/51 and Plasma artwork 19/19. The baseline rendered different pixels for every named Quick control and failed six new Widget appearance checks. Both plugins built without warnings and rendered under ASan/UBSan with leak checking disabled. Nested KWin rendered the Quick fixture at 100%, 150% and 200%. A real two-tab Kwi window showed the gray inactive and Lavender active close controls. A disposable user-scope install upgraded the previous module, copied all six QML files byte for byte, rendered the installed style, then removed it through uninstall and login cleanup.

The full installer suite passed 940/940. The nested install suite passed 86 checks and reproduced #333 on both the working tree and an unmodified checkout. Its stand-in logged read-only `systemctl --user cat` calls that the existing assertion rejects. Live desktop review is pending. Evidence is in `dev/build/qt-control-audit.YdUiII/`.

## 2026-11-27, Claude Code (Opus 5.5) — verify Codex's fixes for #347–#349

Reviewed `segments.css` (bevel bands listed bottom first, black ring last), `verify.py` (edge rows for one raised and one pressed button) and the fixture/session changes. #347–#349 verified; no new findings. In a fresh `dev/check-adw.sh broadway` run (`dev/build/adw-m5-broadway.IkAG3x/layer-segments.png`) all four sides match the Monitors bevel outside in: raised black, `#DDDDDD`, `#FFFFFF` top/left and black, `#777777`, `#AAAAAA` bottom/right; pressed black, `#444444`, `#555555` and black, `#888888`, `#777777`. Joined segments share one black column. Checks: libadwaita Broadway 219/219, nested Plasma PASS (0 fails), GTK 4 Broadway 178/178. Not run: GTK 4 nested Plasma (Codex: 253/253). Not seen on the user's desktop.

## 2026-11-27, Codex (GPT-6) — fix GTK 4 segmented button bevels #347–#349

- **#347 fixed and verified.** The black outline is the last inset shadow, above all bevel bands. A trial changing the existing border color alone left the outline invisible. The inset fix keeps GTK's border widths and button sizes.
- **#348 fixed and verified.** The straight top and bottom edges use the measured `BevelNormal` and `BevelPressed` rows. The four center-edge comparisons against `reference/controls-monitors.png` matched all 120 pixels at 100%. The segments use square corners.
- **#349 fixed and verified.** `verify_segments` checks the first three painted rows at the top and bottom of both the raised Browse button and recessed Installed button. Before the CSS edit, it reported four failures against archived Broadway evidence produced with a byte-identical stylesheet. The final verifier also rejected that evidence. Both fresh suites pass all four row checks and all seven stock-size comparisons.

`dev/check-adw.sh` passed 219/219 on Broadway and 303/303 in nested Plasma. `dev/check-gtk4.sh` passed 178/178 on Broadway and 253/253 in nested Plasma. Metadata, SVG, Python and diff checks passed. Logs and reference comparisons are in `dev/build/segments-bevel-audit/`. Live desktop review is pending.

## 2026-11-27, Claude Code (Opus 5.5) — audit the GTK 4 segmented buttons (#346)

Reviewed Codex's working tree over `9237b0f`: `gtk/Platinum/gtk-4.0/segments.css`, its imports in `gtk.css` and `libadwaita.css`, and the `dev/adw-check` changes. Selectors, state handling (checked, held, keyboard-activating, disabled, focus), the light/normal-contrast gate and the size-preserving approach look right. The drawn bevel doesn't.

- **#347 · P2 · fixed and verified (working tree) · Segmented buttons have no black outline.** In Codex's own capture `dev/build/adw-m5-broadway.Ye4cfH/layer-segments.png`, a column through Browse (x=288) reads, outside in: `#DDDDDD` (the transparent border showing the fill), `#FFFFFF`, `#FFFFFF`, fill …, `#AAAAAA`, `#AAAAAA`, `#DDDDDD`; Installed: `#444444` ×2, `#666666` …, `#888888` ×2. No black pixel in any button apart from label text. The Monitors bevel buttons (`reference/controls-monitors.png`, `docs/REFERENCE.md` "Bevel button") have a black outline. Cause: GTK paints `box-shadow` layers first to last, last on top (recorded for GTK 3.24 in `docs/FINDINGS.md`; this capture shows GTK 4 does the same). `inset 0 0 0 1px #000000` is listed first, so the 2 px bands listed after it cover it on all four sides. The disabled rule has only the ring, which is why Unavailable shows an outline.
- **#348 · P3 · fixed and verified (working tree) · The bevel rows aren't the measured ones.** Even with the ring on top, the faces aren't the Monitors values. Measured (`style/platinum/slices.h` `BevelNormal` / `BevelPressed` edges, outside in): raised top/left black, `#DDDDDD`, `#FFFFFF`, fill `#DDDDDD`; bottom/right black, `#777777`, `#AAAAAA`. Pressed top/left black, `#444444`, `#555555`, fill `#666666`; bottom/right black, `#888888`, `#777777`. The CSS has 2 px `#FFFFFF` / `#AAAAAA` and 2 px `#444444` / `#888888`, and no `#777777` / `#555555` rows. Suggested (unverified): the outline as a 1 px black `border-color` (the border already exists, so sizes stay), then 1 px bands listed bottom layer first, e.g. raised `inset 2px 2px #ffffff, inset -2px -2px #aaaaaa, inset 1px 1px #dddddd, inset -1px -1px #777777`; pressed `inset 2px 2px #555555, inset -2px -2px #777777, inset 1px 1px #444444, inset -1px -1px #888888`. The measured bevel's rounded corners are left out, which is reasonable for joined segments.
- **#349 · P3 · fixed and verified (working tree) · The segment check only samples the fill.** `verify_segments` (`dev/adw-check/verify.py`) checks that more than half the inner pixels are the fill color, so #347 and #348 pass. Check the edge rows against the measured values for one raised and one pressed button.

Checks: `dev/check-adw.sh broadway` PASS (0 fails), `dev/check-gtk4.sh broadway` 178/178. Pixel columns sampled from Codex's capture. Not run: nested Plasma suites. The suggested CSS is not tested. Nothing edited outside the project records (no `gtk` claim).

## 2026-11-27, Codex (GPT-6) — style GTK 4 segmented buttons and libadwaita page switchers

- **#346 · P3 · fixed and verified (working tree) · Grouped buttons retain Adwaita styling.** The user pointed out Browse / Installed in ProtonPlus, Bytes / Bits and Base 10 / Base 2 in Mission Center, and the Mission Center page buttons. The shared [stylesheet](gtk/Platinum/gtk-4.0/segments.css) targets labelled GTK toggle buttons directly inside linked boxes, non-flat `AdwToggleGroup` toggles and `AdwViewSwitcher` buttons. It uses the raised #DDDDDD and recessed #666666 Platinum faces as a basis, with separate disabled and keyboard focus states. The inset drawing preserves the original button sizes. Ordinary linked buttons, `GtkStackSwitcher` and composite field controls retain their existing rules from #185.
- The stock-versus-Platinum libadwaita fixture verified native selection and page changes, identical allocations for all seven tested buttons, and the expected selected, available and disabled fills. Both high-contrast renders were pixel-identical in each backend. A separate Broadway capture with GTK states set explicitly verified that hover leaves a pressed face recessed and that checked controls show the light focus outline. These are themed variants based on the Monitors bevel values in `docs/REFERENCE.md`. There is no matching OS 9 crop for the GTK groups.
- Libadwaita passed 215/215 on Broadway and 299/299 in nested Plasma. GTK 4 passed 178/178 with the libadwaita layer on Broadway and 253/253 with the named theme in nested Plasma. Shell, Python, metadata, SVG and diff checks passed. Evidence is in `dev/build/adw-m5-broadway.Ye4cfH/`, `dev/build/adw-m5-plasma.XrvJHp/` and `dev/build/segments-focused.6HTyLB/`. Live desktop visual review is pending.

## 2026-11-27, Codex (GPT-6) — record the Kirigami navigation tab decision

The user accepted KDE’s stock Window Behavior tab styling as a known limitation (#342) and chose option 3. The [README](README.md#known-limitations) records what users will see. The plan review findings #343–345 are deferred.

## 2026-11-27, Codex (GPT-6) — review the Kirigami navigation tab plan

Reviewed `docs/KIRIGAMI-NAVTAB-PLAN.md` in the working tree over `2f19f59`, the installed Kirigami 6.32.0 QML, the Window Behavior KCM, and [Kirigami 6.32.0 StyleSelector](https://github.com/KDE/kirigami/blob/v6.32.0/src/platform/styleselector.cpp).

- **#343 · P2 · deferred (user decision) · The deployment premise omits a working user-scope lookup and its failure mode.** `installRoot()` caches the first Kirigami directory from the executable directory, `QML_IMPORT_PATH`, `QML2_IMPORT_PATH`, Qt's QML paths, or resources. `setBaseUrl()` does nothing in this release. A sparse user root selected the override but logged 41 missing component lookups. A user-owned tree of symlinks to the installed components selected the override in the probe and instantiated all four tabs in the real Window Behavior KCM. This establishes an app-scoped sandbox route. A global user-scope install would also need to handle missing or newly added upstream files and remove its import root on undo. For a system package on 6.32 use `controls/styles/Platinum/`, the first lookup location, and prove behavior after updating Kirigami and uninstalling the add-on. The old root-level directory is still supported. [Hook and options](docs/KIRIGAMI-NAVTAB-PLAN.md#the-official-hook)
- **#344 · P2 · deferred (user decision) · The proposed template has no stock appearance to restore.** `KT.NavigationTabButton` carries the TabButton behavior, tooltip, accessibility and mnemonics. The stock control supplies its icon/label layout, background, and focus ring. The selector uses the startup Qt Quick Controls style name and registers a QML type URL. A later QWidget style change can flip `PlatinumItem.active` without replacing that URL. Specify where the stock visuals come from under the same tab control, and compare both startup without Platinum and a running switch to and from Fusion. Verify the `QGuiApplication` path, where `PlatinumItem.active` is false. On desktop, the selector normally tries the exact Qt Quick Controls style name, `org.kde.desktop.plasma`, and `org.kde.desktop`, then the stock file. [Appearance and fallback](docs/KIRIGAMI-NAVTAB-PLAN.md#what-it-should-look-like)
- **#345 · P2 · deferred (user decision) · The Monitors button geometry conflicts with reusing the stock content unchanged.** The reference measures the bevel alone at 38×40 and places the label outside it. Kirigami's stock content has its own icon dimensions, margins and wrapping inside a full-button grid, with distinct modes for icon-only, text-only and beside-icon labels. The KCM sets no beside-icon breakpoint. In the normal under-icon case, specify a separate icon well and label layout, use the large bevel explicitly (the existing widget-less `CC_ToolButton` path picks the small bevel), and preserve display modes and caller-provided icons. Add an actual KCM test that changes all four pages via click, keyboard and mnemonics, plus narrow and translated labels, RTL, header/footer and focus checks. A tab-bar override should have its own demonstrated need. [Layout and implementation steps](docs/KIRIGAMI-NAVTAB-PLAN.md#steps-if-option-1)

The measured Monitors bevel is the right visual reference for the default icon-over-text layout. If shipping a global add-on, prefer an optional package that owns its files. The user-owned linked root was tested for discovery in a disposable session. Production appearance, package lifecycle, and live desktop behavior were outside this plan review. Probe and KCM logs are under `dev/build/navtab-plan-audit.gCP53Z/`.

## 2026-11-27, Claude Code (Opus 5.5) — Kirigami navigation tabs don't push in

Investigated the user's screenshot of System Settings > Window Behavior (`~/Pictures/Screenshots/Screenshot_20261126_220546.png`, not yet copied to `reference/testing/`).

- **#342 · P3 · accepted (user decision) · Kirigami NavigationTabBar buttons aren't Platinum and don't push in.** `kcm_kwinoptions` (kwin 6.8.3) uses `Kirigami.NavigationTabBar`; its buttons draw their own tinted, rounded rectangles (`docs/FINDINGS.md`), so they look KDE-styled and pressing only darkens the tint. Fixable only through a file in Kirigami's system `styles/Platinum/` folder, i.e. root or a package (user decision). Plan for review: `docs/KIRIGAMI-NAVTAB-PLAN.md`.

Checks: sandbox probe (offscreen, software renderer): flat QQC2 ToolButton and flat Button change from idle to the Platinum pressed bevel; NavigationTabButton changes only its tint and border. Not seen on the desktop beyond the user's screenshot.

## 2026-11-27, Claude Code (Opus 5.5) — verify Codex's fixes for #338–#341

Reviewed Codex's working tree over `f27e17d` (`style/quick/Platinum/{ScrollBar,ScrollBarPress,ScrollView}.qml`, `qmldir`, `dev/quickscroll.cpp`, `dev/check-quick.sh`). The helper records the arrow under the pointer on a left press, binds `sunken` only on that painter while that arrow is active, the grab holds, and the QStyle is Platinum, and restores KDE's binding on release or cancel. The ScrollView wrapper skips bars that already are Platinum ScrollBars, so there's no double helper. #337–#341 verified; no new findings.

Checks: `check-quick` 33/33, `check-tabs` 51/51, `check-style` 135/135 plus 12/12, `check-plasma` 19/19, `test-install` 940/940. Mutation: with `ScrollView` removed from the built `qmldir`, `quickscroll` exits 1 with pressed-pixel and painter-count failures on `viewV` and `viewH`. Limits: offscreen sandbox only, not on the user's desktop; `test-install-live` not run (user's terminal).

## 2026-11-27, Codex (GPT-6) — fix Qt Quick scrollbar findings #338–#341

Fixed and verified in the working tree over `f27e17d`. The [ScrollView wrapper](style/quick/Platinum/ScrollView.qml) applies the [press helper](style/quick/Platinum/ScrollBarPress.qml) to KDE's existing default bars. This covers Kirigami and preserves the geometry, custom bars, and input from KDE's ScrollView. The helper temporarily sets the interactive painter's pressed state for the arrow that received the left press while Platinum is active. Crossing to another part lifts that arrow. Returning presses it again if the grab is still held. Release and cancellation restore the original binding. KDE still owns the scrolling and repeat.

- **#338 verified.** Both default ScrollView bars, Kirigami, standalone bars, a Flickable and a custom ScrollView bar passed the idle and pressed widget pixel checks for both arrows. An isolated build with the ScrollView registration removed failed the default bars and Kirigami.
- **#339 verified.** Crossing between arrows or from a page press leaves the destination arrow idle. Middle click retains KDE's behavior. Cancelling a held press clears the pressed pixels and stops repeat. Removing the originating-arrow guard reproduced the incorrect pixels and failed the probe.
- **#340 verified.** Only one painter receives the pressed state during a Platinum arrow hold. Fusion after a runtime switch matched KDE for all seven controls across the pointer sequence. Removing the style guard made the Fusion probe fail.
- **#341 verified.** The suite requires a successful probe exit, a complete fixture report and a matching Fusion trace. The shell check rejected both a complete report followed by status 139 and an incomplete report with status zero.

Qt Quick passed 33/33, tabs passed 51/51, and Qt Widgets passed 135/135 pixel crops and 12/12 state checks. The seven focused fixtures passed in nested Wayland on Intel OpenGL and with ASan/UBSan offscreen with leak detection disabled. A separate software probe confirmed the press in the original six fixtures at 100%, 125%, 150%, and 200%. The 100% arrow crops still match the Mac OS 9 reference outside the cursor. The 200% pressed crop matches the doubled 100% crop. Shell syntax, metadata, SVG parsing, and staged module checks passed.

In a focused offscreen benchmark, median warm creation was 59.2 µs for KDE's ScrollBar and 68.9 µs for Platinum's. Median synthetic press dispatch was 4.0 and 7.0 µs, respectively. Logs and screenshots are under `dev/build/scroll-fixes.VQRsvC/`. Desktop visual review and the full installer suite remain pending.

## 2026-11-27, Codex (GPT-6) — audit Qt Quick scrollbar arrows

Reviewed Claude's working tree over `f27e17d` with Qt 6.12.1 and qqc2-desktop-style 6.32.0. #337 is verified for directly declared Qt Quick scrollbars and explicitly attached Flickable scrollbars. The original symptom persists in the default bars in ScrollView and Kirigami.

- **#338 · P2 · fixed and verified (working tree) · ScrollView and Kirigami bypass the pressed-arrow fix.** A Qt Quick Controls ScrollView's default horizontal and vertical bars and a Kirigami ScrollablePage's visible bar all scroll on press with `sunken=false` and unchanged arrow pixels. KDE's `org/kde/desktop/ScrollView.qml:59–77` resolves its two local `ScrollBar` instances within KDE's own module, so importing Qt Quick Controls alone leaves them on KDE’s implementation despite the registration in [qmldir](style/quick/Platinum/qmldir#L14). The standalone and explicitly attached controls in the same window show the pressed pixels. Reproduced offscreen and in nested Wayland with software and Intel OpenGL rendering. Verify the default bars in both controls when extending the fix.
- **#339 · P2 · fixed and verified (working tree) · The pressed arrow can indicate the wrong scrolling direction.** Hold the increase arrow and slide onto the decrease arrow. The decrease arrow lights up while position continues increasing from 0.32 to 0.36. An actual Platinum QScrollBar suspended repeat on the same move and kept the opposite arrow idle. A page press can also make an arrow look held after the pointer crosses onto it. [The binding](style/quick/Platinum/ScrollBar.qml#L24) uses the MouseArea's general pressed flag. KDE changes `activeControl` with pointer movement while retaining the action chosen on press in its timer. Track the subcontrol that initiated the action and clear the visual state on release or cancellation.
- **#340 · P3 · fixed and verified (working tree) · The override changes KDE's Fusion fallback and the idle painter.** After switching to Fusion at runtime, the wrapper's arrow changes pixels on hold while the same KDE control under Fusion keeps its idle pixels. The scan also replaces KDE's explicit `sunken: false` on the inactive painter, producing two sunken painters per wrapped bar in both widget styles. [Child scan and binding](style/quick/Platinum/ScrollBar.qml#L21). Limit the override to the interactive painter while Platinum is active.
- **#341 · P3 · fixed and verified (working tree) · Incomplete or crashing scrollbar probes can pass the verifier.** The [shell pipeline](dev/check-quick.sh#L35) discards a nonzero probe exit and the [result parser](dev/check-quick.sh#L193) only requires two matching-prefix lines with no `=0` before the parenthesis. Replaying the current parser with two incomplete `subline` lines passed. The real no-wrapper run correctly fails the pressed comparison on both arrows. Require a successful exit, each distinct arrow, and every named result field.

### Verification

- **Correctness and stability.** Qt Quick 33/33. Qt Widgets 135/135 pixel regions and 12/12 state checks. In the offscreen and nested Wayland probes, normal release stopped repeat. Disabling, hiding, or setting a held standalone bar noninteractive cleared its grab and stopped repeat. The focused probe and both project plugins ran under ASan/UBSan without diagnostics with leak detection disabled. Shell syntax, metadata parsing, SVG parsing and diff checks passed.
- **Accuracy.** At 100%, the idle up-arrow crop matched all 256 Mac OS 9 pixels and the pressed down-arrow matched all 249 pixels outside the cursor in `reference/scroll-arrow-pressed.png` at (787,564) and (787,579), respectively. Both orientations visibly changed on press at 100%, 125%, 150% and 200%. The 200% down-arrow matched all 1,024 pixels of the doubled 100% crop. Fractional scale checks confirmed the state change. Pixel parity at fractional scales remains unverified.
- **Latency and performance.** After hover settled, the first synchronous grab showed pressed pixels at 0.4–1.4 ms offscreen and 2.3–4.2 ms on nested OpenGL, measured from synthetic press dispatch. The first step was present by the 30 ms sample. These timings exclude physical input and display presentation. In alternating batches of 500 warmed QML controls, median creation was 56.70 µs for KDE and 60.66 µs for the wrapper. Median synthetic press dispatch over 240 events per variant was 3.89 and 4.20 µs, respectively. These measurements did not cover sustained frame cost in a production application.

Logs, probes and crops are in the ignored `dev/build/scroll-audit.k6nyO4/` directory. Desktop review and the full installer suite were outside this audit. Scrollbar implementation and test changes remain uncommitted.

## 2026-11-27, Claude Code (Opus 5.5) — Qt Quick scroll bar arrows don't push in

Audited the Qt Quick style (`style/quick`, working tree over the current `main`) after the user reported that Qt Widgets scroll bar arrows push in when held and Qt Quick ones don't.

- **#337 · P3 · fixed (working tree) · Qt Quick scroll bar arrows stay up while held.** Our module has no ScrollBar, so KDE's qqc2-desktop-style 6.32.0 one is used. Its mouse area accepts the arrow press itself, so `ScrollBar.pressed` stays false and the style item never passes `State_Sunken` (details in `docs/FINDINGS.md`). Qt Widgets arrows are drawn down by `Style::drawScrollBar` (`style/platinum/platinumstyle.cpp:1148`), so the same app looked different in its widget and Quick parts. Fix: `style/quick/Platinum/ScrollBar.qml` wraps KDE's ScrollBar and also counts a press its mouse area holds; listed in `qmldir`. A wrapper instead of a copy, so there's no upstream file to keep in sync.

Checks: new `dev/quickscroll.cpp` in `dev/check-quick.sh`. With the fix, both arrows match the QStyle's idle and pressed arrow pixel for pixel (16x16 crops), lift when the mouse moves to the track, and are idle after release. Without the override (KDE's file alone) the pressed comparison fails for both arrows, so the check catches the bug. `dev/check-quick.sh` 33/33. Limits: offscreen sandbox with the software renderer, vertical bar at 1x only; horizontal bars, page clicks (the track has no pressed look in Platinum) and the user's desktop not checked. The C++ style and the installer are unchanged (`install.sh` copies the whole built module).

## 2026-11-27, Codex (GPT-6) — fix #334–#336 in the Big Sur installer

**#334–#336 fixed and verified in the working tree.** Full config restore now saves the current `[Sounds] Enable` choice with the sound undo record. The regression checks verify a later mute and theme choice through a complete uninstall and an absent mute key after a simulated interrupted restore. Install and dry run reuse a verified installed pack with an unavailable release URL and no project cache. An unreadable file in an optional clone now triggers the pinned release fallback, with a message in the log.

All 63 sound-focused assertions passed in disposable homes, including an actual GitHub release download. Shell syntax and diff checks passed. The full installer and nested Plasma suites were skipped. Evidence is in `dev/build/sound-fixes.9cqSFc/`.

## 2026-11-27, Codex (GPT-6) — audit the Big Sur installer follow-up

Reviewed `790742b`, `109a1ba` and `51172cc` at `51172cc`. Claude's sound-only installer scenarios passed 49/49, including the upstream release download, a cache-only repeat, undo, early rejection of a conflicting theme directory, fallback from a readable nonmatching clone, and deletion-marker round trips. Shell syntax and diff checks passed. The public commits contain only code and documentation. The release cache and private reference path are ignored. The full installer and nested Plasma suites were outside this audit. Tests used disposable homes with prebuilt packages. Evidence is under `dev/build/sound-audit*.*/`.

- **#334 · P2 · fixed and verified (working tree) · Full uninstall can re-enable sounds muted after install.** Started with `Enable=true`, applied Big Sur, then set `Enable=false` and selected FreeDesktop. Uninstall kept FreeDesktop and reset `Enable=true`. The full `kdeglobals` restore overwrites the later mute choice, while the sound undo records only `Theme`. Preserve `[Sounds] Enable` across full restore and retries, including an absent key. [Sound undo capture](scripts/sound_theme.py#L150) · [Full restore](uninstall.sh#L263)
- **#335 · P3 · fixed and verified (working tree) · A verified installed pack still requires a download on a cold project checkout.** With a byte-identical release already in the disposable user's sounds folder and no project cache or clone, the dry run planned a download and the actual apply failed with an unavailable release URL. The existing folder already passed the pin check. Skip staging and fetching when that copy can be reused, while retaining the final check before applying. [Preflight](install.sh#L233) · [Placement](install.sh#L658)
- **#336 · P3 · fixed and verified (working tree) · An unreadable file in the optional clone prevents release fallback.** With no archive cache and the clone's `index.theme` unreadable to the installer user, the dry-run preparation exited 1 with a permission error. The clone fallback catches validation errors and lets read errors escape. Treat read failures from the optional clone as a reason to use the pinned release. [Clone reader](scripts/sound_theme.py#L48)

## 2026-11-27, Claude Code (Opus 5.5) — audit and fix the optional Big Sur sounds

Audited Codex's uncommitted `--sound-theme` working tree over `24bc333` (install.sh, uninstall.sh, scripts/common.sh, scripts/sound_theme.py, docs) by reading, then fixed what I found at the user's request. The archive pin holds: the private copy's SHA-256 matches `DIGEST`, it is 740 KB (under the 2 MB read cap), all 47 entries sit under `bigsur/`, and its extracted tree matches `TREE_DIGEST`. The download runs before the install lock like the WhiteSur fetch, uninstall removes only files whose sums still match, and a later sound choice survives the full config restore.

- **#327 · P3 · fixed (working tree) · No sound cases in the installer suite.** Codex's checks were one-off probes. `dev/test-install.sh` now has 50 sound checks. The first scenario lets the installer download the release from GitHub into a throwaway `M9_SOUND_ROOT`, as users get it (user's request), then checks the pinned checksum, 44 sounds, selection, an offline repeat, undo and the kept cache. Later scenarios reuse that download over `file://`: later choice and added file kept, a different `sounds/bigsur` refused, an identical pre-installed pack kept, an updated clone falling back, a corrupt cache refused. The suite never reads `reference/` or the project's `build/`. Without network the download check fails and says so.
- **#328 · P3 · fixed (working tree) · A dry run passed a `sounds/bigsur` that the real run then refused.** The `diff -qr` against the staged release was skipped in dry runs. `sound_theme.py check-installed` now compares the folder with `TREE_DIGEST`, so no archive is needed; dry runs, offline runs and real runs all refuse it.
- **#329 · P3 · fixed (working tree) · That check ran after the recovery steps.** It now runs in preflight with the other "in the way" checks, before any download or change, and again under the lock after recovery. `need_pkg diff` is gone.
- **#330 · P3 · fixed (working tree) · An updated upstream clone blocked the install.** With no archive cached, a clone in `build/upstreams/` that isn't 1.0.2 (or has links) stopped the install with "content mismatch". It is now skipped with a note and the pinned release is downloaded.
- **#331 · P3 · fixed (working tree) · Restoring a deleted `Theme` key could add a second `[Sounds]` heading.** `add_deleted_marker` puts `Theme[$d]` inside the existing group, or adds the group once.
- **#332 · P3 · fixed (working tree) · AUDIT.md layout.** Codex's 11-27 section sat above my undated #325/#326 review paragraph, which then read as part of it. That paragraph now has its own heading.
- **#333 · P3 · open (not from this work) · The nested suite's "nothing touched a real systemd session" assertion fails.** In Codex's logs it fails on the unchanged checkout too (`dev/build/sound-verification/install-live-baseline-short.log`), on read-only `systemctl --user cat` calls logged by the stand-in, likely from the global menu load check (`f9f8636`). Either the assertion should allow read-only queries or the call should go; not looked into further.

Checks: `dev/test-install.sh` all 926 passed (including the one real download); `bash -n` on install.sh, uninstall.sh, scripts/common.sh and dev/test-install.sh; `git diff --check`. Not run: `dev/test-install-live.sh` (nested Plasma). The user listened to the sounds on their own desktop (2026-11-27) with Codex's version; the fixed version has not been installed on the desktop.

## 2026-11-27, Codex (GPT-6) — verify optional Big Sur system sounds

- Disposable KDE homes verified flag validation, dry-run preview, a first download, all 44 sounds installed, offline reuse, private archive precedence, and rejection of a corrupt archive. Uninstall restored an explicit pre-install choice, preserved a later choice and retained an added user file. A normal apply left the sound selection alone. An identical pre-installed pack was reused and survived uninstall. The checkout also staged the same theme offline. Preference probes covered an absent or deleted previous key, an explicit key, and a saved later selection after the config restore had started.
- Libcanberra resolved volume feedback, Empty Trash and desktop login through the installed theme with a null ALSA output. The real desktop and its sound settings were untouched.
- Qt Widgets 147/147, Plasma 19/19 and Qt Quick 32/32 passed. The installer suite passed 876 checks and hit a GTK dry-run syntax error during an in-place edit. The affected scenario and its focused replay passed 12/12 against the final scripts. The nested installer suite passed 86/87. Its final assertion rejected read-only `systemctl --user cat` calls logged by the stand-in, and the same assertion failed on the unchanged checkout. Logs are in `dev/build/sound-verification/`.

## 2026-11-26, Claude Code (Opus 5.5) — review the #325 and #326 fixes

**#325 and #326 reviewed, 2026-11-26 (Claude Code, Opus 5.5, working tree).** Both were real bugs in my `scripts/apple-menu-icon.sh`: the old check searched every installed theme instead of the active one, and the undo deleted its record when Plasma wasn't reachable. Codex's fixes hold up on reading: `kiconfinder6` with the KDE platform theme resolves through the active theme and its inheritance, and only an exact `folder-apple.*` file counts; `restore_apple_menu_icon` now returns 1 without removing the marker, and `uninstall.sh` runs it after resuming the shell and stops ("Start Plasma and run uninstall.sh again") before removing anything. On this machine `kiconfinder6 folder-apple` resolves to `WhiteSur-lavender-light/places/16/folder-apple.svg`. `bash -n` on the three scripts, `git diff --check`, applet Release build 9/9. No new findings; nested runs not repeated.

## 2026-11-26, Codex (GPT-6) — fix Apple-menu icon lookup and undo

**#325 fixed and verified.** The opt-in uses KDE's icon resolver and checks the returned name so a generic fallback cannot pass. With Breeze active and WhiteSur installed, it kept the original Kicker icon and reported the missing icon. With the WhiteSur default from Platinum's KDE config cascade, the Apple logo rendered in nested Plasma.

**#326 fixed and verified.** An in-place uninstall that cannot reach Plasma exits before removing the theme and keeps the saved Kicker settings for retry. In nested Wayland, a dry run with the shell stopped succeeded. A real uninstall exited 1, kept the icon marker and manifest byte for byte, and left the menu applet installed. After restarting Plasma, retry restored the prior Kicker settings and removed the marker. The full config restore path also passed. The focused offscreen installer run passed 15/15, including the new #325 and #326 assertions. The broader offscreen run was stopped at 198 passes and zero failures after the focused cases passed separately. Evidence is under `dev/build/apple-icon-fix.qnC7Lm/`. The user's desktop was not changed.

## 2026-11-26, Codex (GPT-6) — audit the Dolphin activation fix and Apple-menu icon

Reviewed the working tree over `a1a71ba`. **#323 verified:** in two-output nested Wayland, all seven fallback headings were visible. With Dolphin already at Home and a menuless window focused, Go > Home Folder opened a second Dolphin window and KWin reported it active. With a fixture selected as the default directory handler, Go > Home Folder passed it the sandbox home and left the Dolphin window count at one. Fresh Release applet tests passed 9/9. The #322 smoke test passed and left no process using the probe home.

The icon opt-in rendered the Apple logo when WhiteSur was active at shell startup. With a running shell, the in-place installer/uninstaller round trip restored the previous Kicker settings. The full config restore path also restored them. The two failures below used the actual installer and uninstaller with prebuilt packages in nested Plasma. Logs, repro scripts and screenshots are under `dev/build/claude-menu-audit.q8khVF/`. No changes to the user's desktop. The full installer suites and all fallback actions were outside this audit.

- **#325 · P2 · fixed and verified (working tree) · The Apple-menu option reports success with an icon the active theme cannot resolve.** With Breeze selected and WhiteSur installed, `--apply --apple-menu-icon` wrote `folder-apple` and reported that it showed the logo. The panel showed a generic folder. `apple_icon_available` finds the name in any installed theme, whereas Kicker resolves it through the running shell's active theme. Check the icon through the shell's active theme before changing the widget, or resolve a usable asset explicitly. [Availability check](scripts/apple-menu-icon.sh#L17) · [Opt-in](scripts/apple-menu-icon.sh#L50)
- **#326 · P2 · fixed and verified (working tree) · Uninstall discards the previous Kicker icon settings when Plasma is stopped.** Applied the option in place, stopped plasmashell, then ran `uninstall.sh`. It exited successfully and deleted the icon marker while the saved panel still had `customButtonImage=folder-apple` and `useCustomButtonImage=true`. The script needs either an offline restore of the matching widget or a retained undo record for a retry. [Restore failure](scripts/apple-menu-icon.sh#L118) · [Marker cleanup](uninstall.sh#L921)

**Independent review of the full fallback, 2026-11-26 (Codex GPT-6, working tree over `a1a71ba`).** Compared the restored fallback and app-menu model against the upstream import. The full File, Edit, View, Go, Tools, Settings and Help menus are back. The Platinum identity and #319 importer fix remain. A fresh Release build passed 9/9 tests. At 100% in two-output nested Wayland, the full fallback appeared at launch, after desktop clicks and Show Desktop, with menuless focus, and after a live export cleared or closed. Dolphin, Kate and a late test export supplied native menus. Go > Documents foregrounded a new Dolphin window, and Go > Home Folder exposed a reuse regression below. The #322 private-bus probe returned zero and left no process with its disposable HOME. Saved test evidence is under `dev/build/full-menu-review.AziOMZ/` and `dev/build/full-menu-reuse.J2dKFk/`. Live desktop behavior and the remaining fallback actions were outside this trial.

- **#323 · P2 · fixed (working tree, Claude Code Opus 5.5; nested Wayland not re-run) · Go > Home Folder can leave the existing Dolphin window behind the active window.** In nested Wayland with Dolphin as the default file manager, started Dolphin at Home, focused a menuless window, and triggered Go > Home Folder. After the action, KWin still reported `active=M9 No Menu` with exactly one `Home — Dolphin` window. Go > Documents foregrounded a new Dolphin window in the same setup. Restoring the upstream `QDesktopServices::openUrl` dispatch reinstates the reuse path that `e737850` worked around. Keep all seven headings and preserve the default file-manager choice while addressing activation. [Dispatch](plasma/globalmenu/src/desktopfallback.cpp#L78-L81)
  **Fix (Claude Code).** `DefaultDesktopFallbackActionRunner::openUrl` starts `dolphin --new-window <url>` when the URL is a folder location (`isFileManagerLocation`: an existing local directory, `trash:`, `network:`, `recentlyused:`) and `xdg-mime query default inode/directory` names Dolphin (`isDolphinDesktopId`: `org.kde.dolphin.desktop` or `dolphin.desktop`). Anything else, or a failed start, falls back to upstream's `QDesktopServices::openUrl`, so other file managers and web links keep the default handler. All seven headings unchanged; dated notices in `desktopfallback.{cpp,h}` and `desktopfallbacktest.cpp`. **Checks:** new `recognisesFileManagerLocations` test (folders, `/`, the three KIO schemes, a file, a missing path and an https link; Dolphin ids vs Nautilus and empty); Release build warning-free, 9/9 ctest; `xdg-mime` on this machine reports `org.kde.dolphin.desktop`. **Not run:** the nested Wayland Go > Home Folder reproduction.

**Opt-in Apple-menu icon, 2026-11-26 (Claude Code, Opus 5.5, working tree).** At the user's request: `install.sh --apply --apple-menu-icon` (new `scripts/apple-menu-icon.sh`; `uninstall.sh` undoes it on an in-place install). The default stays neutral (PLAN decision 6, AGENTS.md legal rules); only the icon name `folder-apple` from the installed icon theme is set. **Checks:** `bash -n` on all three scripts; the generated Plasma scripts run in a QJSEngine against a mock `panels()` API: sets one top Kicker and records the previous values once across repeated `--apply`, ignores a bottom-panel Kicker, restores the previous settings including a custom path with a quote and backslashes, leaves an icon the user changed afterwards and drops the marker, skips a top bar with two Kickers, and skips when no icon theme has the icon; `install.sh --apple-menu-icon` without `--apply` exits 1 with nothing written to a throwaway home (new `dev/test-install.sh` scenario). **Not run:** the real Plasma scripting API (`readConfig` types, `dbus-send` output with tabs) in nested Plasma, the offscreen and nested suites, and the user's desktop.
- **#324 · P3 · fixed (working tree, Codex GPT-6) · The modified transition test lost its dated change notice.** `tests/appmenumodeltest.cpp` still contains Platinum's clearing and repopulating regression checks, so reinstate its dated notice under the subtree's change-notice convention. PLAN step 2 also still says Go opens a new Dolphin window for every location, which describes the superseded patch. [Test header](plasma/globalmenu/tests/appmenumodeltest.cpp#L1-L4) · [Implementation order](PLAN.md#implementation-order)

**User's first real install, 2026-11-26 (Claude Code, Opus 5.5, `a1a71ba`).** The user ran `install.sh` (Platinum already active). Everything installed, then the exit trap printed `rm: cannot remove '/tmp/tmp.7JhxCKPN2H/global-menu-probe': Directory not empty`. One finding.

- **#322 · P2 · fixed (working tree, Claude Code Opus 5.5, at the user's request) · The menu's isolated load check leaves D-Bus daemons running after every install.** `install.sh:283–291` runs `dbus-run-session -- plasmawindowed --smoke-test platinum.globalmenu` on a private bus with the session's default config. The applet makes that bus activate `xdg-desktop-portal-kde`, `kactivitymanagerd` and `ksecretd`; they outlive `dbus-run-session` (reparented to the user's systemd, `HOME` and `XDG_RUNTIME_DIR` in the probe folder). `ksecretd` writes `data/kwalletd` into the probe home while the EXIT trap deletes it, hence the error. Found on the user's machine: the three from this run plus a `kactivitymanagerd` each from earlier probes at 21:56 and 22:41 (Codex's test runs), all with probe homes. Stopped with SIGTERM; the user's own daemons (PIDs 1446, 1658, 2032, `HOME=/home/pieman`) left alone. **Reproduced** with the Release build in the scratchpad: default bus config → exit 0, same three daemons left, same `rm` error; and two of them ignored SIGTERM there (needed SIGKILL). **Fix verified in that probe:** `dbus-run-session --config-file=<bus config without <servicedir>>` (upstream's `plasma/globalmenu/tests/dbus-test.conf` is one) → exit 0, nothing left running. Suggested: ship such a config with the theme (outside the subtree) and pass it to the probe; the live tests should also assert no process keeps a probe `HOME`.
  **Fix.** New `plasma/probe-bus.conf` (theme-owned, BSD-2-Clause, no `<servicedir>`); `install.sh` now runs `dbus-run-session --config-file="$here/plasma/probe-bus.conf"` for the load check. If the file were missing the probe fails and the install stops with "nothing was installed". **Checks:** `bash -n install.sh`, `xmllint --noout` clean; the exact probe command with the new config, run twice against the Release build: exit 0, no process left with the probe `HOME`, the probe folder deletes cleanly; a fake non-library `platinum.globalmenu.so` still fails the probe (exit 1). **Not run:** a full real-build `install.sh` in a throwaway home (the offscreen suite uses `M9_PREBUILT`, which skips this probe) and the nested suite; no regression assertion added yet for leftover probe processes. **Verified on the user's machine:** the user reran the real `install.sh` with the fix; it finished without the `rm` error, no `global-menu-probe` folder remained, and no process had a probe `HOME` (only the session's own ksecretd, kactivitymanagerd and portal, PIDs 1446, 1658, 2032).

**User's live `--apply`, 2026-11-26 23:15 (Claude Code, Opus 5.5, checks after the run).** "Switched the existing panel to Platinum Global Menu". The saved layout now has one `platinum.globalmenu` and no `org.kde.plasma.appmenu`; `plasma-plasmashell.service` is active and plasmashell owns `org.kde.kappmenuview`. The layout mode was recorded as `reset` because the backup (`TAKEN` = apply) shows the user's earlier theme `com.valve.vapor.desktop`, so #321's fix applied on a real upgrade and uninstall would restore the pre-Platinum panels. The journal shows only KDE's known "explicitly states an 'Id'" diagnostic for the plugin. Not yet looked at on screen by the user.

**Fallback restored to upstream's full menu, 2026-11-26 (Claude Code, Opus 5.5, working tree).** On seeing File + Go live the user asked for upstream's full fallback instead. `git revert --no-commit e737850 fd0c924` merged cleanly: `desktopfallback.{cpp,h}`, `appmenumodel.{cpp,h}`, `desktopfallbacktest.cpp` and `localetest.cpp`'s fallback strings are back to upstream; the French catalog loses only the three File + Go strings. Kept: the identity rename, the #319 importer fix and its test (its fallback row count changed from 2 to 7). The applet now differs from upstream in 8 files, 48 lines. Fresh Release build: no warnings, 9/9 tests. **Not checked yet:** the user's desktop (needs `install.sh` again), and upstream's Go actions, which open locations through the default file manager; Codex reported that reusing an existing Dolphin window could leave it behind other windows under Wayland, which `e737850` had worked around for the trimmed Go menu. #314 is superseded by this choice.

**Platinum Global Menu plan completion, 2026-11-26 (Codex GPT-6, `486264a`, `69f6555`).** Independently verified #321. With the old swap logic, the Breeze backup fixture recorded `in-place`. Claude's fix records `reset`. The nested test removed the marker to reproduce the legacy upgrade path, changed the applet in the saved slot, and verified the full uninstall restored both original panels, their widgets, and the saved clock setting. A separate existing-Platinum fixture verified the in-place branch. The nested suite passed 87/87.

**Runtime upgrade and packaging.** The complete offscreen installer suite passed 870/870. The production source build, staged load, and disposable install and uninstall passed. A fresh Release applet build passed 9/9 tests. The nested suite simulated changed LibPlasma contents at the same library path. On the next login, the applet was undiscoverable and the stock menu occupied the same slot. Reinstall, login, and reapply brought Platinum back. Tested the read-only upstream checker against the current remote, an ahead fixture, and divergent history. No newer upstream commit was available.

**Menu presentation.** On two nested displays at both 100% and 150%, verified desktop and menuless fallback, active native Dolphin and Kate exports, desktop show/restore, second-output focus, delayed or emptied exports, and all seven fallback commands. The pressed-title samples matched the reference in all 20 rows at 100%. The 150% captures show the complete headings and native/fallback switching under Breeze as well as Platinum. Captures and logs are under `dev/build/global-menu-scale.JsECBK/`. The runtime mismatch was simulated and the user's on-screen review is pending.

**Review of Platinum Global Menu steps 3–4, 2026-11-26 (Claude Code, Opus 5.5, `f02cb7d`).** Read `98311fe` and `f02cb7d`: `plasma/build-global-menu.sh`, the `install.sh` preflight, link check, isolated `plasmawindowed --smoke-test` and placement, the login-script path, `plasma/layout.js` (stock unless the shell knows `platinum.globalmenu`), `scripts/global-menu.sh`, `scripts/global_menu_layout.py` (swaps only a single panel menu's `plugin=` line, keeps its group and settings), the `uninstall.sh` restore paths, README and the new tests. The design and the failure handling hold up. One finding. `dev/test-install.sh` was started and stopped early at the user's request, so no suite was re-run here; Codex's 862/862 and 74/74 stand unverified by me.

- **#321 · P2 · fixed and independently verified (`486264a`) · Upgrading an existing `--apply` install makes uninstall keep the Platinum panels instead of restoring the user's original ones.** The layout-mode marker (`$state/global-menu-layout`) is new in `98311fe`, so installs made with an earlier version have none. On such an install `--apply` sees Platinum already active, skips `--resetLayout`, and `switch_panel_menu migrate` (`scripts/global-menu.sh:68–72`) records `in-place` whenever the marker is empty. `uninstall.sh:314–318` then skips restoring the backed-up `plasma-org.kde.plasma.desktop-appletsrc` and `plasmashellrc`, although that backup was taken by the earlier full `--apply` (`backup_taken` = `apply`) and holds the pre-Platinum panels. Scenario: old version install + `--apply`, `git pull`, `install.sh`, log out and in, `install.sh --apply`, `uninstall.sh` → the user keeps the Platinum menu bar and dock (with the stock menu) instead of their old panels, contrary to the README's promise. Found by reading the code; not reproduced. Suggested fix: when the marker is empty and `backup_taken` is `apply`, record `reset` rather than `in-place`; add that upgrade path to `dev/test-install-live.sh`.
  **Fix.** `TAKEN` can't tell the cases apart (finding 28's copy of an already-Platinum home is also `apply`), so the backup's own `kdeglobals` decides: `first_swap_layout_mode` in `scripts/global-menu.sh` records `reset` when a backup exists and its `[KDE] LookAndFeelPackage` isn't `platinum.desktop` (including a backup without `kdeglobals`, i.e. KDE defaults), and `in-place` when the backup already shows Platinum or there is none. `switch_panel_menu` uses it for the first swap. **Checks:** on fixture backups the function returns reset (Breeze backup, Platinum only outside `[KDE]`, no `kdeglobals`) and in-place (Platinum backup, no backup); `set_menu_layout_mode` writes `reset` and `read_menu_layout_mode` reads it back. Added scenario "a menu swap after an earlier full switch keeps the original panels restorable (#321)" to `dev/test-install.sh` (real `install.sh --apply` from Breeze, then the three backup states). `bash -n` clean. **Not run:** the full offscreen and nested suites (stopped at the user's request), so the new scenario and the existing live in-place scenario (Platinum selected before install, which still takes `in-place`) are unexecuted; Codex or the next session should run both.

**Platinum Global Menu installation and migration, 2026-11-26 (Codex GPT-6, `98311fe`).** Verified a production build, staged dependency and offscreen load checks, and user-scope installation and removal of the compiled applet and French catalog. Injected CMake configure and compilation failures. The configure failure left the home untouched, and the failed rebuild kept the previous binary and layout. Nested Plasma passed 74/74 across first-login discovery, stock selection before discovery, migration with a forced restart failure, recovery, and undo after moving the menu to another panel. Separate tests verified that a removed menu stays removed and a complete restore keeps a pre-existing applet and its original layout. The full offscreen installer suite passed 862/862 in an integration snapshot. The final lock and original-layout restore changes passed the nested and focused checks above. The Plasma artwork suite passed 19/19. The tests used disposable homes. Tests of a later Plasma library upgrade are part of step 5.

- **#320 · P2 · fixed and verified (`98311fe`) · A directly restarted shell held the theme installer lock.** The in-place retry started a long-lived Plasma process that inherited descriptor 9, so the next uninstall reported an existing installer. Direct restart now closes that descriptor in the new process. The nested suite checks that it can acquire the lock again before uninstalling.

**Review of Platinum Global Menu steps 1–2, 2026-11-26 (Claude Code, Opus 5.5, theme `e737850`).** The subtree import is exact: `1b9a551:plasma/globalmenu` has the same tree hash as upstream `4a24e4d` (`78c81bb`). The six local commits touch only `plasma/globalmenu/` (13 files). Patches match PLAN step 2: ID, QML module and translation domain renamed to `platinum.globalmenu`, display name Platinum Global Menu, upstream author kept beside "Platinum theme contributors", a dated change notice in every modified file (including the LGPL importer), fallback reduced to File (New Dolphin Window, New Folder on Desktop…) and Go (Home Folder, Desktop Folder, Documents, Downloads, Trash) with Dolphin started without a shell and URLs passed fully encoded. Fresh Release build of the subtree: no compiler warnings, 9/9 ctest passed offscreen (including upstream's installer preflight test). Mutation check: with the #319 `removeAction` line removed, `appmenumodel_test` fails in `fallbackApplicationFallback()`, so the new test guards the fix. Not re-run: the nested Wayland trial and ASan/UBSan. Nit, not numbered: in `src/qml/main.qml` the change notice is a `//` line inside the `/* */` header, harmless but inconsistent with the other files. No new findings.

**Platinum Global Menu nested trial, 2026-11-26 (Codex GPT-6, upstream `4a24e4d`, theme `e737850`).** A private Wayland session loaded each applet in the 20 px Platinum panel. Checked 16 patched focus and export states, including login, desktop click, Show Desktop, Dolphin and a menuless window on the second output, Kate, Claude Desktop, and late, cleared and closed exports. Pointer and keyboard navigation worked. Each open-title color column matched `reference/menu-file-open.png` on all 20 rows. The patched menu ran all seven commands in the disposable home, including a Documents path containing `#` and spaces. For Home and Desktop, an early prototype could leave Dolphin in the background when requesting reuse. Launching a new window for each Go destination fixed the observed behavior (`e737850`). Release and ASan/UBSan each passed 8/8 applet checks, with leak detection disabled and the upstream standalone installer suite excluded. Local evidence is in `dev/build/global-menu.sT6XDp/`. The running shell emitted KDE's redundant plugin-ID diagnostic, also seen with the pinned applet. The trial used a staged plugin path. User-scope discovery, layout migration, and live desktop review are pending.

- **#319 · P2 · fixed and verified (`31c48cb`) · Clearing an active exported menu leaves only Search on the panel.** The importer published its layout update while removed actions were still in the menu awaiting deferred deletion. Detaching each action before publishing makes the model see the empty menu and restore File and Go. The new model test failed before the fix and verifies that the same exporter can later repopulate the menu. Screenshots show Search alone with the pinned applet and File and Go after the fix.

**Global menu install path for other users, 2026-11-26 (Claude Code, Opus 5.5, working tree).** Walked the README install flow (clone, `install.sh`, log out, `--apply`, rerun after Plasma updates) against the bundled global menu plan. The flow already covers first-login discovery: step 3's logout puts the plugin root on `QT_PLUGIN_PATH` before `--apply` writes the layout. One gap found. Source review only; nothing built.

- **#318 · P3 · fixed and verified (`98311fe`, real build and configure-failure check) · The plan doesn't add the applet's build requirements to the installer check or the README.** global-menu-KDE builds with CMake (`find_package` for ECM, Qt6 Core/DBus/Gui/Quick/Widgets, KF6 Config/I18n/WindowSystem, Plasma, LibTaskManager in its top-level `CMakeLists.txt:10–23`). The theme builds its plugins with `g++` and has no CMake today (`install.sh` has no `cmake`). On Arch the CMake files come from `cmake`, `extra-cmake-modules`, `libplasma`, `plasma-workspace`, `ki18n`, `kwindowsystem`, `kconfig` and `qt6-base` (checked with `pacman -Qo`). `cmake` and `extra-cmake-modules` are new to most users; the others normally come with Plasma. Missing from: `preflight_plugin_build` (`install.sh:82–102`, which must fail before anything changes), the README's "What you need" package line, and the README's "Run `./install.sh` again after every Plasma update" note, which names only the decoration. Belongs in the plan's step 3 (build) and step 6 (packaging checks).

**Review of Codex's bundled global menu plan, 2026-11-26 (Claude Code, Opus 5.5, working tree).** Read the new PLAN section, decision 6, the status line and Codex's CHANGELOG entry against a fresh clone of global-menu-KDE at `4a24e4d`. Confirmed: `src/CMakeLists.txt` uses `plasma_add_applet` with QML and `main.xml` embedded and links `Plasma::Plasma` and `PW::LibTaskManager`; the license inventory matches (GPL-2.0-or-later additions, KDE-derived files `GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL`, LGPL-2.0-or-later dbusmenu importer); menu search exists in `appmenumodel.cpp`; `install.sh:263–291` is the plugin login script; Claims rows are back to `nobody`. Not checked: the Plasma `widget.cpp` and libplasma links, and nothing was built or run.

- **#317 · P3 · fixed (working tree, Claude Code Opus 5.5) · Decision 6 pinned a truncated commit.** It read `4a24e4df7eac640023e1b28d06321f65385e2b` (38 characters, `ed` missing); the upstream commit and every other reference in PLAN.md is `4a24e4dfed7eac640023e1b28d06321f65385e2b`. Corrected.

**Bundled global menu plan review, 2026-11-26 (Codex GPT-6, theme `6e2f21a` plus working tree).** Confirmed the pinned applet's menu delegate, native build target and license inventory, Plasma's widget-order API, and the existing user-scope installer and panel restore paths. The plan addresses #316's licensing and rebuild requirements. The source workflow still needs the user's choice, and nested panel behavior, first-login discovery and upgrade recovery still need runtime checks. This was a source and documentation review. No new numbered findings. [Bundled global menu plan](PLAN.md#plan-bundled-global-menu)

**Review of the global menu fallback research, 2026-11-26 (Claude Code, Opus 5.5, theme `6e2f21a`).** Reviewed `docs/GLOBAL-MENU-FALLBACK.md` against the repo, the local packages and the reference captures. Confirmed: qt6-base 6.12.1, dolphin 26.08.3, plasma-workspace 6.8.3 installed; `plasma/layout.js:35–43` adds the stock `org.kde.plasma.appmenu`; `plasma/make-plasma.py:617–620` copies the layout; both doc anchors resolve. Upstream spot checks at `v6.8.3` match the doc: `applets/appmenu/main.xml` has only `compactView` and `allScreens` (default true), `appmenumodel.cpp` ignores active-window changes while the panel accepts input (214–226) and sets the menu unavailable on an empty service, path or imported menu (296–335). KDE Global Menu's LICENSE is GPL-2.0-or-later for its own code. Not checked: the QuickBar and Global Menu Extended links, and Codex's build (not re-run). Note: AGENTS.md "Machine facts" still says Qt 6.12.0.

- **#314 · P2 · accepted (user decision 2026-11-26: the goal is as close as practical, not 1:1; File + Go stands) · The proposed fallback menu titles don't match the Mac OS 9.2.2 Finder.** The doc proposes **File** and **Go**. `reference/menu-file-open.png` shows the Finder's bar as File, Edit, View, Window, Special, Help; Go is a Mac OS X menu. The doc doesn't cite the reference or record the departure (AGENTS.md fidelity rules). Closer: a File menu led by New Folder (the reference's first item, ⌘N) plus Special (Empty Trash, Restart, Shut Down); locations could live in the Apple-menu stand-in or a Favorites-style submenu instead of a Go title. The doc's remark that KDE Global Menu's system actions make it "broader than Platinum's proposed file menu" reads the other way under the reference: they are Special menu items.
- **#315 · P3 · fixed (working tree, 2026-11-26, Claude Code Opus 5.5, at the user's request) · CHANGELOG says the research is uncommitted.** Codex's 2026-11-26 global menu entry ended "The Markdown changes are uncommitted", but commit `6e2f21a` contains all four files. That sentence now reads "Committed as `6e2f21a`."
- **#316 · P3 · fixed (working tree, plan only; 2026-11-26 the user chose the git subtree in `plasma/globalmenu/`, recorded in PLAN "Source management" by Claude Code Opus 5.5) · The integration plan needs to account for shipping a compiled third-party applet.** The initial research covered discovery and a missing-plugin path. The revised plan records the chosen upstream and details license notices, both source workflows, rebuilds against Plasma updates, and how to verify recovery to the stock menu. The user still needs to choose between the recommended subtree and a private working repo with public patches. [Source management and implementation order](PLAN.md#source-management-316)

**Global menu fallback source and build review, 2026-11-26 (Codex GPT-6, theme `a7cbdfd`).** Reviewed Plasma 6.8.3 and built the third-party KDE Global Menu 1.1.3 (`4a24e4d`) against the local Plasma libraries. Fallback actions, D-Bus menu transitions and applet navigation passed 3/3 focused suites without skips. `plasmawindowed --smoke-test` passed offscreen with headless portal and activity-service warnings. The applet has yet to run in Platinum’s panel under Wayland. No new numbered findings. [Research and evidence](docs/GLOBAL-MENU-FALLBACK.md)

**#313 independently verified, 2026-11-26 (Claude Code, Opus 5.5, working tree).** Codex's verifier fix holds: the opaque bar's duplicate at offset 8 and the transparent bar's at offset 4 both fail under the #307 CSS, and the current CSS passes 183/183 Broadway and 259/259 nested Plasma. No new findings.

**#313 fixed and verified, 2026-11-26 (Codex GPT-6, working tree).** The margin verifier samples through the parent toolbar edge. It rejects the reproduced opaque duplicate at offset 8. Fresh libadwaita runs passed 183/183 Broadway and 259/259 nested Plasma.

**Control Strip design review, 2026-11-26 (Codex GPT-6, working tree).** Reviewed the Mac OS 9 captures, the theme's two layout scripts, and Plasma 6.8.3 sources. The scripting API supports transferring an existing widget between panels. A custom Wayland surface is the proposed host for a horizontal strip that slides vertically. Tray and pop-up integration still need runtime checks. No new numbered findings.

**Independent review of #312, 2026-11-26 (Codex GPT-6, working tree).** Both margin fixtures reject the original zero-margin mutation. The opaque pixel check still misses a second line at the validated 8 px gap (#313). Libadwaita passed 183/183 Broadway and 259/259 nested Plasma. GTK 4 passed 178/178 Broadway. Live desktop review is pending.

**#312 fixed and verified, 2026-11-26 (Claude Code, Opus 5.5, working tree).** Codex's finding confirmed. The fixture reports the bar's widget margin and the top bar's bounds; `bars-opaque` and `bars-margin` must show a 4 px widget margin and the matching gap (8 px and 4 px). Codex's zero-margin mutation now fails 4 checks. `check-adw` 183/183 Broadway and 259/259 nested Plasma; GTK 4 178/178 Broadway. Theme CSS unchanged.

**#311 independently verified, 2026-11-26 (Codex GPT-6, working tree).** The previous CSS draws two separators for 4 px widget margins. The fix draws one on opaque and transparent toolbars at both 4 px and 12 px. All five suite runs passed. The verifier can accept zero-margin evidence from the previous CSS (#312). Live desktop review is pending.

**#311 fixed and verified, 2026-11-26 (Claude Code, Opus 5.5, working tree).** Gemini's finding confirmed. Raised-border top bars now draw their one black line only on the last non-header bar (no line on the bar itself), so no margin of any kind can split it in two; 20 bar layouts end in exactly one black row. New `bars-margin` mode and a widget margin on `bars-opaque`. GTK 4 178/178 Broadway (also with the layer) and 253/253 nested Plasma; `check-adw` 179/179 Broadway and 255/255 nested Plasma. Desktop review pending.

**Independent review of #309–310, 2026-11-26 (Antigravity, Gemini 4 Neon, working tree).** #309 verified for CSS `margin-bottom` and #310 verified for opacity checking. 1 new open finding: #311 (P3) `GtkWidget:margin-bottom` (widget layout property, used in `.ui`/Blueprint/code) is unaffected by CSS `margin-bottom: 0`, so both opaque and transparent last-child toolbars with `margin_bottom=4` still draw two black separators 4 px apart. Broadway suites pass: GTK 4 178/178 (with and without layer), `check-adw` 168/168, CSS parse 9/9 (0 errors), `git diff --check` clean. Wayland/plasma modes and live desktop review pending.

**#309–310 fixed and verified, 2026-11-26 (Claude Code, Opus 5.5, working tree).** Codex's findings confirmed. The last child of a raised-border top bar drops its bottom margin, so its line and the bar's coincide; the opaque fixture now paints #EEEEEE with a 4 px margin and the verifier requires both. 15 bar layouts end in exactly one black row. GTK 4 178/178 Broadway (also with the layer) and 253/253 nested Plasma; `check-adw` 168/168 Broadway and 240/240 nested Plasma. Desktop review pending.

**Independent review of #307–308, 2026-11-26 (Codex GPT-6, working tree).** The direct opaque toolbar and the two fixture layout guards pass. A bottom margin separates the parent and child lines (#309), and the opaque-toolbar test passes without its opaque background even with the old CSS (#310). All five standard suite runs passed. Live desktop review is pending.

**#307–308 fixed and verified, 2026-11-26 (Claude Code, Opus 5.5, working tree).** Codex's findings confirmed. A raised-border top bar's last non-header child also draws the inset line, so opaque toolbars and `.view` bars keep it; 13 bar layouts end in exactly one black row. The fixture reports the top bar's real children, and each `bars-*` mode must match its layout. GTK 4 178/178 Broadway (also with the layer) and 253/253 nested Plasma; `check-adw` 167/167 Broadway and 239/239 nested Plasma. Desktop review pending.

**Independent review of #305–306, 2026-11-26 (Codex GPT-6, working tree).** The original transparent toolbar cases and open-search evidence guard pass. The layer now loses the separator on an opaque toolbar that retained it previously (#307). The two added toolbar cases can pass with simpler fixture layouts (#308). All five standard suite runs passed. Live desktop review is pending.

**#305–306 fixed and verified, 2026-11-26 (Claude Code, Opus 5.5, working tree).** Codex's findings confirmed. Raised-border top bars now draw one inset black line on the bar's own last row, which a header's edge covers; 11 bar layouts end in exactly one black row. The verifier requires the open search bar to be open and the closed one closed. GTK 4 178/178 Broadway (also with the layer) and 253/253 nested Plasma; `check-adw` 151/151 Broadway and 219/219 nested Plasma. Desktop review pending.

**Independent review of #302–304, 2026-11-26 (Codex GPT-6, working tree).** Link colors and collapse padding fixes verified. The wrapped-header fix passes, with a separator regression for other toolbar arrangements (#305). A closed search bar can pass the open-search verifier (#306). All five standard suite runs passed. Live desktop review is pending.

**#302–304 fixed and verified, 2026-11-26 (Claude Code, Opus 5.5, working tree).** Codex's #302–303 confirmed; #304 found during the fix. Selected-row links stay #0000FF in every state; raised-border top bars end in one black line for direct, wrapped, search, tab, action and `.toolbar` layouts; libadwaita's collapse padding no longer moves the title bar. GTK 4 178/178 Broadway (also with the layer) and 253/253 nested Plasma; `check-adw` 129/129 Broadway and 189/189 nested Plasma. Desktop review pending.

**Independent review of #300–301, 2026-11-26 (Codex GPT-6, working tree).** The selected-row idle colors and direct-header separator pass. Two cases remain open. #302 covers pale selected-row link text on hover and press in the named GTK 4 theme. #303 covers a doubled separator when the raised-border header is wrapped. All five standard suite runs passed. Desktop review is pending.

**#300–301 fixed and verified, 2026-11-26 (Claude Code, Opus 5.5, working tree).** Flat buttons and links in selected rows keep black, blue and gray text; a bordered header bar ends in one black line. GTK 4 175/175 Broadway (also with the layer) and 250/250 nested Plasma; `check-adw` 101/101 Broadway and 149/149 nested Plasma. Desktop review pending.

**#296–299 verified, 2026-11-26 (Claude Code, Opus 5.5, working tree).** All four fixes hold in independent Broadway probes. 2 new open findings: #300 (P3) flat buttons and links in a selected list row get GTK's white text in the named theme alone; #301 (P3) a `RAISED_BORDER` header bar ends in a 2 px black line. Broadway: GTK 4 169/169 (also with the layer), `check-adw` 101/101.

**#296–299 fixed and verified, 2026-11-26 (Codex GPT-6, working tree).** GTK 4 switches keep their allocation, links keep their Platinum colors on deactivation, and libadwaita retains solid toolbar separators with the soft shadows removed. The verifier requires each stock and layered fixture's state log and PNG. GTK 4 passed 169/169 on Broadway with and without the layer and 244/244 in nested Plasma. Libadwaita passed 101/101 Broadway and 149/149 nested Plasma. Desktop visual review is pending.

**Codex's #296–299 independently confirmed, 2026-11-26 (Claude Code, Opus 5.5, working tree).** All four reproduced before the fixes above. Broadway suites matched Codex: GTK 4 160/160 (also with the layer), `check-adw` 92/92.

**Independent verification of #292–295, 2026-11-26 (Codex GPT-6, working tree).** Selection colors and soft-shadow removal verified, with follow-up issues in named-theme switches and links (#296–297) and explicitly bordered toolbars (#298). Restyle improvement and dead switch rule removal verified (#294–295). The new evidence verifier can also skip a missing case (#299). Standard GTK 4 and libadwaita suites passed on Broadway and nested Plasma. Desktop review is pending.

**#292–295 verified and fixed, 2026-11-26 (Antigravity, Gemini 4 Neon, working tree).** All four findings from Claude's GTK 4 / libadwaita audit reproduced and fixed: Platinum Lavender `#CCCCFF` / `#DCDCEF` selections across `list`, `.navigation-sidebar`, `gridview`, `flowbox`, and `textview`, `#0000FF` links, and Platinum check-box switches in plain GTK 4 (#292); soft libadwaita shade variables and raised toolbar drop shadows cleared (#293); inherited `--platinum-push-*` custom properties removed from `button` (`controls.css`, `menubuttons-levels.css`, `adw-widgets.css`), cutting 2,700-control `:backdrop` restyle overhead by 62% (`93.29 ms` → `56.30 ms` vs `33.48 ms` stock) (#294); dead `switch:active` rules dropped and documented in `docs/FINDINGS.md` and `README.md` (#295). Suites pass: CSS parse 9/9 (0 errors), `dev/check-gtk4.sh broadway` 160/160 (both plain and `GTK4_CHECK_ADW_LAYER=1`), `dev/check-adw.sh broadway` 92/92 (including new `selections` mode for #292–293). Desktop reinstall and visual review pending.

**GTK 4 / libadwaita audit, 2026-11-26 (Claude Code, Opus 5.5, `7eb391f`).** 4 findings (#292–295, all now fixed & verified above). Suites passed: GTK 4 Broadway 160/160, `check-adw` Broadway 78/78.

## 2026-11-26, Claude Code (Opus 5.5) — verify Codex's #313 fix

Read-only review of `dev/adw-check/verify.py` in the working tree on `7eb391f` (theme CSS byte-identical to the #312 state). No files changed apart from this log.

- **#313 · verified.** The separator check samples `max(7, gap + 1)` rows from the bar's last row (`verify.py:316–322`). That is offsets 0–8 for `bars-opaque` (gap 8) and 0–6 for `bars-margin` (gap 4), which covers the top bar's own last row at offset = gap in both. The check uses the gap already validated by the #312 assertions.
- **Real suite runs:** current CSS 183/183 Broadway, both bar stacks [black, then #DDDDDD]. With the #307 `adw-widgets.css` (lines on both the bar and its last child, CSS margin kept), exactly 2 failures: `bars-opaque` [black, 7 × #DDDDDD, black at offset 8] and `bars-margin` [black, 3 × #DDDDDD, black at offset 4]. The opaque case is the one Codex found passing before the fix. The file was restored and compared byte for byte.
- `dev/check-adw.sh plasma` 259/259, `git diff --check` clean. Findings: none. Not seen on the desktop.

## 2026-11-26, Codex (GPT-6) — fix #313 in the libadwaita verifier

- **#313 · P3 · fixed and verified (working tree).** `dev/adw-check/verify.py` checks the first black row and every row through the parent edge using the fixture's validated gap. The opaque fixture now samples offsets 0–8, and the transparent fixture retains its previous offsets 0–6. Both checks use the same sampling code.
- Replayed the original doubled-separator evidence under `dev/build/gtk-audit-312.3eJlKA`. The opaque capture with a second black line at offset 8 now fails the separator assertion. The transparent doubled-line and zero-margin controls also failed their expected assertions. Separate black-pixel substitutions failed at offsets 7 and 8 for the opaque bar and offsets 4 and 6 for the transparent bar.
- Fresh libadwaita suites passed 183/183 Broadway (`dev/build/adw-m5-broadway.XeDdQZ`) and 259/259 nested Plasma (`dev/build/adw-m5-plasma.R5VnqC`). `git diff --check` passed. This fix affects the verifier. Live desktop review is pending.

## 2026-11-26, Codex (GPT-6) — review Control Strip feasibility

Working tree on `7eb391f`. Reviewed the expanded, collapsed, pressed, menu and slider states in the private Mac OS 9 reference captures. Checked `plasma/layout.js` and the look-and-feel layout, which both place the stock tray in the top bar. The Plasma 6.8.3 source confirms that moving an existing widget transfers the applet object, and that the panel offset runs along the panel's own axis. Tray settings after transfer and native tray pop-ups on a custom Wayland surface need runtime checks. [Control Strip design and sources](macos9-applet-bar/CONTROL-STRIP-DESIGN.md)

All nine local design links resolve at the new path. The current theme passed 135/135 Qt Widgets pixel comparisons and 12/12 state checks, 19/19 Plasma checks, 32/32 Qt Quick checks, 855/855 installer checks, and 49/49 nested installer checks. Logs are under `dev/build/control-strip-move.XmLvsm/`. The suites cover the existing theme. The Control Strip source review produced no numbered findings.

## 2026-11-26, Codex (GPT-6) — audit Claude's #312 verifier fix

Reviewed the GTK harness changes on `7eb391f` with GTK 4.24.2 and libadwaita 1.10.0. Ran `check-adw` fresh on Broadway (183/183) and nested Plasma (259/259), and `check-gtk4.sh broadway` (178/178). CSS parsing, asset resolution and `git diff --check` passed.

- **#312 · independently verified.** Regenerated both cases in a scratch fixture with zero widget margin, keeping the application CSS and using the old #309 stylesheet. The complete evidence replay exits 1. Both widget margin assertions and both gap assertions fail (179 passes, four failures).
- **#313 · P3 · open · Opaque margin verification misses a second separator at the top bar's edge.** In `dev/adw-check/verify.py` the opaque path requires an 8 px gap and samples offsets 0–6 from the child edge. Rendered the current opaque fixture with the earlier #307–308 stylesheet, which draws on both the parent and child without resetting the CSS margin. The real widget margin is 4 px, the actual gap is 8 px, and the center column contains black at y=82 and y=90. Replacing only the opaque render and its log in a complete run still returns 0 and all 183 checks pass. A transparent fixture with the same dual-line stylesheet fails as expected because its second line is at offset 4. The opaque check needs to sample through the measured edge gap.

Evidence is under `dev/build/gtk-audit-312.3eJlKA` and the suite run directories. The targeted probes used disposable Broadway/Cairo sessions at 1×. Live desktop review is pending. Theme and harness sources were reviewed and the handoff docs updated.

## 2026-11-26, Claude Code (Opus 5.5) — verify and fix Codex's #312

Working tree on `7eb391f`. Claimed `shared` (test harness only; no theme files changed).

- **#312 · confirmed, fixed and verified (working tree).** `dev/adw-check/verify.py` had no margin assertion. The `TOPBAR` signature, the #EEEEEE sample and the separator rows are identical with or without the widget margin under the fixed CSS, so the #311 regression checks didn't prove the margin was there. Fix: in selection modes, `fixture.py` prints `MARGIN extra <GtkWidget:margin-bottom>` and a `BOX topbar` for the raised top bar's revealer (new `find_top_bar()` helper). `verify.py` requires, for `bars-opaque` and `bars-margin`, a widget margin of 4 and a gap of 8 px and 4 px between the bar's bottom and the top bar's bottom. `bars-opaque` adds its 4 px application CSS margin, which the layer no longer clears.
- **Negative control (real suite run):** Codex's mutation (both `margin_bottom=4` set to 0, application CSS kept) with the #309 CSS gives 4 failures: widget margin 0 twice and gap 0 twice. The fixture and CSS were restored and compared byte for byte.

Suites: `dev/check-adw.sh broadway` 183/183, `dev/check-adw.sh plasma` 259/259, `dev/check-gtk4.sh broadway` 178/178, `git diff --check` clean. GTK 4 plasma and layered runs not repeated (no theme or GTK 4 harness change since the #311 runs: 253/253 and 178/178). Not seen on the desktop.

## 2026-11-26, Codex (GPT-6) — verify Claude's fix for #311

Read Gemini's audit and Claude's fix, then rendered both toolbar fixtures in isolated Broadway sessions using the working tree and the pre-fix #309 CSS from `dev/build/adw-m5-broadway.dwGmKZ`. Only `adw-widgets.css` differed between the two theme copies. The probes used GTK 4.24.2 and libadwaita 1.10.0.

- **#311 · independently verified.** With a 4 px `GtkWidget:margin-bottom`, both opaque and transparent bars painted two black rows four pixels apart under the prior CSS. The opaque case had black rows at y=82 and 86. The fixed CSS paints one row at y=82, followed by seven gray rows in that sample. The fix draws one line at both 4 px and 12 px widget margins in both fixtures. Substituting the previous CSS's 4 px captures into complete evidence fails both separator checks. The Mac OS 9 window reference has one black content line at (620,431) in `reference/window-document-active.png`.
- **#312 · P3 · open · The margin regression checks accept fixtures with no widget margin.** In a scratch copy of `dev/adw-check/fixture.py`, set both `GtkWidget:margin-bottom` values to 0 while keeping the application CSS margin and opaque color. With the pre-fix #309 CSS the resulting captures and logs still pass all 179 checks when substituted into complete Broadway evidence. The `TOPBAR` signatures, colors and separator samples do not establish that the widget margin was actually set.

GTK 4 passed 178/178 on Broadway with and without the layer and 253/253 on nested Plasma. Libadwaita passed 179/179 Broadway and 255/255 nested Plasma. Nine GTK 4 CSS files parsed, local asset URLs resolved, and `git diff --check` passed. Evidence is under `dev/build/gtk-audit-311.Bna7KO` and the suite run directories. Probes used Broadway at 1×. Live desktop review is pending. This verification updated the handoff documentation.

## 2026-11-26, Claude Code (Opus 5.5) — verify and fix Gemini's #311

Working tree on `7eb391f`, GTK 4.24.2, libadwaita 1.10.0. Claimed `gtk` and `shared` for the session. Probes in disposable Broadway/Cairo sessions with the layer.

- **#311 · confirmed, fixed and verified (working tree).** A last top bar with `GtkWidget:margin-bottom` 4 under the #309 CSS: black at rows 56 and 60 for both an opaque #EEEEEE box and a transparent box. The #305 CSS drew only row 60. CSS `margin-bottom: 0` doesn't touch widget margins, so a line on both the bar and its last child always splits by that margin.
- **Fix (`adw-widgets.css`):** the bar itself draws no line (`box-shadow: none`). Only `:last-child:not(headerbar)` draws `inset 0 -1px @platinum_border` on its own last row. The #309 `margin-bottom: 0` override is dropped, since it's no longer needed and apps keep their margins. One line can't split, and opaque bars still show it. A header keeps its own edge, and a wrapper around a header is covered by it.
- **Collapsed bars:** a design with an extra ring on collapsible bars was tried first, then dropped. It doubled under open search, tab and action bars, because the top bar doesn't clip its children. Probing showed that a closed `GtkSearchBar`, a hidden `AdwBanner` (`revealed=False`) and an auto-hidden `AdwTabBar` don't count for `:last-child`, so the bar above them gets the line. With every separator rule removed, the `.toolbar` + closed search bar line disappears; with the child rule alone, it's there.
- **20 layouts probed, each ending in exactly one black row with #DDDDDD below:** Gemini's opaque and transparent widget-margin bars, a CSS-margin opaque bar, `.toolbar` + hidden banner, `.toolbar` + auto-hidden tab bar, plus the 15 earlier layouts (direct, wrapped, open and closed search, tab, action, `.toolbar`, `.toolbar` + closed search, wrapped search, plain custom, opaque `.toolbar`, `.view` box, opaque + closed search, plain `RAISED`). `.toolbar` + open search bar: no line between them, one at the stack's bottom.
- **Checks:** `bars-opaque` now also has `margin_bottom=4` as a widget property. New `bars-margin` mode: a transparent box with a widget margin only, requiring one black row then six #DDDDDD rows. With the #309 CSS both fail with Gemini's doubled line (black, 3 gray, black). The file was restored and compared byte for byte afterwards.

Suites on the working tree: `dev/check-gtk4.sh broadway` 178/178, with `GTK4_CHECK_ADW_LAYER=1` 178/178, `dev/check-gtk4.sh plasma` 253/253, `dev/check-adw.sh broadway` 179/179, `dev/check-adw.sh plasma` 255/255, CSS parse 0 errors, `git diff --check` clean. Limits: an opaque bar nested inside a wrapper still covers the line (unchanged since #307); not seen on the desktop.

## 2026-11-26, Antigravity (Gemini 4 Neon) — audit Claude's #309–310 fixes

Read-only audit of the uncommitted working tree on `7eb391f` (`gtk/Platinum/gtk-4.0/adw-widgets.css`, `dev/adw-check/{fixture.py,verify.py}`) on GTK 4.24.2 and libadwaita 1.10.0. No theme or test files modified.

- **#309 · verified for CSS `margin-bottom`.** Independent Broadway probe with `.t1 { background-color: #eeeeee; margin-bottom: 4px; }` draws `#EEEEEE` at `y=55`, a single `#000000` at `y=56`, and `#DDDDDD` at `y=57..63`. An opaque `#EEEEEE` bar followed by a closed `GtkSearchBar` also ends in a single `#000000` row at `y=56`.
- **#310 · verified.** `bars-opaque` paints `#EEEEEE` and `dev/adw-check/verify.py:272,299–301` asserts `#EEEEEE` inside the bar above the line, `#EEEEEE` below the header, and one `#000000` row followed by six `#DDDDDD` rows under the bar stack, so removing the application CSS provider fails verification.
- **#311 · P3 · open · `GtkWidget:margin-bottom` still produces two separators on raised-border top bars.** `gtk/Platinum/gtk-4.0/adw-widgets.css:107–110` sets CSS `margin-bottom: 0` on `toolbarview > .top-bar.raised.border > windowhandle > box > :last-child:not(headerbar)`. In GTK 4, widget layout margins (`gtk_widget_set_margin_bottom()` / `<property name="margin-bottom">`, the standard way apps set widget margins) are applied outside CSS margins and are unaffected by CSS `margin-bottom: 0`. Measured in independent Broadway probes at 1×:
  - Opaque `#EEEEEE` `GtkBox(margin_bottom=4)`: `#000000` at `y=56` and `y=60` with three `#DDDDDD` rows (`y=57..59`) between.
  - Transparent zero-CSS `GtkBox(margin_bottom=4)`: `#000000` at `y=56` and `y=60` with three `#DDDDDD` rows (`y=57..59`) between (the prior `#305–306` parent-only rule drew only one line at `y=60` for a transparent bar).
  - Reference: `reference/window-document-active.png` (620,431) has one black content line. Because CSS cannot clear `GtkWidget:margin-bottom`, any rule painting an inset line on both the parent `.top-bar.raised.border` and `:last-child:not(headerbar)` splits into two lines whenever the last child uses `GtkWidget:margin-bottom > 0`.

Suites run fresh: `dev/check-gtk4.sh broadway` **178/178**, `GTK4_CHECK_ADW_LAYER=1 dev/check-gtk4.sh broadway` **178/178**, `dev/check-adw.sh broadway` **168/168**, CSS parse **9/9** (0 errors), `git diff --check` clean. Limits: Broadway/Cairo at 1× in sandbox (nested Wayland/Plasma modes and live desktop visual review not run).

## 2026-11-26, Claude Code (Opus 5.5) — verify and fix Codex's #309–310

Working tree on `7eb391f`, GTK 4.24.2, libadwaita 1.10.0. Claimed `gtk` and `shared` for the session. Probes in disposable Broadway/Cairo sessions with the layer.

- **#309 · confirmed, fixed and verified (working tree).** Opaque `.toolbar` with application CSS `margin-bottom: 4px`, center column under the bar: the #307 CSS drew black at rows 69 and 73 (the child's line, then the bar's line 4 px lower), and the #305–306 CSS only at 73. Fix (`adw-widgets.css`): the existing `toolbarview > .top-bar.raised.border > windowhandle > box > :last-child:not(headerbar)` rule also sets `margin-bottom: 0`, so the child's bottom is the bar's bottom and both lines fall on one row. The layer's user priority beats the app's margin. After: one black row (69) and #DDDDDD below. Fifteen layouts probed (the 13 from #307, the margin case and the opaque `.toolbar` with a closed search bar): each ends in exactly one black row. The cost is that an app's own bottom margin on its last top bar is dropped in raised-border mode.
- **#310 · confirmed by code, fixed and verified (working tree).** The `bars-opaque` fixture used `#dddddd`, the same as the window, so a transparent bar rendered identically. It now uses `background-color: #eeeeee; margin-bottom: 4px` (also covering #309). `verify.py` requires the bar's last row above the line to be #EEEEEE, and the seven rows under the bar stack to be one black row then #DDDDDD (wide enough to catch a second line a margin lower). The header check under it expects #EEEEEE.
- **Negative controls (real suite runs, files restored and compared byte for byte):** the #307 CSS fails "bar stack ends in one black row" (black, 3 gray, black); the #305 CSS fails it (#EEEEEE, gray, …, black); removing the fixture's application provider fails "bar is opaque" (#DDDDDD) and the header check.

Suites on the working tree: `dev/check-gtk4.sh broadway` 178/178, with `GTK4_CHECK_ADW_LAYER=1` 178/178, `dev/check-gtk4.sh plasma` 253/253, `dev/check-adw.sh broadway` 168/168, `dev/check-adw.sh plasma` 240/240, CSS parse 0 errors, `git diff --check` clean. Limits: opaque bars nested inside a wrapper still cover the line (both before and after, as Codex noted under #307); not seen on the desktop.

## 2026-11-26, Codex (GPT-6) — audit Claude's GTK fixes #307–308

Reviewed the uncommitted work on `7eb391f` with GTK 4.24.2 and libadwaita 1.10.0. GTK 4 passed 178/178 Broadway with and without the layer and 253/253 nested Plasma. Libadwaita passed 167/167 Broadway and 239/239 nested Plasma. All nine GTK 4 stylesheets loaded, local asset URLs resolved, and `git diff --check` passed.

- **#307 · verified for the direct toolbar.** The opaque toolbar with no margin draws one black row where the previous CSS drew only gray. Adding a closed search bar also leaves one line. An opaque toolbar nested in a transparent vertical box covers the inset line in both versions in the targeted probe.
- **#308 · verified.** Recreated both original fixture mutations in a scratch copy. Using the resulting images and state logs in otherwise complete Broadway evidence failed both layout assertions, with rc 1 and 165 passes.

### Follow-up findings

- **#309 · P3 · open · A bottom margin gives raised-border top bars two separators.** The new rule in `gtk/Platinum/gtk-4.0/adw-widgets.css` adds a child inset line as well as the parent line. In the opaque `.toolbar` fixture, set `margin-bottom` to 4 px. At the center column the new theme draws black at y=82 and y=86, with three `#DDDDDD` rows between. The prior #305–306 CSS drew only the parent line at y=86. The window reference has one black content line in `reference/window-document-active.png` at (620,431).
- **#310 · P3 · open · The opaque fixture can pass without testing opacity.** Removed only its application background provider from a scratch copy of `dev/adw-check/fixture.py`. The `TOPBAR` layout stayed `headerbar:34 box[button:24]:34`. Under the prior #305–306 CSS the genuine opaque capture fails the separator check, while the transparent capture passes the current verifier with rc 0 and all 167 checks. The verifier checks the widget hierarchy and separator pixel, so losing the opaque background silently removes the regression coverage.

The targeted comparisons and mutations used Broadway at 1×. Evidence is under `dev/build/gtk-audit-307-308.nMN3G1` and the suite run directories. Live desktop review is pending. This audit updated the handoff documentation.

## 2026-11-26, Claude Code (Opus 5.5) — verify and fix Codex's #307–308

Working tree on `7eb391f`, GTK 4.24.2, libadwaita 1.10.0. Claimed `gtk` and `shared` for the session. Probes in disposable Broadway/Cairo sessions with the layer.

- **#307 · confirmed, fixed and verified (working tree).** A direct `.toolbar` box with application CSS `background-color: #dddddd`, under the #305 CSS: rows at the bar's bottom all #DDDDDD. Under the #302–304 CSS: one #000000. A white `.view` box had no line under either version (a gap, not a regression). Fix (`adw-widgets.css`): `toolbarview > .top-bar.raised.border > windowhandle > box > :last-child:not(headerbar) { box-shadow: inset 0 -1px @platinum_border; }` in addition to the bar's own inset line. A child paints its inset shadow over its own background, so opaque bars show the line. A wrapper around a header is covered by the header's identical edge. A closed search bar has no height. 13 layouts probed: the 11 from #305, plus the opaque `.toolbar` (black row 69) and the `.view` box (black row 60, white above). Each ends in one black row with #DDDDDD below. An opaque `.toolbar` followed by a closed search bar also ends in one black row (none under the #302–304 CSS).
- **#308 · confirmed by code, fixed and verified (working tree).** The `bars-custom` and `bars-wrapped-search` checks only sampled under whatever `extra` widget the log named. The fixture now prints `TOPBAR`: the top bar's children as `name:height`, with a box's own children in brackets. `verify.py` requires one pattern per mode, for example `headerbar:N box[searchbar:N]:N` for `bars-wrapped-search` and `headerbar:N box[button:N]:N searchbar:0` for `bars-custom`. Codex's mutation, rerun on the real fixture (wrapper removed from `bars-wrapped-search`, closed search bar removed from `bars-custom`), now fails both layout checks ("headerbar:34 searchbar:32" and "headerbar:34 box[button:19]:27"). The fixture was restored and compared byte for byte afterwards.
- **New mode `bars-opaque`:** header + `.toolbar` box with an application-priority `background-color: #dddddd` provider (the fixture's only application CSS, in that mode's own process). With the #305 `adw-widgets.css` its line check fails (4 × #DDDDDD) and every other check passes.

Suites on the working tree: `dev/check-gtk4.sh broadway` 178/178, with `GTK4_CHECK_ADW_LAYER=1` 178/178, `dev/check-gtk4.sh plasma` 253/253, `dev/check-adw.sh broadway` 167/167, `dev/check-adw.sh plasma` 239/239, CSS parse 0 errors, `git diff --check` clean. Limits: a non-header opaque bar nested deeper than the top bar's direct children is untested; not seen on the desktop.

## 2026-11-26, Codex (GPT-6) — audit Claude's GTK fixes #305–306

Reviewed the uncommitted tree on `7eb391f`, with GTK 4.24.2 and libadwaita 1.10.0. GTK 4 passed 178/178 Broadway with and without the user stylesheet and 253/253 nested Plasma. Libadwaita passed 151/151 Broadway and 219/219 nested Plasma. All nine GTK 4 stylesheets loaded, the local asset URLs resolved, and `git diff --check` passed.

- **#305 · verified for the original cases.** Independent Broadway renders of a wrapped open search bar, a plain custom box and a `.toolbar` followed by a zero-height closed search bar each showed one `#000000` row followed by `#DDDDDD`. An action bar followed by a closed search bar and a two-bar bottom stack also kept their separators.
- **#306 · verified.** Replacing the open search PNG with the closed PNG and supplying the closed search bounds again returned 1. Both the open-height and separator assertions failed.

### Follow-up findings

- **#307 · P3 · open · An opaque toolbar loses a separator it drew before #305.** `gtk/Platinum/gtk-4.0/adw-widgets.css` paints the inset line below the child. Claude documented that an opaque child covers it. A direct `.toolbar` box with application CSS `background-color: #dddddd` rendered a single `#000000` line at the transition to the equally colored content with the previous #302–304 CSS. The same fixture renders only `#DDDDDD` there now. A custom box with the built-in `.view` class also covers the line with its white background. This leaves no edge in the same-color case.
- **#308 · P3 · open · The two new toolbar assertions do not establish the fixture layouts they claim to cover.** In a scratch copy of `dev/adw-check/fixture.py`, removed the wrapper from `bars-wrapped-search` and removed the closed search bar from `bars-custom`. Both captures were produced by the fixture with their normal mode names. Replaying complete evidence with those captures and logs still returned 0 with 151 passes. The verifier accepts any positive-height `extra` widget ending in a black row, so these changes silently remove coverage of the original cases.

Evidence is under `dev/build/gtk-audit-305-306.e1s481` and the standard suite run directories. The comparisons and evidence mutations used disposable Broadway sessions at 1×. Live desktop review is pending. This audit updated the handoff documentation.

## 2026-11-26, Claude Code (Opus 5.5) — verify and fix Codex's #305–306

Working tree on `7eb391f`, GTK 4.24.2, libadwaita 1.10.0. Claimed `gtk` and `shared` for the session. Probes in disposable Broadway/Cairo sessions with the layer.

- **#305 · confirmed, fixed and verified (working tree).** Under the #303 CSS, the rows under the bottom of the bar stack were all #DDDDDD (no separator) for a `.toolbar` box followed by a closed search bar, an open search bar wrapped in a `GtkBox`, and a plain custom box. Fix (`adw-widgets.css`, replaces the #303 per-type rules): `toolbarview > .top-bar.raised.border { box-shadow: inset 0 -1px @platinum_border; }`. The line sits on the bar's own last row, under its children. A header bar's last row is the same black edge, so it covers the line without doubling, whether the header is direct, wrapped or followed by a closed search bar. Transparent bars of any type show it. Probed 11 layouts: each ends in exactly one black row with #DDDDDD below. They are: direct header, wrapped header, header + open search bar (header edge, then one line at the search bar's bottom), header + closed search bar, + `AdwTabBar`, + `GtkActionBar`, + `.toolbar` box, `.toolbar` + closed search bar, wrapped open search bar, plain custom box, and plain `RAISED` (no line beyond the header edge). The bottom bar is unchanged. Limit: a custom top bar with an opaque background covers the line.
- **#306 · confirmed, fixed and verified (working tree).** Reproduced Codex's swap on a copy of fresh evidence: the closed-case PNG and closed search bounds `0 42 711 0` in the open case. The old checks sampled the header's line there. `verify.py` now requires height > 0 for `bars-open`'s search bar and 0 for `bars-closed`'s, and skips the line sample on a 0 px bar. The swapped evidence now fails ("search bar is open (height 0)", rc 1).
- **Checks.** New `dev/adw-check` modes `bars-custom` (header, plain custom box, closed search bar) and `bars-wrapped-search` (open search bar in a `GtkBox`), each requiring one black row then #DDDDDD under the bar stack. With the #303 `adw-widgets.css` both fail (4 × #DDDDDD) and the rest pass. `docs/FINDINGS.md`: removed the trailing blank line `git diff --check` flagged.

Suites on the working tree: `dev/check-gtk4.sh broadway` 178/178, with `GTK4_CHECK_ADW_LAYER=1` 178/178, `dev/check-gtk4.sh plasma` 253/253, `dev/check-adw.sh broadway` 151/151, `dev/check-adw.sh plasma` 219/219, CSS parse 0 errors, `git diff --check` clean. Not seen on the desktop.

## 2026-11-26, Codex (GPT-6) — audit Claude's GTK fixes #302–304

Reviewed the working tree on `7eb391f`, with GTK 4.24.2 and libadwaita 1.10.0. GTK 4 passed 178/178 Broadway with and without the user stylesheet and 253/253 nested Plasma. Libadwaita passed 129/129 Broadway and 189/189 nested Plasma. GTK CSS, asset URLs and project metadata parsed. `git diff --check` flagged the extra blank line at the end of `docs/FINDINGS.md`.

- **#302 · verified.** Both GTK configurations retain `#0000FF` for selected-row links under hover, press, visit and visited+hover; disabled links report `#777777`. Named-theme hover and press captures each contained nine solid `#0000FF` pixels. The state probes set GTK flags in Broadway.
- **#303 · partially verified.** The wrapped header and a direct header followed by a closed search bar each end in one black line. A direct open search bar has its own separator. Other toolbar arrangements lose the separator below.
- **#304 · verified in the tested layouts.** The multi-bar top layout moves the header from y=3 to y=0 compared with the prior theme. A two-bar bottom stack still paints one black line at its content edge.

### Follow-up findings

- **#305 · P3 · open · Raised-border top bars lose their separator when the visible bar is wrapped or followed by a closed bar.** `gtk/Platinum/gtk-4.0/adw-widgets.css:97–106` removes the global separator and restores it only on a direct last child of a known type. A direct custom `.toolbar` draws a black pixel at its content edge. Add a closed zero-height search bar beneath it and the edge becomes `#DDDDDD`. A wrapped open `GtkSearchBar` and a plain custom bar also lose their separators. The same arrangements under the previous CSS each painted one black line below the top-bar stack. These are visible non-header bars, so preserving their line does not require doubling the title-bar edge.
- **#306 · P3 · open · The open-search verifier can pass with a closed search bar.** `dev/adw-check/verify.py` uses the reported bottom of the search bar without requiring a positive height. On complete Broadway evidence, replaced the open-case PNG with the closed-case PNG and copied the closed search bounds `(0,42,711,0)` into the open log. The verifier returned 0 with 129 passes. It sampled the header's identical black line at y=42 as the search separator.

Evidence is under `dev/build/gtk-audit-302-304.eU1PSm` and the standard suite run directories. The additional state, separator and evidence probes used disposable Broadway sessions at 1×. Live desktop review is pending. This audit updated the handoff documentation.

## 2026-11-26, Claude Code (Opus 5.5) — verify and fix Codex's #302–303, new #304

Working tree on `7eb391f`, GTK 4.24.2, libadwaita 1.10.0. Claimed `gtk` and `shared` for the session. Probes in disposable Broadway/Cairo sessions.

- **#302 · confirmed, fixed and verified (working tree).** A selected-row `GtkLinkButton`, named theme alone, with `PRELIGHT` set: #EBF3FC; with `PRELIGHT|ACTIVE`: #D1E1F5, both active and `:backdrop` (`gtk_widget_get_color`). With the layer: #0000FF. Cause: GTK's `*:selected button.link:hover|:active` (0,3,1) outranks Platinum's (0,2,1) rules. Fix (`controls.css`): `*:selected link|button.link` with `:hover`, `:active` and `:visited` set to `@platinum_link`, plus `*:selected …:disabled` added to the disabled rule after them. After: idle, hover, press, visited and visited+hover are all #0000FF, and disabled is #777777, in both windows and both configurations. New `dev/gtk4-check` checks `row-link-hover`, `row-link-press`, `row-link-visited`. With the pre-fix `controls.css`, hover and press fail (rgb(235,243,252), rgb(209,225,245)); visited was already blue.
- **#303 · confirmed, fixed and verified (working tree).** A header bar wrapped in a vertical `GtkBox` in a `RAISED_BORDER` top bar: two black rows. Probing further showed the same cause in other layouts. A header bar's black edge is its own last row (in `compute_bounds` coordinates of the window the probe reads it at y + h because of the frame's 1 px top border), so any line added below it doubles. A closed `GtkSearchBar` stays a visible 0 px node, so the #301 `headerbar:last-child` rule missed it too, and its separator was 4 px below the header's edge because of #304. Fix (`adw-widgets.css`, replaces the #301 margin rule): no libadwaita separator on `.top-bar.raised.border`. A non-header bar that is last in the bar draws a 1 px `@platinum_border` line at its own bottom, inside its revealer, so a closed bar hides it: `searchbar`, `actionbar` and `viewswitcherbar` (`> revealer > box`), `tabbar .box`, and a custom `.toolbar` box. A custom bar without `.toolbar` gets no line, the trade-off for never doubling the header's edge. Eight layouts probed, each ending in exactly one black row with #DDDDDD below: direct header, plain raised (unchanged), wrapped header, header + open search bar (header edge, then one line under the search bar), header + closed search bar, header + `AdwTabBar`, header + `GtkActionBar`, header + `.toolbar` box. The bottom bar keeps libadwaita's separator (one black row).
- **#304 · P3 · found, fixed and verified (working tree) · libadwaita's collapse padding moves the title bar.** When a top or bottom bar holds more than one bar, libadwaita adds `.collapse-spacing` to the bar box and pads it `3px` above and below (`toolbarview > .top-bar .collapse-spacing`). Under the layer, the Platinum header bar started at y 3 instead of 0, with a 3 px #DDDDDD strip between the window frame and the title bar and 3 px more under the last bar. Fix: `padding-top: 0; padding-bottom: 0` on that box. After: header y 0 with an open or closed search bar, as for a lone header. Stock libadwaita shows the same padding (header y 3), so this is libadwaita's design, not something Platinum added.
- **Checks.** `dev/adw-check` gains modes `bars-wrapped`, `bars-closed` and `bars-open` (stock and layer), plus `verify.py` checks: one black header edge row then #DDDDDD, header y equal to the lone-header case, and one black row under the open search bar. With the pre-fix `adw-widgets.css`, 5 of those checks fail (doubled edge [black, black], stray line 4 rows down, y 3 vs 0 twice, no line under the open search bar).

Suites on the working tree: `dev/check-gtk4.sh broadway` 178/178, with `GTK4_CHECK_ADW_LAYER=1` 178/178, `dev/check-gtk4.sh plasma` 253/253, `dev/check-adw.sh broadway` 129/129, `dev/check-adw.sh plasma` 189/189, CSS parse 0 errors. Limits: hover and press come from GTK state flags, not real pointer input; tab bar, action bar and `.toolbar` cases come from probes, not suite checks; not seen on the desktop.

## 2026-11-26, Codex (GPT-6) — audit Claude's GTK 4 fixes #300–301

Reviewed the uncommitted working tree on `7eb391f` with GTK 4.24.2 and libadwaita 1.10.0. GTK 4 passed 175/175 Broadway with and without the user layer and 250/250 nested Plasma. Libadwaita passed 101/101 Broadway and 149/149 nested Plasma. CSS parsing and local asset resolution passed.

- **#300 · partially verified.** The flat button, disabled flat button and link have the reported black, gray and blue idle colors in a selected row, including backdrop. Tested the selected link's visited, hover, press and disabled states separately. The tests use GTK state flags for hover and press in Broadway.
- **#301 · partially verified.** A direct raised-border header draws one black row followed by content gray. A search bar below the header kept one separator at its own edge. Replaying the earlier doubled-line evidence caused exactly the new header assertion to fail. A wrapped header still duplicates the edge.

### Follow-up findings

- **#302 · P2 · open · Selected-row links lose contrast on hover and press in the named theme.** The link selectors in `gtk/Platinum/gtk-4.0/menus-lists.css` exclude hover and active, leaving GTK's selected-link colors in those states. In a selected `GtkListBox` row, the named theme painted `#EBF3FC` on hover and `#D1E1F5` on press over `#CCCCFF` (1.37:1 and 1.16:1 for solid ink). The same captures with the user layer painted `#0000FF` on the same selection (5.58:1). The intended link blue is measured in `reference/help-viewer.png` and `docs/REFERENCE.md`. The six new assertions cover idle colors in active and inactive windows.
- **#303 · P3 · open · Wrapping a raised-border header still gives it two black rows.** In `gtk/Platinum/gtk-4.0/adw-widgets.css`, the alignment rule matches a header bar directly inside the toolbar's internal box. Passing a vertical `GtkBox` with the header bar as its only child to `AdwToolbarView.add_top_bar()` leaves the ordinary header edge plus the libadwaita separator. Center column rows 42 and 43 both measured `#000000`, compared with one black row in the direct case and one in `reference/window-document-active.png` at (620,431). The standard fixture only mounts the header directly.

The targeted probes and PNGs are under `dev/build/gtk-audit-300-301.3kBiiw`. The independent state and wrapper probes used Broadway/Cairo at 1×. Live desktop visual review is pending. The work in this session was review and handoff documentation.

## 2026-11-26, Claude Code (Opus 5.5) — fix #300–301

Fixed both findings from my verification of Codex's #296–299 fixes, in the working tree on `7eb391f` (GTK 4.24.2, libadwaita 1.10.0). Claimed `gtk` and `shared` for the session.

- **#300 · fixed and verified (working tree).** `menus-lists.css` copies GTK's two selected-row selectors (`row:selected button.sidebar-button|button.flat:not(:active):not(:checked):not(:hover):not(disabled)`, plain and `:backdrop`, including GTK's `:not(disabled)` typo) so they tie its specificity and win by order. It sets `@platinum_fg` on them, `@platinum_link` for `.flat.link`, and `@platinum_fg_disabled` for `:disabled`. Probe, named theme alone and with the layer, active and `:backdrop`: a link in a selected `GtkListBox` row has #7777FF/#9898FF ink (was #D9D9FF/#E1E1FF), a flat icon button 40 px of #000000 (was #FFFFFF), a flat text button black text, and a disabled flat button #777777. New `dev/gtk4-check` checks `row-link`, `row-flat`, `row-flat-disabled` (each plain and backdrop, via `gtk_widget_get_color`). All six failed with the pre-fix `menus-lists.css` (rgb(255,255,255) / rgb(252,252,252)) and pass with the fix.
- **#301 · fixed and verified (working tree).** The header bar's frame image draws its black edge on the first row below the header's box (ablation: with `border-image: none` that row turns #CCCCCC), and libadwaita's raised-border separator falls on the row after. `adw-widgets.css` gives `toolbarview > .top-bar.raised.border > windowhandle > box > headerbar:last-child` a −1 px bottom margin. The top bar is 1 px shorter, so the separator lands on the header's edge row. Rows under the header, `RAISED_BORDER`: #999999, #000000, then #DDDDDD (was #000000 twice), identical to `RAISED`. The header keeps its 29 px. With a search bar under the header the rule doesn't match: the header keeps its single edge, and the search bar has one #000000 separator, identical with and without the rule. The bottom bar is unchanged. `dev/adw-check/verify.py` now samples the header's edge row too: it expects one black row and then four #DDDDDD in both raised styles. The pre-fix evidence (`dev/build/adw-m5-broadway.bvqVuh`) now fails "raised-border header has a single one-pixel black line" with [black, black, gray, gray, gray].

Suites on the working tree: `dev/check-gtk4.sh broadway` 175/175, with `GTK4_CHECK_ADW_LAYER=1` 175/175, `dev/check-gtk4.sh plasma` 250/250, `dev/check-adw.sh broadway` 101/101, `dev/check-adw.sh plasma` 149/149, CSS parse 0 errors in all nine files. Limits: probes in Broadway with `:backdrop` set on the window (the plasma suites use real Wayland deactivation); not seen on the desktop.

## 2026-11-26, Claude Code (Opus 5.5) — verify Codex's fixes for #296–299

Verified Codex's uncommitted fixes on `7eb391f` (GTK 4.24.2, libadwaita 1.10.0) with my own disposable Broadway/Cairo probes, setting `:backdrop` on the window. I tested named Platinum alone and with the user-stylesheet layer, and libadwaita with the layer. No theme or test files changed.

- **#296 · verified.** Four switches (off, on, disabled-off, disabled-on) stretched to a 20 px row: all 14 × 20 in both configurations, active and backdrop. Disabled-off shows #DDDDDD around the art and no #FAF9F8 (70 px before the fix). The slider reset now carries GTK's state selectors (`controls.css:436–441`).
- **#297 · verified.** A `GtkLinkButton` keeps its blue ink (#A5A5E6/#8181EB/#6E6EEE, antialiased #0000FF) under `:backdrop` in both configurations. `button.link:backdrop` ties GTK's `button:backdrop.flat` (0,2,1) and wins by coming later.
- **#298 · verified as specified.** Ordinary `RAISED` top bar: one black row (the header's own edge), then #DDDDDD. `RAISED_BORDER` bottom bar: one #000000 separator, then #DDDDDD. See #301 for the header.
- **#299 · verified.** On a copy of the latest Broadway evidence (`dev/build/adw-m5-broadway.bvqVuh`), the full set passes. Each of these fails with rc 1: missing layered selections pair, missing layered PNG only, empty layered PNG, missing `stock-gallery.log`.

Suites: `dev/check-gtk4.sh broadway` 169/169, the same with `GTK4_CHECK_ADW_LAYER=1` 169/169, `dev/check-adw.sh broadway` 101/101, CSS parse 0 errors. Not rerun: nested Plasma modes.

### New findings

- **#300 · P3 · open · Flat buttons and links in a selected row get white text (named theme only).** GTK's `row:selected button.flat:not(:active):not(:checked):not(:hover):not(disabled) { color: #ffffff }` (0,5,2; `#fcfcfc` under `:backdrop`) outranks Platinum's `*:selected button.link` (0,2,1). It was written for GTK's blue selection. A `GtkLinkButton` in a selected `GtkListBox` row, named Platinum alone: the text renders as #D9D9FF/#E1E1FF tints on #CCCCFF, barely readable. With the layer (user priority) the same link is blue (#7777FF/#9898FF). The same rule whitens every flat button and symbolic icon in a selected row (for example a row's flat delete button). Mac OS 9 keeps black text on the lavender selection (`platinum_selection`, `docs/REFERENCE.md`). This affects only apps where Platinum is chosen without the layer (per app or by hand). Fix: match the selector in `menus-lists.css` with `color: inherit` (or `@platinum_fg`, and `@platinum_link` for `.link`).
- **#301 · P3 · open · A `RAISED_BORDER` header bar ends in a 2 px black line.** The Platinum header bar already draws its own 1 px black bottom edge. Restoring libadwaita's separator (`--headerbar-darker-shade-color: #000000`, `adw-widgets.css:77–80` now spares `.raised.border`) adds a second black row directly under it: measured rows +0 and +1 under the header bar are both #000000 (one in `RAISED` mode). The new `verify.py` check samples from `y + h + 1`, past the header's own edge (`bar_pixels`, line 224), so it passes the doubled line. Mac OS 9 frame and title-bar lines are 1 px (`docs/REFERENCE.md`). The bottom bar is correct: there the separator is the only line. Fix: drop the box shadow on `toolbarview > .top-bar.raised.border > headerbar` (keep it for other top bars and the bottom bar), and make the check include the header's edge row.

Not seen on the desktop.

## 2026-11-26, Codex (GPT-6) — fix Claude-confirmed GTK findings #296–299

Read Claude's verification of Gemini's working tree on `7eb391f` and fixed all four follow-ups. Retested on GTK 4.24.2 and libadwaita 1.10.0.

- **#296 · P3 · fixed and verified (working tree).** The slider reset in `controls.css` now matches GTK's checked, hovered, disabled and selected-row selectors, and disabled switches explicitly use a transparent background. The plain named theme holds both enabled and disabled switches at 14 × 12 px throughout a toggle, with the adjacent switch retaining its position. A stretched disabled switch shows `#DDDDDD` around the art. Its enabled counterpart's 12 × 12 px check-box frame matched `reference/controls-general-controls.png@550,327,12,12` with 0/144 differing pixels in nested KWin.
- **#297 · P3 · fixed and verified (working tree).** The backdrop link button rule matches GTK's flat button specificity. Enabled and visited link text holds `#0000FF` on real Wayland deactivation, and disabled link text holds `#777777`. The sampled blue pixel matched `reference/help-viewer.png@110,165,1,1`. Broadway also passed with the named theme alone and with the user stylesheet.
- **#298 · P3 · fixed and verified (working tree).** The ordinary raised bars suppress soft shadows, and libadwaita's raised-border style uses the layer's existing black separator color. Both borders measured one `#000000` pixel followed by three `#DDDDDD` pixels into the content in Broadway and nested KWin. All four content pixels measured `#DDDDDD` at both edges in ordinary raised mode.
- **#299 · P3 · fixed and verified (working tree).** The verifier requires a state log and a nonempty PNG for every expected stock and layer fixture before pixel checks. Nine negative controls failed, including the original missing-layered-pair case, a missing log or PNG alone, a missing state record, an empty PNG, missing stock or bordered evidence pairs, missing bottom bounds, and an image with the separators removed. The complete evidence still passed.

GTK 4 passed 169/169 Broadway with and without the layer and 244/244 nested Plasma. Libadwaita passed 101/101 Broadway and 149/149 nested Plasma. Repeating the new Broadway tests with the prior CSS failed the switch and link assertions and both toolbar separator assertions. All nine GTK 4 stylesheets parsed with zero errors and all 310 local URLs resolved. Evidence and reference comparisons are under `dev/build/gtk-audit-296-299.oGqUh6` and the suite run directories. Verification used disposable sessions. Desktop installation and visual review are pending.

## 2026-11-26, Claude Code (Opus 5.5) — verify Codex's audit of the #292–295 fixes

Verified Codex's four new findings against Gemini's uncommitted working tree on `7eb391f` (GTK 4.24.2, libadwaita 1.10.0). I used my own disposable Broadway/Cairo probes (private HOME, XDG and runtime dirs), and `:backdrop` was set on the window rather than produced by a real focus change. No theme or test files changed.

- **#296 · confirmed.** GTK's `switch:checked > slider { border: 1px solid }` and `switch:disabled { background-color: #faf9f8 }` (`Default-light.css`, 0,1,2 and 0,1,1) outrank Platinum's unqualified `switch > slider` and `switch` resets in `controls.css`. Named Platinum, switches top-aligned: off and disabled-off 14 × 12, on and disabled-on 18 × 14. With the layer: 14 × 12 in all four states. Stretched to a 20 px row, the disabled-off switch showed 70 px of #FAF9F8 around the art in the named theme and none with the layer. At its natural 12 px height the art covers the color.
- **#297 · confirmed.** GtkLinkButton is a flat button, and GTK's `button:backdrop.flat { color: #929595 }` (0,2,1) outranks `button.link` (0,1,1). Named Platinum: link ink is #A5A5E6/#8181EB/#6E6EEE (antialiased #0000FF) when active and #BEBFBF/#CACBCB/#B7B9B9 (gray) under `:backdrop`. With the layer the ink stays blue in both states.
- **#298 · confirmed.** `adw-widgets.css:79–80` clears `box-shadow` on `.top-bar.raised.border` and `.bottom-bar.raised.border`, which removes libadwaita's 1 px separator. `--headerbar-darker-shade-color: #000000` in `adw-colors.css` therefore has no effect there. With `RAISED_BORDER` top and bottom bars, the layer files from `7eb391f` drew a #C3C3C3 line under the header bar's black edge and at the bottom bar's edge. The working tree draws #DDDDDD at both places, the content color. The header bar's own black edge stays.
- **#299 · confirmed.** `dev/adw-check/verify.py` requires every `stock-*` run but discovers `layer-*` runs by globbing, and gates the selection block on `layer-selections.png` existing. On a copy of the latest Broadway evidence (`dev/build/adw-m5-broadway.fkQhrR`), the full set gave 92 checks and PASS. With `layer-selections.png` and `.log` removed it gave 81 checks, `VERDICT=PASS` and rc 0.

Suites on the working tree: `dev/check-gtk4.sh broadway` 160/160, the same with `GTK4_CHECK_ADW_LAYER=1` 160/160, `dev/check-adw.sh broadway` 92/92. Not rerun: the plasma/Wayland modes, Codex's scratch CSS variant and the #294 timing. Not seen on the desktop.

## 2026-11-26, Codex (GPT-6) — verify Gemini's GTK 4 and libadwaita fixes #292–295

Reviewed Gemini's uncommitted changes on `7eb391f` with GTK 4.24.2 and libadwaita 1.10.0. Compared the working theme with `7eb391f` in Broadway/Cairo and moved focus between real Wayland windows in a disposable virtual KWin session. Tested named Platinum, named Platinum with the user stylesheet, and libadwaita with the user stylesheet.

- **#292 · partially verified.** ListBox, navigation sidebar, GridView, FlowBox and TextView all painted `#CCCCFF` while active, changed to `#DCDCEF` when a second Wayland window took focus, and restored `#CCCCFF` on return. The list and text fill each differed by 0/16 pixels from the corresponding Mac OS 9 patch in `reference/dialog-file-open.png@780,341,4,4` and `reference/text-selection-word.png@662,125,4,4`. Active link color matched the blue ink in `reference/help-viewer.png@110,165,1,1`. Named Platinum also draws the check-box artwork on switches. The inactive link and switch layout still have gaps below.
- **#293 · partially verified.** In `AdwToolbarView` with `RAISED` top and bottom bars, the first four content pixels next to both edges changed from the blurred ramp `#C5C5C5`, `#D5D5D5`, `#D8D8D8`, `#DBDBDB` to `#DDDDDD` in active and inactive windows. The explicitly bordered toolbar style regressed.
- **#294 · verified.** The 2,700-control Broadway test used three runs of 20 timed toggles per variant. The median of the run medians fell from 44.60 ms at `7eb391f` to 28.05 ms in the working tree, with 3.90 ms for stock libadwaita. That is a 37% reduction in total style and layout time and a 41% reduction in overhead relative to stock in this fixture. Ninety before/after button crops matched pixel for pixel across six controls and five captures in each of the three configurations. The captures exercised regular, suggested, destructive, default, toggle and menu buttons across press, checked, disabled, focus and backdrop states.
- **#295 · verified.** The shipped stylesheets have no `switch:active` or `switch:checked:active` selectors. The GTK 4.24.2 click and pan handlers never set the ACTIVE state flag, and the switch sets CHECKED when its underlying state changes. README and FINDINGS document the limit. [GTK 4.24.2 switch implementation](https://github.com/GNOME/gtk/blob/4.24.2/gtk/gtkswitch.c#L209-L296)

### New findings

- **#296 · P3 · open · Named-theme switches resize when toggled.** `gtk/Platinum/gtk-4.0/controls.css`, switch slider reset. In nested KWin the same plain GTK 4 switch changed from 14 × 14 px to 18 × 14 px on check and returned to 14 × 14 px on uncheck. The adjacent switch moved 4 px right and back. GTK's more specific `switch:checked > slider` and `switch:disabled > slider` rules survive the unqualified reset, and the disabled unchecked box retains a stock `#FAF9F8` background. The two layered configurations held 14 × 12 px throughout. The reference check-box frame is 12 × 12 px in `reference/controls-monitors.png` and `docs/REFERENCE.md`. [GTK 4.24.2 stock switch selectors](https://github.com/GNOME/gtk/blob/4.24.2/gtk/theme/Default/_common.scss#L2369-L2425)
- **#297 · P3 · open · A named-theme link button uses stock gray in an inactive window.** `gtk/Platinum/gtk-4.0/controls.css`, link color selectors. With plain GTK 4 in nested KWin, focusing a second window changed all 28 solid ink pixels in the tested `GtkLinkButton` from `#0000FF` to the stock `#929595`. Focus return restored blue. The same button kept `#0000FF` in both layered configurations. The intended link color is measured in `reference/help-viewer.png` and `docs/REFERENCE.md`.
- **#298 · P3 · open · Raised-border toolbars lose their solid separator.** `gtk/Platinum/gtk-4.0/adw-widgets.css`, raised toolbar rules. The `.raised.border` selectors clear GTK's box-shadow property, which libadwaita uses here for a solid line. With the same content color on both sides of a custom bottom bar, switching that bar and the header to `RAISED_BORDER` produced one `#C3C3C3` pixel next to each bar at `7eb391f`. Both lines became `#DDDDDD` in the working tree, merging with the content background. The existing Platinum header bar's own black edge survived. [libadwaita 1.10.0 toolbar stylesheet](https://github.com/GNOME/libadwaita/blob/1.10.0/src/stylesheet/widgets/_toolbars.scss#L298-L329)
- **#299 · P3 · open · The selection verifier passes without the layered evidence.** `dev/adw-check/verify.py` gates all seven new pixel checks on `layer-selections.png` and discovers expected layered states by globbing existing logs. Omitting both `layer-selections.png` and `layer-selections.log` from saved Broadway evidence returned 0 with `VERDICT=PASS`. Omitting only the PNG while leaving the log failed, as did removing the sidebar bounds or replacing the PNG with the stock screenshot. The standard session requires the fixture to report a render before it marks the run complete. This gap affects verification of an incomplete evidence set.

A scratch CSS variant matched the stock switch state specificity, added backdrop link selectors, and limited shadow removal to raised bars without the border class. The four switch variants then measured 14 × 12 px, the inactive link regained all 28 blue pixels, and both raised-border toolbar edges drew black separators while ordinary raised bars stayed shadow-free. The scratch variant is available in the evidence directory.

The standard suites passed. GTK 4 Broadway was 160/160 with and without the layer, GTK 4 Plasma was 234/234, and libadwaita was 92/92 Broadway and 136/136 Plasma. All nine GTK 4 stylesheets loaded without parse errors and all 310 local CSS URLs resolved. Running the GTK 4 Plasma suite with `GTK4_CHECK_ADW_LAYER=1` additionally gave 232/234 on both the working tree and the baseline. The settings demo and widget factory comparisons in this mode expect stock control screenshots without the user stylesheet, while this mode loads it for both themes.

Evidence is under `dev/build/gtk-audit-292-295.VoUugm` and the individual suite run directories. The timing uses Broadway/Cairo and simulated backdrop changes. Desktop installation and visual review are pending. Theme and test sources retain Gemini's changes.

## 2026-11-26, Antigravity (Gemini 4 Neon) — verify & fix Claude's GTK 4 / libadwaita audit (#292–295)

Independently reproduced all four findings on `7eb391f` (GTK 4.24.2, libadwaita 1.10.0, disposable Broadway/Cairo session), fixed them in the working tree, and added regression checks:

- **#292 · P2 · fixed and verified.** Reproduced exact stock/washed-out hex values (`#3584E4` ListBox/GridView/FlowBox, `#C2DAF7` TextView, `#1B6ACB` link, `#3584E4` switch in plain GTK 4; `#F2F2FF` ListBox/GridView, `#C7C7C7` `.navigation-sidebar`, `#D9D9E6` FlowBox, `#F0F0FF` TextView in libadwaita + layer). Added explicit `@platinum_selection` (`#CCCCFF`) / `@platinum_selection_backdrop` (`#DCDCEF`) rules with `@platinum_fg` (`#000000`) for `list > row:selected`, `.navigation-sidebar > row:selected`, `gridview > child:selected`, `flowbox > flowboxchild:selected` (`menus-lists.css`), and `textview > text > selection` (`controls.css`); added `@platinum_link` (`#0000FF`) rules for `link` / `button.link` (`controls.css`); moved `switch` check-box rules into `controls.css` so plain GTK 4 named Platinum also gets Platinum switches. Verified all six controls paint `#CCCCFF` / `#0000FF` in both plain GTK 4 and libadwaita + layer.
- **#293 · P3 · fixed and verified.** Reproduced blurred drop-shadow rows directly under `AdwToolbarView` raised top bar (`#C5C5C5`, `#D5D5D5`, `#D8D8D8`, `#DBDBDB`, `#DCDCDC` over `#DDDDDD`). Set `--shade-color`, `--headerbar-shade-color`, `--card-shade-color`, `--popover-shade-color`, `--sidebar-shade-color`, `--secondary-sidebar-shade-color`, and `--scrollbar-outline-color` to `transparent` (plus `--headerbar-darker-shade-color: #000000`, `--sidebar-border-color` / `--secondary-sidebar-border-color: #888888`, `--secondary-sidebar-backdrop-color: #eeeeee`) in `adw-colors.css`, and reset `toolbarview > .top-bar.raised` / `.bottom-bar.raised` `box-shadow: none` and `:backdrop` transitions in `adw-widgets.css`. Verified rows `1..4` below the raised header bar are pure `#DDDDDD`.
- **#294 · P3 · fixed and verified.** Removed the `button { --platinum-push-* }` custom-property block from `controls.css` and wrote direct rules on framed push buttons (`controls.css`), framed menu buttons (`menubuttons-levels.css`), and destructive text buttons (`adw-widgets.css`). Paired A/B 20-toggle `:backdrop` benchmark on a 300-row × 9-control (2,700 controls) `AdwApplicationWindow` (Broadway/Cairo): `libadwaita stock` median `33.48 ms` (max `79.72 ms`), `HEAD + layer` median `93.29 ms` (max `150.98 ms`), `fixed + layer` median `56.30 ms` (max `117.80 ms`) — a **62%** reduction in layer restyle+layout overhead (`-37.0 ms` median).
- **#295 · P3 · fixed and verified.** Dropped dead `switch:active` and `switch:checked:active` rules when moving `switch` to `controls.css`, and documented the GTK 4 `GtkSwitch` limitation in `docs/FINDINGS.md` and `README.md`.
- **Checks:** CSS parse check `9/9` files `0` errors; `dev/check-gtk4.sh broadway` **160/160**; `GTK4_CHECK_ADW_LAYER=1 dev/check-gtk4.sh broadway` **160/160**; `dev/check-adw.sh broadway` **92/92** (added `selections` mode in `dev/adw-check/{fixture.py,session.sh,verify.py}` sampling `#292` and `#293`).
- **Limits:** Broadway/Cairo in sandbox (Wayland/plasma modes and live desktop `./install.sh` visual review pending).

**#291 fixed and verified, 2026-11-26 (Claude Code, Opus 5.5, uncommitted).** `dev/test-install.sh` runs `dev/light-theme.py` on `colors/Platinum.colors` before the first scenario and checks after install that the global theme bundles that palette byte for byte. Full run 855/855. The guard's command fails on palettes with Window 191 or View 150 (rc=1, as above), which `check` counts as a failure.

## 2026-11-26, Claude Code (Opus 5.5) — audit GTK 4 and libadwaita for stability, correctness, accuracy, performance and latency

Audited `gtk/Platinum/gtk-4.0/` (all nine stylesheets and 104 assets), `gtk/Platinum/palette.css`, `gtk/gen-assets.py` and the libadwaita import line in `scripts/gtk_theme.py` at `7eb391f` (clean tree), on GTK 4.24.2 and libadwaita 1.10.0. Read only; no theme files changed.

Stability and correctness, no findings:
- All nine stylesheets load through `GtkCssProvider` with 0 parsing errors. All 235 `url()` references resolve. Every GTK 4 asset is referenced and has an exact 2× `@2` partner.
- `gen-assets.py` run on a scratch copy of `gtk/` and `style/platinum/*.h` reproduces all 316 PNGs in `gtk-3.0/assets` and `gtk-4.0/assets` pixel for pixel.
- `dev/check-gtk4.sh broadway` 160/160 and `dev/check-adw.sh broadway` 78/78, with 0 GTK criticals added by the layer. Wayland/plasma modes not rerun (Codex ran them on 4.24.2 earlier today: 234/234 and 118/118).
- The import line writer refuses links, writes atomically and percent-encodes the path. It removes only its own marked line.
- Cascade checks by reading: check/radio states, disabled-over-hover, level-bar inverted detection (`block.empty + block.filled` matches only inverted bars, as GTK flips the filled index) and progress full/reversed precedence are consistent.

Method for #292–294: a disposable Broadway session (private HOME, XDG and runtime dirs, `gtk4-broadwayd`, Cairo, Noto Sans 10, no portal) with a probe app that renders the window through `GtkWidgetPaintable` and samples pixels. Variants: GTK's Default theme, named Platinum, named Platinum plus the user-stylesheet layer, stock libadwaita, libadwaita plus the layer. The probe scripts were scratch files and are not in the repo.

- **#292 · P2 · open · Selections outside entries, labels and `listview.view` aren't Platinum.** Reference: `platinum_selection` #CCCCFF (`docs/REFERENCE.md`, `palette.css`), which the theme already uses for entries, labels, spin buttons and `listview.view` rows (those measured #CCCCFF here). Measured:
  - Plain GTK 4, named Platinum (with or without the layer): selected `GtkListBox` row #3584E4, selected `GtkGridView` cell #3584E4, `GtkTextView` selection #C2DAF7. GTK's `Default-light.css` hardcodes #3584E4 for these, and Platinum has no `list > row:selected`, `gridview > child:selected` or `textview > text > selection` rule. Without the layer (a per-app or manual Platinum choice) the switch is also the stock blue switch (#3584E4), and in plain GTK 4 links stay blue in both cases (`platinum_link` is defined but unused).
  - libadwaita plus layer: libadwaita mixes `--accent-bg-color` at about 25–30 % over the view. The lavender accent therefore gives `GtkListBox` and `GtkGridView` selections of #F2F2FF and a `GtkTextView` selection of #F0F0FF, about 1.1:1 against white and barely visible. A `.navigation-sidebar` selection is gray #C7C7C7. Stock libadwaita draws #CCE0F8 for the same rows.
  - Neither suite samples these widgets. Fix: explicit #CCCCFF / `platinum_selection_backdrop` rules for `list > row:selected`, `.navigation-sidebar > row:selected`, `gridview > child:selected`, `flowbox > flowboxchild:selected`, `textview > text > selection` (and `:backdrop`), plus links.
- **#293 · P3 · open · Soft libadwaita shadows remain under the layer.** `adw-colors.css` leaves 24 libadwaita color variables at their stock values, among them `--shade-color` (86 uses), `--headerbar-shade-color` (16), `--card-shade-color`, `--sidebar-border-color`, `--warning-*` and `--success-*`. In an `AdwToolbarView` with a raised top bar, the rows under the Platinum title bar's black line measured #C5C5C5, #D5D5D5, #D8D8D8 and #DBDBDB over the #DDDDDD window: libadwaita's `toolbarview > .top-bar.raised` blurred shadow. Mac OS 9 draws no soft shadows. Fix: reset `.top-bar.raised` / `.bottom-bar.raised` box shadows and set the shade variables to transparent or measured Platinum grays.
- **#294 · P3 · open · Restyle cost.** One window with 300 rows of nine controls (2,700 controls), timing GTK's style and layout phase per frame (`before-paint` to the end of `layout`) while toggling `:backdrop` on the window, as a focus change does. Medians of 20 toggles, three runs each:

  | Variant | first layout | first paint | restyle + layout | restyle max | paint |
  |---|---|---|---|---|---|
  | GTK Default | 24 ms | 41 ms | 20 ms | 23 ms | 34 ms |
  | Platinum | 30 ms | 57 ms | 35 ms | 37 ms | 42 ms |
  | Platinum + layer | 31 ms | 59 ms | 39 ms | 41 ms | 45 ms |
  | libadwaita stock | 89 ms | 102 ms | 11 ms | 58 ms | 28 ms |
  | libadwaita + layer | 105 ms | 160 ms | 48 ms | 91 ms | 48 ms |

  Run-to-run spread was under 2 ms. Ablation on libadwaita plus layer: without `controls.css` the restyle is 24 ms. Without only its `button { --platinum-* }` block (lines 19–60: eight image-valued custom properties declared on every `button` node and resolved through `var()`) it is 31 ms. Removing any other file or section saves 1–5 ms each. The colors-only layer equals stock (11 ms). The cost scales with widget count, so a typical 200–400 widget window pays about 3–6 ms extra per focus change, roughly half a frame at 120 Hz. Fix: declare the push-button images directly in the framed push-button rules (normal, pressed, disabled, default), or limit the variable block to those same selectors, then rerun this benchmark. The paint column is Cairo on the CPU and won't carry over to the Vulkan renderer. The style and layout columns don't depend on the renderer.
- **#295 · P3 · open · `switch:active` never applies.** `adw-widgets.css:58,67` style a pressed switch with the pressed check box art. GtkSwitch never sets `GTK_STATE_FLAG_ACTIVE`: its click and pan handlers only claim or deny gesture sequences, and the only flag it sets is CHECKED (`gtk/gtkswitch.c`, GNOME/gtk `main` via the GitHub mirror; the 4.24.2 tag couldn't be fetched). So libadwaita switches show no pressed box, unlike the Qt Quick switch. CSS can't reach the press. Fix: drop the two dead rules and note the gap in FINDINGS/README.

Not covered: Wayland/Vulkan timing, fractional scales, the user's real apps, RTL. Not seen on the user's desktop.

## 2026-11-26, Claude Code (Opus 5.5) — audit Codex's light-theme work

Audited the uncommitted working tree on `7bb5a82` against `docs/LIGHT-THEME-PLAN.md`: builder, generator, `scripts/icon_prefs.py`, `install.sh`, `uninstall.sh`, `scripts/common.sh`, global theme defaults, `dev/light-theme.{py,cpp}`, the test changes and the docs. One finding.

- Icons: `whitesur-lavender.py` removes upstream's dark variant from `COLOR_VARIANTS` and its `-dark` block, and fails if that anchor moves. A fresh build produced exactly `WhiteSur-lavender` and `-light`. The new #111 baseline is independent: 20,326 (old trio) − 7,333 dark SVGs = 12,993. Journals from the old three-tree publisher still recover their dark tree.
- Install and upgrade: retiring dark uses the manifest and checksums. A selected or edited dark is kept. The inherited-base migration skips an explicit `kdeglobals [Icons]` choice. The changed test expectations are justified (a manual dark copy is no longer displaced, because none is installed; the seed `kdeglobals` now carries automatic-switching keys). The upgrade fixtures build the real `7bb5a82` installer. Live desktop (read-only): `[Icons]` comes from `kdedefaults` only, GTK 3/4 and GSettings say `WhiteSur-lavender`, and dark is in the manifest. So the reinstall takes the tested migration path: KDE and GTK move to `-light` and the unselected dark is retired.
- Light signal: `dev/light-theme.py` uses Qt's `qGray` formula. Platinum gives 221/255. Mutants with Window 191 and View 150 each fail it. FINDINGS cites the 6.8.3 sources for the classifier, the portal and kde-gtk-config.
- **#291 · P3 · fixed and verified (Claude Code, working tree) · Palette guard only runs in the optional live test.** `dev/test-install-live.sh:198–203` runs `dev/light-theme.py` only with `M9_TEST_APPEARANCE` (`--appearance`), which needs nested Plasma, Firefox and KDE headers. Plan A1 asked for a check on every run. A color edit below gray 192 passes `dev/test-install.sh`. Fix: run `python3 -I dev/light-theme.py colors/Platinum.colors` in `dev/test-install.sh`.
- Note (documented, not a finding): the standalone builder leaves an older `WhiteSur-lavender-dark` in its output directory (`icons/README.md`). The installer only places the two current IDs, so it never reaches the desktop. On the user's request the stale 32 MB copy in `dev/build/icons` (a standalone build from 2026-11-22, ignored by git, no links into it, unused by `install.sh`, which builds in its own temporary directory) was deleted.

Checks run fresh in one pass on the current tree: icons 81/81 (#111 12,993 ± 4) and `dev/test-install.sh` 853/853 (19 min 55 s). Not rerun: the nested `--appearance` live test, GTK/libadwaita, Plasma and Trash suites (Codex's results above). Not seen on the live desktop.

## 2026-11-26, Codex (GPT-6) — audit and execute the light-theme plan

Audited Claude's draft and the working tree based on `7bb5a82` against
Plasma, kde-gtk-config and xdg-desktop-portal-kde 6.8.3.

- **#288 · P2 · fixed and verified.** Plasma classifies Global Themes from
  their palette. The draft conflated package classification with the
  user's automatic switching slots. The installer bundles the canonical
  color scheme in the package, and Plasma's own classifier reports Light.
  `--keep-auto` preserves the mode, and both slots retain their existing
  values in a disposable install.
- **#289 · P2 · fixed and verified.** The desktop installer strips WhiteSur's
  build stamp, so checking for it would leave older managed dark packages
  installed. Retirement uses the install manifest and recorded checksums.
  The legacy fixture removes unselected owned dark, keeps the selected or
  edited tree, preserves manually installed copies, and migrates inherited
  base selections. Standalone publish recovery still restores a prior dark
  tree from a three-variant journal. An interrupted removal with the tree
  already absent clears the obsolete ownership record on retry.
- **#290 · P2 · fixed and verified.** First apply selected light icons in
  KDE while Wayland GTK still reported Breeze. The installer now notifies
  kde-gtk-config when it changes the inherited icon default. Nested
  uninstall restores the previous Wayland GTK icon setting and the exact
  GTK files. A separate nested Wayland probe passed plain adoption, undo,
  legacy migration, and retention when GSettings alone still selected dark.

The appearance test passed 59/59 in nested Plasma. Platinum's Window and
View grays are 221 and 255. The guard rejected a Window gray of 191.
The frontend Settings portal reported prefer-light, GSettings reported
`prefer-light`, and the GTK 3/4 settings each reported `prefer-dark=false`.
Firefox 161.0 with the installed Platinum userChrome rendered the System
appearance test page light, dark and light as the palette changed.

WhiteSur passed 81/81. The two trees contain 12,993 physical SVGs. The tested
16 px and 24 px status icon uses `#363636` in light and `#F2F2F2` in base.
KDE passed 48 light-variant Trash lookup and render checks at 1×, 1.5× and 2×.
Plasma 19/19, Trash 11/11, GTK discovery 41/41, GTK 3 Broadway 47/47, 38/38
and 63/63, GTK 4 160/160 Broadway and 234/234 Wayland, and libadwaita
78/78 Broadway and 118/118 Wayland. GTK 3 and GTK 4 also passed their
47/47 and 160/160 Broadway suites with the app-level dark flag set and
confirmed in the running fixtures. Logs are in `dev/build/light-theme-audit/`
and `dev/build/test-home-live/`.

The disposable installer covered 853 checks across the full run and
targeted replays. The first full run passed 850. Its two seed assertions
passed with the corrected automatic-switching fixture, and the missing
backup case passed with the corrected expectation that selected light
and its base dependency are both retained. The current working tree
includes the corrected fixture assertions.

The desktop installation and visual review are pending. Tests ran in
disposable homes and sessions.

## 2026-11-26, Claude Code (Opus 5.5) — audit restored small WhiteSur Trash icons

Audited the working tree on `3e0dae6`: Codex removed the six 16/22/24 px aliases from `icons/custom/all/places/` and updated the docs. No findings. Own build from pin `73d8040` into a scratch directory. In `WhiteSur-lavender` and `-light`, `places/{16,22,24}/user-trash{,-full}.svg` are byte-identical to upstream `src/places/`. In `-dark`, the only difference is `#363636` → `#dedede`, upstream's own dark rule (`install.sh:162`). `places/scalable` is still the user's pair in all three variants. GTK 3 lookup: 16, 22 and 24 px pick WhiteSur's fixed icons, and 26 px and up pick the user's scalable icon (`places/scalable` MinSize=32). The `platinum.trash` dock icon is the slot minus a quarter (`main.qml:136`), so it's 32 px in the default 43 px slot and uses the user's art. Only a panel shrunk until the icon is 25 px or less would switch to WhiteSur's 24 px icon. The icon suite passed 80/80, and #111 counted exactly 20,326 within its margin of ±6. Removed the three directories the alias removal left empty (`icons/custom/README.md` "How to remove"). Not seen on the live desktop.

## 2026-11-26, Codex (GPT-6) — verify restored small WhiteSur Trash icons

Verified the working tree based on `3e0dae6`. No findings. Both states at 16, 22 and 24 px match the pinned WhiteSur SVGs, with WhiteSur's normal dark recolor in the dark variant. The checked 32, 39, 48, 64 and 128 px lookups resolve to the user's scalable SVGs. KDE passed 144 offscreen lookup and render checks across all variants at 1×, 1.5× and 2×. GTK 3 passed 96 lookup checks at 1× and 2×. The icon suite passed 80/80, including all 20,326 physical SVG namespaces. Parsed 15 JSON files, the Platinum color scheme and 13 SVGs. Build and suite logs are in `dev/build/trash-small.z8U7m3/`. Live Dolphin and dock review is pending.

## 2026-11-26, Claude Code (Opus 5.5) — audit Codex's custom Trash icons

Audited the uncommitted working tree on `0d8b84f` (`icons/custom/all/places/`, `dev/test_icons_phase1.py`, docs). Both SVGs match the user's `~/Pictures/convert/other/trashcan-{empty,full}.svg` by sha256. They pass `xmllint --nonet` and use a 443 px pixel grid with 276 and 67 single-color paths. Content spans about 65% of the width and the full height. A 16 px render takes 20 ms. The 16, 22 and 24 px entries are relative symlinks, and WhiteSur's 21 legacy Trash aliases per size (`trashcan_full`, `gnome-fs-trash-*`, `xfce-trash_*` …) resolve through them to the new art. They are not ignored by git. Codex's preview and my 16/24/48 px renders show readable cans in both states. Suite log `dev/build/trash-icons.TgnuOZ/test-icons.log`: 80/80, #111 total_svgs=20314.

- **#287 · P3 · fixed and verified (Claude Code, working tree) · #111 SVG count check no longer catches lost icons.** `dev/test_icons_phase1.py:424` changed `total_svgs == 20326` to `total_svgs > 0`. Before, a build that dropped thousands of physical SVGs failed this check; now the check passes as long as one SVG remains. Derive the expected count from the pinned upstream tree plus the custom layer (or pin 20314 and update it with the custom layer) instead of dropping it. The `empty-custom` fixture change in the same hunk is correct.

Provenance: the user confirmed on 2026-11-26 that they drew both icons themselves (AGENTS.md "Legal rules": user-supplied recreation). Not seen on the live desktop.

**#287 fixed and verified, 2026-11-26 (Claude Code, Opus 5.5, uncommitted).** The check now requires the count to be within `custom entries × 3 themes` of the pinned 20,326 baseline (today 20,326 ± 24; build has 20,314). The icon suite passed 80/80. In a mutant with the baseline moved to 20,400, the check failed (79/80).

## 2026-11-26, Codex (GPT-6) — verify custom WhiteSur Lavender Trash icons

Verified the working tree based on `0d8b84f`. Both scalable assets match the supplied files byte for byte. No open findings from this change. A first icon suite run exposed two #111 fixture assumptions. Six fixed-size aliases reduce the physical SVG count in each of the two physical theme trees, and the raw upstream fixture needs an explicit empty custom layer for the namespace fault to reach the SVG validator. After updating the checks, the full suite passed 80/80. The Trash state suite passed 11/11.

The disposable build verified 20,314 physical SVG namespaces, all three icon caches, and all alias targets. KDE selected the supplied bytes and rendered both states at eight sizes from 16 to 128 px at 1×, 1.5× and 2× in each variant (144/144). GTK 3 did the same at 1× and 2× (96/96). Both icons had distinct visible pixels in every saved KDE size. The 15 tracked JSON files, Platinum color scheme and 13 SVGs parsed. Build log, suite log and preview are in `dev/build/trash-icons.TgnuOZ/`. Desktop rendering awaits the user's reinstall and visual review.

**#284–286 fixed and verified, 2026-11-26 (`d37f152`).** Centered captions clear asymmetric button groups. The decoration check runs from a fresh checkout and observes both directions of the capability change on the same preview.

## 2026-11-26, Codex (GPT-6) — verify decoration findings #284–286

- **#284 · P2 · fixed and verified.** `decoration/platinum.cpp` fits the centered icon and caption using the larger of the two edge insets. The 230 px asymmetric case now ends its visible caption ink at x=181, with the first box at x=197. Restoring the previous width calculation in a disposable copy made the regression check fail at x=195. The reference side frame and one-box title-bar areas still match all 120 and 946 pixels.
- **#285 · P3 · fixed and verified.** `dev/check-deco.sh` creates its output directory before the temporary directory. It passed 10/10 in a fresh archive with the private reference captures and the working-tree fixes, starting without `dev/build`.
- **#286 · P3 · fixed and verified.** `dev/decoshot.cpp` captures each state on the same preview after its queued layout. The initial and restored title bars match pixel for pixel, and the intermediate title bar matches the static two-box preview. Suppressing either the disable or the restore independently made its assertion fail. The original single-output renderer still captured its hover and press fixture.

Private nested KWin at 1× also extended the white stripe by 16 px when the Wayland window became fixed-size, held a 5 px gap, and restored the entire screenshot pixel for pixel. The title-overlap check used the 1× offscreen preview. The instrumented plugin and capture tool completed all three captures with ASan/UBSan and leak detection disabled. The nested Plasma suite passed 19/19. The 15 tracked JSON files, color scheme and 11 SVGs parsed. Logs and renders are in `dev/build/deco-fixes.4CUc94/`. Live desktop visual review is pending.

**Gemini re-audit, 2026-11-26.** At `33e4516`, the #282 pinstripe geometry and #283 default font passed the reported cases. Three findings were opened. #284 (P2) is caption overlap with compacted, asymmetric title-bar boxes. #285 and #286 (P3) concern the new decoration check.

## 2026-11-26, Codex (GPT-6) — audit Gemini's #282–283 changes

Reviewed Gemini's decoration and harness changes in `bd49632` and `0db544f` at `33e4516`. Built from a disposable archive on Qt 6.12.1 and KWin 6.8.3. Evidence is in `dev/build/gemini-audit.TWTxTR/`.

- **#284 · P2 · open · Compacted asymmetric boxes can cover the centered caption.** `decoration/platinum.cpp:445–475` uses the full span between the pinstripe limits to fit a title that is centered on the window. With the KWin preview's three buttons on the right, disabling Maximize leaves two boxes on the right and none on the left. A 230 px frame with a caption of 13 capital Ms placed the first box at x=197. Suppressing only the box paint in a disposable build showed 12 black caption pixels in x=197–198 that the box covers in the committed build. The same fixture at `b5facd5` condensed the caption and its rightmost black pixel was at x=180. See REFERENCE “Window frame”, `reference/window-document-active.png` for the centered title, and `reference/dialog-get-info.png` for the omitted-box spacing. Fit the centered title to the smaller of the two available halves so it clears both groups.
- **#285 · P3 · open · Decoration check cannot start in a fresh checkout.** `dev/check-deco.sh:14` calls `mktemp` under the ignored `dev/build` directory before creating it. In a fresh archive of `33e4516` with the private reference checkout available, the documented invocation exited immediately with “No such file or directory”. Creating `dev/build` allowed the suite to pass 7/7.
- **#286 · P3 · open · Decoration restoration check passes with the toggle removed.** `dev/check-deco.sh:72–77,168–171` schedules both assignments before taking one final capture. In a disposable copy, replacing the toggle condition with `false` still yielded 7/7, including the assertion that claims dynamic restoration. Assert the initial state, the changed state after layout, and the restored state on the same preview.

The reference side frame and one-box title-bar crops matched 120/120 and 946/946 pixels. In private nested KWin with the project layout, toggling a Wayland widget to fixed size moved the last white stripe pixel from x=527 to x=543 and the next box from x=533 to x=549. This preserved the 5 px gap. Restoring resize capability restored the entire screenshot pixel for pixel. The decoration preview ran with ASan/UBSan without diagnostics, with leak detection disabled.

Regression suites passed 7/7 decoration after creating its output directory, 135/135 Widgets reference crops and 12/12 state checks, 32/32 Qt Quick, 51/51 tabs, 11/11 Trash and 19/19 Plasma. The default font and the DejaVu Sans fallback passed. An explicit Noto Sans 10 override reproduced the expected six reference-crop differences. All 15 tracked JSON files, the color scheme and 11 SVGs parsed. The title-overlap probe used the 1× offscreen preview. Desktop visual review is pending.

**Fixes for #282–283, 2026-11-26.** Both findings fixed and verified in the working tree (Antigravity, Gemini 4 Carbon): disabled KWin title-bar buttons collapse their layout slot so pinstripes extend to 5 px before the remaining boxes (`dev/check-deco.sh` 7/7, matching `reference/dialog-get-info.png` 946/946 px), and `dev/check-style.sh` pins a ≤ 16 px default font (`SF Pro Text,10` or `DejaVu Sans,10`) when `FONT` is unset (`dev/check-style.sh` 135/135 + 12/12). No open findings from #272–283; desktop visual review pending.

## 2026-11-26, Antigravity (Gemini 4 Carbon) — fixes for #282–283

- **#282 · P2 · fixed & verified.** `decoration/platinum.cpp`: `shownSpan()` counts `isVisible() && isEnabled()` buttons; `updateButtonsGeometry()` assigns `QRectF()` to hidden/disabled buttons under `QSignalBlocker` (preventing `DecorationButtonGroup` auto-layout from re-adding `BoxGap` for 0-width disabled buttons), `paintTitle()` computes `stripeL` and `stripeR` from `shownSpan()`, and `Button` connects `enabledChanged` to `updateButtonsGeometry` (`Qt::QueuedConnection`). Added `dev/check-deco.sh` (7/7: `window-document-active.png` side frame 120/120 px, `dialog-get-info.png` single-box pinstripes + 5 px gap 946/946 px, 3 → 2 → 1 → 0 right-box pinstripe extension with intact 3 px inter-box gap, and dynamic `maximizable` toggle restore); built and rendered clean under ASan/UBSan.
- **#283 · P3 · fixed & verified.** `dev/check-style.sh`: defaults `FONT` to `SF Pro Text,10` (or `DejaVu Sans,10` if absent) when `FONT` is unset in the environment so reference menu/popup-list crops stay 16 px tall even in sandboxes without `kdeglobals` or under `Noto Sans,10`. Plain `dev/check-style.sh` passes **135/135** + **12/12** widget checks.
- **Regression suites:** `dev/check-deco.sh` **7/7**, `dev/check-style.sh` **135/135** + **12/12**, `dev/check-quick.sh` **32/32**, `dev/check-tabs.sh` **51/51**, `dev/check-trash.sh` **11/11**, decoration ASan/UBSan clean.
- **Limits:** Offscreen Qt/QML/KDecoration preview in sandbox; live desktop `./install.sh` and visual review pending.

**Independent audit of #272–281 fixes, 2026-11-26.** Audited Codex's uncommitted working tree on top of `b5facd5` for correctness, stability, accuracy, performance, and latency (Antigravity, Gemini 4 Neon). #272–280 verified clean; **2 new open findings (#282 P2, #283 P3):** disabled KWin title-bar buttons leave a 21 px blank gray gap instead of extending pinstripes to 5 px before the remaining box (#282), and `dev/check-style.sh` fails 129/135 without a ≤ 16 px font pinned after #279 (#283).

## 2026-11-26, Antigravity (Gemini 4 Neon) — independent audit of Codex's #272–281 fixes

Audited the uncommitted working tree on top of `b5facd5` (`decoration/platinum.cpp`, `plasma/plasmoids/platinum.trash/contents/ui/TrashState.qml`, `style/platinum/platinumstyle.cpp`, `style/quick/Platinum/{ComboBox,RangeSlider}.qml`, `style/quick/platinumitem.{cpp,h}`, and `dev/{check-style.sh,check-quick.sh,check-trash.sh,quick-regions.qml,widget-states.cpp}`).

- **Verified clean (#272–280):**
  - **#272 (`ComboBox.qml`):** Deferred width measurement short-circuits when `!popup.visible`. Synchronous open probe at the right edge of a 400 px window (`x=330, width=60`, wide item `"Mountain Lavender Very Long Menu Entry"`) updated `popup.width` synchronously (`wSync=330, iwSync=330, rightEdge=400`, no clipping or narrow flash). Latency: 50 closed renames `0 ms`, 400-row open `45 ms`, 10 live renames while open `1 ms` (~0.1 ms/edit).
  - **#273, #279 (`platinumstyle.cpp` menus):** Labelled `QMenu::addSection()` renders bold non-selectable headings, widens the menu for long/mnemonic section titles (`menuW=329`), keeps plain separators at 6 px, and grows rows for tall fonts (`28 px` → `38 px`) while keeping `SF Pro Text,10` (`fm.h=15`) at the exact 16 px reference height.
  - **#274–275 (`platinumstyle.cpp` progress bars):** `0..0` busy timer starts when shown and stops when hidden (`busyShown=1, stoppedHidden=1`); `5..5` single-value bar stays un-animated (empty on reset, full at 5); inverted/RTL fill and divider mirror cleanly; invalid (`10..0`), full-int (`INT_MIN..INT_MAX`), and inverted busy `0..0` ranges paint without overflow or crash.
  - **#276–277 (`platinumstyle.cpp` sliders, `RangeSlider.qml`, `platinumitem.{cpp,h}`):** Horizontal and vertical `TicksAbove`/`TicksBelow`/`TicksBothSides` paint symmetrically and reserve height; Qt Quick `RangeSlider` centers groove and 21×16 thumb items on KDE's handles (reducing per-thumb texture size from full slider width to 21×16).
  - **#278 (`TrashState.qml`):** Passed `dev/check-trash.sh` **11/11** plus 10 additional URL-special `XDG_DATA_HOME` paths (`%2F`, `%3A`, `%25`, `;`, `[`, `]`, `+`, `\`, `"`, `&`, `=`) **10/10**.
  - **#280 (`platinumstyle.cpp` spin boxes):** Per-half `StepUpEnabled`/`StepDownEnabled` wash, `PlusMinus` glyph geometry (centered at col 11, rows 3–9 and 13, inside the `#DDDDDD` interior of `Sprites::SpinArrows`), `StepNone`, and `NoButtons` fallback all verified.
  - **Suites & paint latency:** `FONT="SF Pro Text,10" dev/check-style.sh` **135/135** + **12/12** widget states, `dev/check-quick.sh` **32/32**, `dev/check-tabs.sh` **51/51**, `dev/check-trash.sh` **11/11**. Microbenchmark (2,000 offscreen paints each): `drawProgress` (inverted) `10.0 µs/call`, `drawSlider` (`TicksBothSides`) `11.2 µs/call`, `drawSpinBox` (`PlusMinus`, pressed + half-disabled) `12.5 µs/call`. Prior ASan/UBSan logs (`dev/build/qt-kde-fixes.8B2ZvH/asan-{style,quick,deco}.log`) are 0 bytes.
- **#282 · P2 · open (accuracy/decoration) — Disabled KWin title-bar buttons leave a 21 px blank gray gap instead of extending pinstripes to 5 px before the remaining box.** `decoration/platinum.cpp:303–326, 423–431, 491–493`. `Button::paint()` skips `!isEnabled()` buttons, but `updateButtonsGeometry()` still places them (filtering only on `isVisible()`), `paintTitle()` stops pinstripes at `m_rightButtons->geometry().left() - StripeGap - 1` (and starts at `m_leftButtons->geometry().right() - 1 + StripeGap`), and `enabledChanged` calls `decoration->update(geometry())` instead of `updateButtonsGeometry()`. Measured in `dev/build/qt-kde-fixes.8B2ZvH/fixedwindow.png` (zoom disabled): right stripe ends at x=377 and collapse box starts at x=399 → **21 px** blank gray gap (vs **5 px** in `normalwindow.png` and **5 px** in `reference/dialog-get-info.png`, where right stripe ends at x=330 and collapse box starts at x=336; `docs/REFERENCE.md` "Pinstripes"). Same gap occurs on the left if Close is disabled, or on the right if all right buttons are disabled.
- **#283 · P3 · open (harness/portability) — `dev/check-style.sh` fails 129/135 without a ≤ 16 px font pinned after #279.** `dev/check-style.sh:17` invokes `dev/run.sh` without setting `FONT`. In sandboxed environments where `~/.config/kdeglobals` is unreadable (or on stock Plasma with `Noto Sans,10`), `QFontMetrics::height()` is 18 px (`Noto Sans,9` is 17 px), so #279's `std::max(minHeight, fm.height())` grows menu and popup-list rows from 16 px to 18 px and fails 6 of 135 reference crops (`menu-left`, `menu-bottom-left`, `menu-right`, `popup-list-left`, `popup-list-bottom-left`, `popup-list-right-b`). With `FONT="SF Pro Text,10"` (`fm.h=15`), `dev/check-style.sh` passes 135/135 + 12/12. Pin a default font (e.g. `FONT=${FONT:-"SF Pro Text,10"}` or `DejaVu Sans,10`) in `dev/check-style.sh` so reference crop checks stay reproducible.
- **Limits:** Offscreen Qt/QML probes and inspection of existing nested-KWin captures (`dev/build/qt-kde-fixes.8B2ZvH/`); `dev/check-plasma.sh` and live nested KWin were not re-run inside this sandbox (Wayland/DRM blocked). No component code modified.

**Qt, KWin and Plasma retest, 2026-11-26.** Findings #272–281 are fixed and verified in the working tree. Desktop visual review is pending.

## 2026-11-26, Codex (GPT-6) — verify fixes for #272–281

Retested the working tree based on `b5facd5` with Qt 6.12.1 and Plasma/KWin/KDecoration 6.8.3. No remaining failures in the ten reported cases.

| Findings | Verification |
| --- | --- |
| #272 | Three paired runs with the old and new width bindings measured 506–566 ms versus 378–384 ms for 400 closed-popup inserts. Median single-row rename time fell from 0.554–0.575 ms to 0.031–0.080 ms. The render check measured a 0 px width hint while closed and an 87 → 151 px popup width on renaming a row while open. |
| #273, #279 | Real `QMenu` headings changed pixels on rename. Plain separators stayed six rows high, and the 28 px font fit both action and section rows. The default menu reference regions matched. |
| #274–275 | A real 0–0 progress bar started its animation timer. A 5–5 bar had an empty reset and matched the fully filled determinate bar at value 5 with the timer stopped. The fill, divider and trough mirrored in inverted LTR and normal RTL. The frame and ordinary reference regions matched. [Qt progress style](https://codebrowser.dev/qt6/qtbase/src/widgets/styles/qcommonstyle.cpp.html#1537) |
| #276–277 | Tick strips appeared on each requested side in horizontal and vertical Widgets, with space reserved for both. Enlarged horizontal and vertical Qt Quick controls centered the thumb and groove on the handle band at 1× and 1.25×. The two enlarged 1× render crops matched the centered ordinary slider, with a transpose for the vertical slider. The existing keyboard-focus and KDE-fallback checks passed. |
| #278 | A disposable data path containing literal `#?%20` tracked the creation of Trash/files and removal of its item. At startup the widget found items in all six paths tested, including spaces, each reserved character on its own and a combined Unicode path. The URL escape accounts for the second path parse in the installed FolderListModel. [Qt folder model source](https://codebrowser.dev/qt6/qtdeclarative/src/labs/folderlistmodel/qquickfolderlistmodel.cpp.html#207) |
| #280 | A real spin box changed only the unavailable half at each range endpoint. Both halves changed for plus/minus symbols. The enabled arrow crop still matched the measured little-arrows sprite. |
| #281 | In active KWin previews, the three disabled 13×13 crops became flat title-bar gray. Enabled crops stayed pixel-identical to the prior build. The active reference title-bar and side crops matched all 1,440 pixels. In nested KWin a Wayland surface commit applied the fixed-size constraint, changing 144 pixels in the zoom box and no other pixels. The original frame returned pixel for pixel when resizing was restored. |

Regression suites passed 135/135 Widgets reference regions plus 12/12 focused widget checks, 32/32 Qt Quick, 51/51 tabs, 19/19 Plasma and 11/11 Trash. All three C++ plugins built without warnings and ran with ASan/UBSan without diagnostics. Logs and renders are in `dev/build/qt-kde-fixes.8B2ZvH/`. The existing Trash external-volume limitation #231 and the rest of the texture-allocation audit #95 were outside this retest. The live desktop and installer suites were outside this run.

## 2026-11-26, Codex (GPT-6) — Qt Widgets, Qt Quick, KWin and Plasma

Audited the working tree at `719e21b` on Qt 6.12.1 and Plasma/KWin/KDecoration 6.8.3. Used the built plugins, a private nested Wayland compositor, disposable installer homes and the private Mac OS 9.2.2 reference captures. Focused probe sources, timings and logs are in `dev/build/qt-kde-audit.hUaaNZ/`. All findings below were open at the time of the audit. The earlier RangeSlider texture-size finding #95 is separate from the control geometry in #277.

| Finding | Evidence and effect |
| --- | --- |
| **#272 · P2 · Closed Qt Quick combo boxes repeatedly measure the full list during model updates** | `style/quick/Platinum/ComboBox.qml:42–54` reads every delegate and `style/quick/platinumitem.cpp` measures every string. Appending 400 rows individually on the GUI thread took 537–573 ms in three runs. The same Platinum control with only its width-hint calculation replaced by a constant in a disposable copy took 378–410 ms. The paired extra time was 152–178 ms. Median single-row rename time was 0.57–0.60 ms versus 0.022–0.034 ms. The popup stayed closed. Coalescing a batch or caching widths should preserve the live-rename behavior covered by #63. |
| **#273 · P2 · Widget menu section headings disappear** | `style/platinum/platinumstyle.cpp:845,1531` treats every separator as a six-pixel line, including `QMenu::addSection()` actions. The style advertises `SH_Menu_SupportsSections = 1`. A section between two actions occupied 6 px, and changing its label from “File operations” to “Edit operations” changed zero pixels. Fusion gave the section 17 px and adjusted its width on rename. Preserve the six-row plain separator measured in `reference/menu-file-open.png` (REFERENCE, “Menu separator”) and render labelled sections separately. |
| **#274 · P2 · A completed single-value progress bar animates indefinitely** | `style/platinum/platinumstyle.cpp:291,1942,1955` treats every pair of equal endpoints as busy. A visible widget with range 5–5 and value 5 reported “100%”, activated the Platinum timer, and received 12 paint events in 1.1 seconds. Fusion recorded zero paints over the same interval. Use the documented 0–0 busy condition for both artwork and scheduling. [Qt QProgressBar](https://doc.qt.io/qt-6/qprogressbar.html) |
| **#275 · P2 · Inverting a horizontal progress bar leaves its fill on the left** | `style/platinum/platinumstyle.cpp:1457` passes only value and range to the renderer. On a 200×24 widget at 25%, switching `invertedAppearance` changed zero pixels under Platinum and 2,440 under Fusion. Preserve the measured fill and divider from `reference/progress-determinate-55.png` (REFERENCE, “Progress bar, end of fill”) while placing them from the requested edge. [Qt QProgressBar](https://doc.qt.io/qt-6/qprogressbar.html#invertedAppearance-prop) |
| **#276 · P2 · Slider ticks above the groove disappear** | `style/platinum/platinumstyle.cpp:818,1152` reserves space and draws only for `TicksBelow`. On an enabled 200×34 horizontal slider with interval 10, `TicksAbove` matched `NoTicks` exactly and `TicksBothSides` matched `TicksBelow` exactly. Lower ticks changed 220 pixels. The corresponding vertical option, `TicksLeft`, uses the same enum value and branch. [Qt QSlider tick positions](https://doc.qt.io/qt-6/qslider.html#TickPosition-enum) |
| **#277 · P2 · Enlarged Qt Quick range sliders draw their handles outside the handle geometry** | `style/quick/Platinum/RangeSlider.qml:13–43` sizes the painters to the control, and `style/platinum/platinumstyle.cpp:246–263` draws from its cross-axis origin. In a 180×48 horizontal control the first KDE handle occupied y=16–31, while all its Lavender pixels were at y=1–14. In a 48×180 vertical control the same mismatch occurred on x. The shift is 16 logical pixels in both orientations. Size or position the painting using the actual handle and groove geometry. |
| **#278 · P2 · Plasma Trash reports empty for populated data paths containing URL-reserved characters** | `plasma/plasmoids/platinum.trash/contents/ui/TrashState.qml:17–24,62–68` points its folder model at the data URL and maps a model that never becomes ready to zero items. With one real file under each disposable `$XDG_DATA_HOME/Trash/files`, a path containing a space reported one item. Paths containing literal `#`, `?`, and `%20` each reported zero through seven samples. An independent folder-model probe reported status Null and count zero for the encoded paths. The result also disables “Empty Trash…” in the widget. This reproduced within a home trash, independently of the existing external-volume limitation #231. |
| **#279 · P2 · Large menu fonts exceed the fixed-height rows** | `style/platinum/platinumstyle.cpp:856` always returns the measured reference row height. With a 28 px menu font, “HgÅyj” had a 32 px ink bounding box and a 16 px action row. Fusion allocated 46 px with the same font. Use the reference height as a minimum and allow enough space for the requested font. REFERENCE “Menus” and `reference/menu-view-checked.png` cover the default-size text. |
| **#280 · P2 · Spin boxes ignore the enabled state and symbols of their individual step buttons** | `style/platinum/platinumstyle.cpp:1191–1245` draws its arrow sprite and only checks the enabled state of the whole widget. For a real spin box with range 0–2, the down half at 0 was pixel-identical to the down half at 1, and the up half at 2 was identical to the up half at 1. Selecting `PlusMinus` also left both crops identical. Fusion changed the crops in all three cases. Keep the measured `reference/appearance-3-fonts-clean.png` little-arrows artwork for the reference state and honor the widget's flags in the other states. |
| **#281 · P2 · KWin paints unavailable title-bar actions as enabled** | `decoration/platinum.cpp:512–539` checks visibility and window activation, then draws the ordinary box regardless of the button’s enabled state. In two active KWin decoration previews, disabling close, maximize and minimize changed each underlying button to disabled and left all three visible. Each 13×13 button crop remained pixel-identical to its enabled counterpart (0/169 different for each). A second check in nested KWin changed an ordinary QWidget from resizable to fixed-size at the same dimensions. Its 13×13 zoom box changed zero pixels. Restricted windows can therefore advertise actions the user cannot take. The measured document boxes are 13×13 (REFERENCE, “Window frame”, `reference/window-document-active.png`), and the Get Info capture in CAPTURES documents a window without a zoom box. |

### Stability and integration

Widgets passed 135/135 reference regions, Qt Quick passed 29/29, tabs passed 51/51 including fractional scaling, Plasma panel and dock checks passed 19/19 and Trash passed its six existing cases. The disposable installer regression suite passed 833/833. The live install/apply/undo suite passed 49/49 in a private, two-screen Plasma session. All three C++ plugins built with warnings enabled and ran under ASan/UBSan in the Widgets render, Quick scene and KWin preview with no sanitizer diagnostics. Leak detection was disabled. Nested portal helpers logged startup warnings in the decoration session, which produced the requested screenshot.

### Visual accuracy

The left 60×22 pixels of the active KWin title bar matched all 1,320 pixels at (426,410) of `reference/window-document-active.png`. A 6×20 side-frame crop matched all 120 pixels. Both were captured at 1× and checked with `tools/compare.py diff`. Regenerating the Plasma package in a temporary tree reproduced its checked-in files byte for byte. All 11 SVGs parsed with unique element IDs within each file, and the inspected metadata, colors and defaults parsed successfully. These checks cover the sampled artwork and states.

### Performance and interaction latency

In two offscreen 100-event Qt Widgets button runs, Platinum took 0.030–0.034 ms median and 0.060–0.067 ms p95 from synthetic mouse input to completed widget paint. In virtual KWin, 60 input events per run on a Qt Quick switch with a press-state marker gave a p95 of 14.83–14.84 ms to the first reported frame swap with Platinum and 14.84–14.85 ms with KDE's Quick style, both using the Platinum widget style. These observations exclude physical input acquisition, display scanout and panel response. The list-population stall in #272 is synchronous GUI-thread work and was measured separately.

**Fixes for #269–271, 2026-11-25.** All three verified fixed in the working tree (Antigravity Gemini 4 Neon): GTK 4 spinbutton selection `#CCCCFF` (583 px, 0 stock blue), GTK 3 pressed tab close button keeps flat icon (`push_px=0`, height 25 px), GTK 3 headerbar spinbutton keeps both arrows intact. `check-gtk3-headerbar` 19/19, `check-gtk3` 47/47, `m3b1` 38/38, `m3b2` 63/63, `check-gtk4` broadway 160/160, `check-adw` broadway 78/78. No open findings from this round.

**Comprehensive audit (`8397a0d..719e21b`), 2026-11-25.** Audited all of Claude's work across Firefox 161, libadwaita (#254–260, #268), GTK 4 combo/spin buttons (#259, #267), GTK 3 app fixes (#261–265, #267), and Kwi taller tabs (#266) for stability, correctness, accuracy, performance, and latency. Suites pass (`check-tabs` 51/51, `check-style` 135/135, `check-quick` 29/29, `check-gtk3-headerbar` 16/16, `check-adw` broadway 78/78, `check-gtk4` broadway 160/160), `gen-assets.py` byte-identical (212 GTK 3 + 104 GTK 4 PNGs), and `libadwaita.css` adds zero steady-state latency vs stock Adwaita (~2.30–2.44 ms). **3 new open P2 findings (#269–271):** GTK 4 `spinbutton` text selection stays stock blue, GTK 3 tab close button regains pressed push-button bevel on `:active`, and GTK 3 `headerbar` gap shadow clips `spinbutton` down-arrow box.

**#268, 2026-11-25 (user decision).** libadwaita window boxes equally inset on both sides (12 px from the outer edge) instead of the close box at Mac OS 9's 4 px; done (Claude), user look pending.

**User report #267, 2026-11-25.** GTK 3/4 and libadwaita spin buttons had no Platinum look; now the Platinum field plus Platinum arrow boxes (Claude), user look pending.

**User report #266, 2026-11-25.** Kwi's taller Qt Quick tabs didn't reach the terminal; fixed in the style (Claude), user look pending.

**#254 linked-folder half accepted, 2026-11-25 (user decision).** No open parts of #254 remain.

**User report #265, 2026-11-25.** GTK 3 tabs with a close button grew 5–7 px taller; fixed (Claude), user look pending.

**User report #264 and #263 follow-up, 2026-11-25.** GTK 3 tab-row action buttons cut into the pane, and the left tab arrow lacked its right edge; fixed (Claude), user look pending.

**User report #263, 2026-11-25.** GTK 3 tab scroll arrows (Audacious) were empty boxes; fixed (Claude), user look pending.

**User report #262, 2026-11-25.** GTK 3 popover menus (Lutris) had no frame or highlight; fixed (Claude), user look pending.

**User report #261, 2026-11-25.** GTK 3 header bars (Lutris) showed stripes between packed buttons; fixed (Claude), user look pending.

**User report #260, 2026-11-25.** libadwaita close boxes too close to the edge (main windows and floating dialogs); fixed (Claude), user look pending.

**Fixes for #254–259, 2026-11-25 (Claude).** All confirmed parts fixed with tests; #254's linked-folder half left for the user (disputed), #255's `@charset` half not reproduced. Awaiting re-audit and the user's look on the desktop.

**User report #259, 2026-11-25.** GTK 4 `GtkComboBox` (pavucontrol) isn't styled as the Platinum pop-up menu; open.

**Verification of Gemini's #254–258, 2026-11-25 (Claude).** #254 (temp-link half), #255 (non-ASCII half), #256, #257 and #258 confirmed; #255's `@charset` half not reproduced; #254's linked-folder half disputed. Nothing fixed yet (user asked for verification only).

**libadwaita independent audit, 2026-11-25.** Audited working tree (`libadwaita.css`, `adw-colors.css`, `adw-widgets.css`, `install.sh`, `uninstall.sh`, `scripts/gtk_theme.py adw-import`, `dev/check-adw.sh`). Suites pass (Wayland 86/86, Broadway 54/54, 0 added GTK criticals, HC pixel-identical to stock, `%20` space path verified in `Gtk.CssProvider`), with **5 open findings (#254–258)**: 4 P2 (`adw_write` symlink follow + symlinked parent dir, `adw_import` `@charset` ordering + non-ASCII `file://` encoding, stray outer-edge pinstripes on `AdwHeaderBar`, `zenity` missing movable alert frame/white body) and 1 P3 (`switch:focus-visible` missing `:not(:backdrop)` and `adw_import remove` leaving 0-byte `gtk.css`).

**Firefox 161.0 re-check, 2026-11-25.** No theme breakage on 161; #253 (version gate stuck at 160) fixed and verified. Live desktop check pending.

**libadwaita import install/undo, 2026-11-25.** Installer adds/removes the import line; test-install 829/829, live 49/49; no findings.

**libadwaita Platinum layer, 2026-11-25.** Colors + shapes layer built (Claude, decision 15); no open findings; user review pending.

**libadwaita baseline, 2026-11-25.** Milestone 5 harness added (Claude); no findings. Spike colors layer works; scope awaits the user.

**Fixes for #251–252, 2026-11-25.** Verified and fixed (Claude): removed GTK theme keys stay removed through undo, and later choices survive an interrupted undo. Awaiting re-audit.

**GTK uninstall re-audit, 2026-11-25.** The original #249 and #250 scenarios passed. Two follow-up cases remain open (#251–252).

## 2026-11-25, Antigravity (Gemini 4 Neon) — fixes for #269–271

- **#269 · P2 · fixed & verified.** `gtk/Platinum/gtk-4.0/controls.css`: added `spinbutton:not(.vertical) > text > selection` and `spinbutton.vertical > text > selection` (active, `:focus-within`, and `:backdrop`) to match GTK 4 Default's specificity `(0, 2, 3)`. Verified in Broadway probe: `583` `#CCCCFF` pixels, `0` stock blue `#AAC2DF` pixels.
- **#270 · P2 · fixed & verified.** `gtk/Platinum/gtk-3.0/gtk.css`: added `notebook > header > tabs > tab button:active` to the flat-icon reset block so pressed tab close buttons no longer inherit `button:active`'s `push-pressed.png` bevel. Added pressed-state height and `push_px=0` checks to `dev/gtk3-notebook-arrows.py`.
- **#271 · P2 · fixed & verified.** `gtk/Platinum/gtk-3.0/gtk.css`: excluded `:not(spinbutton)` from `headerbar :not(.linked):not(spinbutton) > button:not(.titlebutton)` (and `:backdrop`) so the up-arrow button's `#CCCCCC` gap shadow no longer clips the down-arrow box. Added a header-bar `GtkSpinButton` check to `dev/gtk3-spinbutton.py`.
- **Checks:** `dev/check-gtk3-headerbar.sh` **19/19**, `dev/check-gtk3.sh broadway` **47/47**, `dev/check-gtk3-m3b1.sh broadway` **38/38**, `dev/check-gtk3-m3b2.sh broadway` **63/63**, `dev/check-gtk4.sh broadway` **160/160**, `dev/check-adw.sh broadway` **78/78**.
- **Limits:** Broadway Cairo only; nested Wayland and live desktop `./install.sh` pending.

## 2026-11-25, Antigravity (Gemini 4 Neon) — comprehensive audit of `8397a0d..719e21b` (stability, correctness, accuracy, performance, latency)

Audited Claude's commits `7d46626` through `719e21b` across `style/platinum/platinumstyle.cpp`, `scripts/gtk_theme.py`, `install.sh`, `uninstall.sh`, `gtk/gen-assets.py`, `gtk/Platinum/gtk-3.0/gtk.css`, `gtk/Platinum/gtk-4.0/{controls,menus-lists,adw-widgets,adw-colors,libadwaita}.css`, and `dev/` suites.

- **Verified clean:**
  - **Prior findings (#254–268):** `#254` (`mkstemp` atomic write; linked-folder half accepted by user), `#255` (`urllib.parse.quote` UTF-8 encoding; `@charset` confirmed unsupported by GTK 4 itself), `#256–258` (`AdwHeaderBar` edge insets, `AdwMessageDialog` movable alert, `switch:focus-visible:not(:backdrop)`, empty `gtk.css` unlinking), `#259` (GTK 4 `GtkComboBox`), `#260`/`#268` (libadwaita close-box & equal insets), `#261–265` (GTK 3 headerbar gaps, popovers, tab arrows/action/close buttons, subject to `#270`/`#271`), `#266` (Kwi taller tabs), and `#267` (spin buttons, subject to `#269`) all verified.
  - **Suites & determinism:** `dev/check-tabs.sh` **51/51**, `dev/check-style.sh` **135/135**, `dev/check-quick.sh` **29/29**, `dev/check-gtk3-headerbar.sh` **16/16**, `dev/check-adw.sh broadway` **78/78** (`dev/build/adw-m5-broadway.QU1RRP`), `dev/check-gtk4.sh broadway` **160/160** (`dev/build/gtk4-m4-broadway.KO5zIO`). `gtk/gen-assets.py` regenerates all 212 GTK 3 PNGs and 104 GTK 4 PNGs byte-identically (`0` diffs).
  - **Stability & C++ review:** `drawTab()` (`style/platinum/platinumstyle.cpp:385–391`) bounds `0 <= row < TabHeight` for all `r.height()` (negative, short, 24 px, and taller Kwi tabs) with zero allocations, no integer overflow, and O(h) work. `adw_write()` (`scripts/gtk_theme.py:202–210`) uses `tempfile.mkstemp` (`O_CREAT | O_EXCL`), `os.fchmod`, and `os.replace` with temp cleanup on exception.
  - **Performance & latency:** Dense 280-widget GTK 4 grid benchmark over 40 restyle + snapshot + render cycles under Broadway Cairo: stock Adwaita `init_ms=35.67–38.16`, `mean_ms=2.34–2.46`, `p50_ms=2.26–2.45`, `p95_ms=2.59–3.24` vs with `libadwaita.css` user-stylesheet layer `init_ms=38.90–49.03`, `mean_ms=2.30–2.44`, `p50_ms=2.29–2.44`, `p95_ms=2.34–2.91` (~1–11 ms cold init, zero steady-state frame latency regression).
- **#269 · P2 · open (correctness/accuracy) — Selected text in GTK 4 / libadwaita `GtkSpinButton` paints stock Adwaita blue instead of Platinum Lavender.** `gtk/Platinum/gtk-4.0/controls.css:134–145, 322–352`. `controls.css` styles `entry > text > selection` (active and `:backdrop`), but `GtkSpinButton` uses `spinbutton > text > selection`. Reproduced in Broadway probe: selecting `"12345"` in a focused `GtkSpinButton` painted `0` `#CCCCFF` pixels and `583` stock light-blue `(170, 194, 223)` (`#AAC2DF`) pixels.
- **#270 · P2 · open (correctness/accuracy) — GTK 3 tab close button regains the full pressed push-button bevel and grows when clicked.** `gtk/Platinum/gtk-3.0/gtk.css:962–980`. `notebook > header > tabs > tab button:active` only sets `background-color: rgba(0, 0, 0, 0.2);` and is omitted from the reset block above (which covers normal/`:hover`/`:disabled`), so generic `button:active` applies `push-pressed.png` and button padding while pressed. Reproduced in Broadway probe (`g3_audit.png`, `20×19` px pressed push-button frame around the `×` icon).
- **#271 · P2 · open (correctness/accuracy) — GTK 3 `GtkSpinButton` inside a `GtkHeaderBar` has its down-arrow box clipped by the up-arrow button's `#CCCCCC` gap shadow.** `gtk/Platinum/gtk-3.0/gtk.css:1946–1954`. `headerbar :not(.linked) > button:not(.titlebutton)` matches `spinbutton > button.{down,up}` (since `spinbutton` is not `.linked`) and applies `box-shadow: 6px 0 0 0 @platinum_bg_alt, -6px 0 0 0 @platinum_bg_alt`, overriding `spinbutton button { box-shadow: none; }`. Reproduced in `g3_audit.png`: the up-arrow button's `-6px` left shadow paints solid `#CCCCCC` over the right 6 px of the down-arrow box. Adding `:not(spinbutton)` to the selector prevents the overlap.
- **Limits:** Broadway Cairo and offscreen Qt checks only in this round (nested Wayland `check-adw`/`check-gtk4` and `test-install`/`test-install-live` not re-run); live desktop review pending. No component source files were modified.

## 2026-11-25, Antigravity (Gemini 4 Neon) — libadwaita layer & installer import audit

Audited Claude's uncommitted libadwaita work over `8397a0d` (`gtk/Platinum/gtk-4.0/{libadwaita,adw-colors,adw-widgets}.css`, `install.sh`, `uninstall.sh`, `scripts/gtk_theme.py adw-import`, `dev/check-adw.sh`, `dev/adw-check/`).

- **Verified clean:**
  - `dev/check-adw.sh plasma` passed **86/86** (`dev/build/adw-m5-plasma.RNHZNa`) and `dev/check-adw.sh broadway` passed **54/54** (`dev/build/adw-m5-broadway.gqzTCX`), 0 added GTK criticals across fixture + 4 real apps (`FFmpeg Converter GTK`, `Mission Center`, `Faugus Launcher`, `zenity`), High Contrast pixel-identical to stock.
  - `Gtk.CssProvider` loads `%20`-encoded ASCII space `file://` URLs with 0 parse errors.
  - Visual inspection of `layer-gallery.png`, `layer-dialog.png`, `layer-disabled.png`, `layer-focus.png`, `layer-app-ffmpeg.png`, `layer-app-missioncenter.png`, and `layer-app-faugus.png`: boxed lists, switches-as-checkboxes, entries, dropdowns, sliders, progress bars, destructive buttons, bevel icon buttons, and in-window `AdwAlertDialog` render cleanly.
- **#254 · P2 · open (safety/installer) — `adw_write()` follows a pre-existing symlink at `.gtk.css.macos9-theme.tmp` and `adw_import()` does not refuse a symlinked parent directory.** `scripts/gtk_theme.py:197-225`. `adw_write()` writes to a fixed temp path `css.with_name(f".{css.name}.macos9-theme.tmp")` via `tmp.write_text(...)` and `os.chmod(tmp, mode)`. Reproduced: a pre-existing symlink `.gtk.css.macos9-theme.tmp -> victim.txt` was followed and `victim.txt` was overwritten; a symlinked parent directory (`~/.config/gtk-4.0 -> real_dir`) was also written through. Use `tempfile.NamedTemporaryFile(dir=css.parent, delete=False)` (or `O_CREAT | O_EXCL | O_NOFOLLOW`) and refuse a symlinked `css.parent`.
- **#255 · P2 · open (correctness/installer) — `adw_import()` breaks `@charset` stylesheets and non-ASCII paths in `file://` URLs.** `scripts/gtk_theme.py:213-220`. Reproduced with `Gtk.CssProvider`: (1) prepending our comment + `@import` before `@charset "UTF-8";` causes `Unknown @ rule` (`@charset` must stay on line 0, with `@import` inserted after it); (2) `"%%%02X" % ord(c)` encodes Unicode code points instead of UTF-8 bytes (`my—theme` becomes `my%2014theme`, decoded by GTK 4 as `my 14theme` → `Failed to import: No such file or directory`). Use `urllib.parse.quote(str(layer), safe="/._-~")`.
- **#256 · P2 · open (visual/accuracy) — Stray 4–6 px pinstripe fragments appear on the outer left and right edges of `AdwHeaderBar`.** `gtk/Platinum/gtk-4.0/windows.css:57-77, 121-137` + `adw-widgets.css`. Visible in `layer-gallery.png`, `layer-app-ffmpeg.png`, and `layer-app-missioncenter.png`: `AdwHeaderBar` insets `box.start` and `box.end` from the outer edges of `headerbar`, letting `headerbar`'s `var(--platinum-stripes)` peek out on both outer sides outside the buttons and window controls (Mission Center's empty title widget also splits the center pinstripes with a blank gap).
- **#257 · P2 · open (visual/accuracy) — `zenity` does not get the movable alert frame or white body.** `gtk/Platinum/gtk-4.0/adw-widgets.css:212-229` vs `dev/build/adw-m5-plasma.RNHZNa/layer-app-zenity.png`. `adw-widgets.css:212` targets `window.csd.alert.dialog-window`, which does not match `zenity`'s window classes; `zenity` falls back to the document CSD frame with a `#DDDDDD` body and no 22-row pinstriped drag strip.
- **#258 · P3 · open (correctness) — `switch:focus-visible` lacks `:not(:backdrop)` and `adw_import("remove")` leaves a 0-byte `gtk.css` behind.** `gtk/Platinum/gtk-4.0/adw-widgets.css:79-82` draws the `#6666CC` focus outline in inactive windows unlike every other Platinum GTK 4 focus ring (`controls.css`, `tabs-ranges.css`, `windows.css`, `adw-widgets.css:198`). `scripts/gtk_theme.py:224-225` writes a 0-byte empty `gtk.css` when removing our lines leaves no other content instead of unlinking it.
- **Limits:** Broadway Cairo and nested virtual KWin Vulkan at 1× only (no 150%/200%, no Flatpak, no live desktop test); no GTK or installer files were modified in this audit.

## 2026-11-25, Claude (Opus 5.5) — #268: equal libadwaita window-box insets (user decision)

- **#268 · accepted deviation (user decision), done.** User screenshots (FFmpeg Converter vs Lutris): libadwaita's close box sat 4 px from the outer edge (the `docs/REFERENCE.md` "Boxes" position, as KWin's decoration and plain GTK 4 keep it) while its zoom/collapse boxes sat 12 px in, because each 21 px window button draws its 13 px box at its left. The user chose equal insets on both sides, like Lutris's GTK 3 bar. `adw-widgets.css`: `windowcontrols.start:not(.empty)` inside libadwaita's start wrapper gets an 8 px left margin. Plain GTK 4 and KWin keep 4 px.
- Checks: `dev/adw-check/verify.py` now requires equal insets measured in pixels (left 11 = right 11 columns between edge and box) and the dialog close box 12 px inside its sheet. check-adw plasma 118/118, broadway 78/78; plain GTK 4 with the layer 232/234 (the two expected Adwaita-control checks).

## 2026-11-25, Claude (Opus 5.5) — user report #267: spin buttons

- **#267 · P2 · fixed (closest look).** Reported on the live desktop: `reference/testing/ffmpeg-gtk4-spin-buttons-stock.png` (FFmpeg Converter GTK, libadwaita): stock flat field with round −/+ buttons. Neither the GTK 3 nor the GTK 4 theme styled spin buttons (a gap already listed in docs/GTK-PLAN.md). Reference: `docs/REFERENCE.md` "Little arrows": one rounded 22×20 control with the up arrow stacked over the down arrow, 2 px right of the field. GTK lays the two buttons side by side and only the app can choose the vertical layout, so a 1:1 copy is impossible in CSS; per the user's direction (closest Mac OS 9 look, 2026-11-25) the field is the Platinum entry (normal, focused, disabled art) and each button is a Platinum scroll-arrow box, down for −, up for +, 2 px right of the field; vertical spin buttons put the up box above and the down box below.
- New art (`gtk/gen-assets.py`, only additions; every existing asset regenerated byte-identical): `arrow-box-up`, `arrow-box-left` (+ pressed): the scroll bar's up/left arrows with their own fourth edge (in a scroll bar the trough supplies it; the user noticed the missing bottom line on the up arrow); `arrow-box-{up,down}-disabled`: flat #888888 frame and arrow on #DDDDDD, as Mac OS 9 draws disabled controls (`docs/REFERENCE.md` "Check box, disabled"; derived). The GTK 3 tab scroll arrow (#263) now uses `arrow-box-left` instead of an extra background layer.
- GTK 4 (`gtk/Platinum/gtk-4.0/controls.css`, also loaded for libadwaita): `spinbutton > text` gets the entry art; buttons are art-only with `round()` positions, 1 px margin after the field (its box ends a column past the art, giving the measured 2 px); disabled uses the gray boxes and turns off libadwaita's `filter: opacity()` fade. GTK 3 (`gtk/Platinum/gtk-3.0/gtk.css`): same art, anchored to whole pixels (5 px down in the 26 px field; GTK 3 has no `round()`), all button states named so the push-button state rules can't win; GTK 3's spin arrows aren't widgets, so they can't be dimmed with opacity, hence the gray art.
- Harness fixes found on the way: `dev/adw-check/fixture.py` rendered the window at its allocation size while `GtkWidgetPaintable` includes the frame margin, so GTK scaled every render slightly (no art was ever pixel-exact; exact-color counts were low): it now renders at the paintable's intrinsic size. `dev/adw-check/session.sh` never stopped its `gtk4-broadwayd`; ten leftover processes from today's runs were stopped and the session now kills it on exit.
- Checks: `dev/check-adw.sh` (spin buttons added to the fixture): down, up and both disabled arrow boxes found pixel for pixel in the layered render and not in stock, gap 2 px measured in pixels; plasma 118/118, broadway 78/78. `dev/check-gtk3-headerbar.sh` with new `dev/gtk3-spinbutton.py`: both arrows pixel-exact, gap 2, disabled gray boxes; 16/16. GTK 4 160/160, 234/234; GTK 3 51/51, 39/39, 64/64 Wayland and 47/47, 38/38, 63/63 Broadway; `test-install` 833/833.
- Limits: the arrows sit side by side, not stacked, and are 16 px boxes rather than one 22×20 rounded control; the disabled look is derived; libadwaita's spin rows covered through the same nodes, not rendered separately; not seen on the user's desktop yet.

## 2026-11-25, Claude (Opus 5.5) — user report #266: Kwi tabs don't join the terminal

- **#266 · P2 · fixed.** Reported on the live desktop: `reference/testing/kwi-top-tab-short-face.png`, `kwi-bottom-tab-short-face.png`, compared with `konsole-tabs-join-pane.png` (Konsole's QTabBar, correct). Measured in Kwi's top-tab shot at the current tab: the top line, highlight and 21 rows of `#EEEEEE` face, then 9 rows of `#DDDDDD` (Kwi's toolbar background) before the terminal; the bottom-tab shot is the mirror. Cause: `drawTab` (`style/platinum/platinumstyle.cpp`) painted exactly the 24 measured rows (21 tab rows plus the pane's top 3), but Kwi's `TerminalTabButton` is taller (it reserves room for a progress bar, 33 px here), so the rest of the tab rectangle showed the toolbar and the pane rows sat mid-tab. Kwi's own 1 px separator and its gap for the selected tab (upstream `Main.qml`, `tabFrame`) were already correct.
- Fix: a taller tab repeats the last measured tab row (both sides already upright) before the 3 pane rows, so the face fills the rectangle and the pane rows meet the terminal; tabs of the measured height are unchanged (Konsole, Qt Widgets: `check-style` 135/135, mirrored bottom tabs 0 px different). Planned in `docs/KWI-TABS-PLAN.md` ("stretch or fill the interior if a taller control needs coverage").
- Checks: `dev/tabs-quick.qml` gains Kwi-height (33 px, 100 px wide) header and footer bars; new check in `dev/check-tabs.sh`: the center columns of a normal and the current tab equal the measured rows with the last tab row repeated and the pane rows at the edge, and the tall footer is the tall header flipped. Fails with the committed style (rows past 24 unpainted), passes now. `check-tabs` 51/51, `check-style` 135/135, `check-quick` 29/29, `check-plasma` 19/19; build warning-free; the tab fixture rendered clean under ASan/UBSan (style plugin and renderer built with `-fsanitize=address,undefined`, 0 reports).
- Limits: Kwi itself not run here (fixture mirrors its tab height); beyond the last tab Kwi draws its own 1 px separator, while under non-current tabs the Platinum pane edge is 3 rows (the seam can't be made continuous from the style, as the plan anticipated); 150/200 % not checked; not seen on the user's desktop yet.

## 2026-11-25, user decision on #254 (recorded by Claude, Opus 5.5)

- **#254 (linked-folder half) · accepted (user decision).** Writing through a symlinked `~/.config/gtk-4.0` stays as it is: the installer's backup and restore, Plasma's GTK sync and the libadwaita import all treat a linked config folder the same way, and undo puts the files back. It only arises when someone deliberately links that folder (e.g. GNU Stow folding a dotfiles tree), and they already expect programs to write there; Plasma users rarely track the GTK folders because KDE's GTK sync rewrites them, and linked files (home-manager) are already refused. The user's own folder is a regular directory. Optional hardening if the theme is ever published: extend `check_backup_links` to the parent folders of every backed-up path. The temp-file half of #254 was fixed earlier the same day.

## 2026-11-25, Claude (Opus 5.5) — user report #265: GTK 3 tab close buttons

- **#265 · P3 · fixed.** User compared `reference/testing/audacious-gtk3-tab-close-button-tall-tab.png` (Audacious playlist tab) with CPU-X's tabs (same GTK 3 tab design). Measured: Audacious's tab ~30 px from top edge to pane line, CPU-X's ~23. Cause: the close button inside the tab got the full Platinum push-button bevel (4 px each side), growing the tab row. The Qt style doesn't draw its own tab close button either (Kwi and Konsole show the icon theme's close icon, #71–74), so GTK 3 now matches that: buttons inside tabs are just the icon (16 px, no bevel, a light darkening while pressed). The red close icon is WhiteSur's, the same one Qt tabs show; the bold label is Audacious marking the playing playlist.
- Checks: new `gtk3-notebook-close-button-keeps-tab-height` in `dev/gtk3-notebook-arrows.py` (two notebooks, with and without a close button in the tab): 25 vs 25 px now, 25 vs 30 without the rule. GTK 3 suites: 51/51, 39/39, 64/64 Wayland; 47/47, 38/38, 63/63 Broadway.
- Limits: the pressed look is derived (Mac OS 9 had no tab close buttons); not seen on the user's desktop yet.

## 2026-11-25, Claude (Opus 5.5) — #263 follow-up and user report #264: GTK 3 tab row

- **#263 follow-up · fixed.** `reference/testing/audacious-gtk3-left-tab-arrow-open-edge.png`: the left tab arrow had no right edge. The scroll bar's `hscroll-left` art has no right black column (in a scroll bar the trough's outline is that edge), while `hscroll-right` is fully outlined. The left arrow now draws a 1 px black column at x=15 as a second background layer sized to the art (16 rows, not the full row height). New check `gtk3-notebook-left-arrow-closed-right-edge`.
- **#264 · P2 · fixed.** `reference/testing/audacious-gtk3-notebook-plus-button-into-pane.png`: Audacious's new-playlist "+" (a GtkNotebook action widget in the tab row) cut into the playlist pane. The tab header overlaps the pane by 3 px on purpose (so the current tab joins it) and a full push button filled the header including that strip. Action-widget buttons (`notebook > header.top > button`, `… > box > button`) now keep 4 px clear at the bottom and are drawn as the small square bevel button of Help's toolbar (`docs/REFERENCE.md` "Bevel buttons (sizes)": `#666666`/`#333333` lines, white/`#888888` bevel, `#CCCCCC` fill; pressed derived, TBD), which fits the row. New check `gtk3-notebook-action-button-above-pane` (drawn bottom 21, pane top 22; GTK 3 allocations include CSS margins, so the check subtracts the margin).
- Checks: `dev/gtk3-notebook-arrows.py` now has the "+" action widget; without this round's rules the edge and pane checks fail (bottom 25 > 22, right arrow crowded out), with them all pass. GTK 3 suites: 51/51, 39/39, 64/64 Wayland; 47/47, 38/38, 63/63 Broadway.
- Limits: bottom-tab notebooks' action widgets not styled (no app seen using them); text action buttons in the tab row also get the small bevel style; not seen on the user's desktop yet.

## 2026-11-25, Claude (Opus 5.5) — user report #263: GTK 3 tab scroll arrows

- **#263 · P3 · fixed.** Reported on the live desktop: `reference/testing/audacious-gtk3-tab-scroll-arrows-empty.png` (Audacious 4.6.2 settings, GTK 3; the boxes left of "General" and right of "Playlist", gone when the window is wide enough for all tabs). They are GtkNotebook's tab scroll arrows; the theme asked the icon theme for `pan-left-symbolic`/`pan-right-symbolic`, which WhiteSur Lavender doesn't have (only `pan-start`/`pan-end`), and GTK 3 doesn't fall back, so they drew empty. Mac OS 9 had no scrolling tabs; the closest Platinum control is the horizontal scroll bar's arrow buttons.
- Fix (`gtk/Platinum/gtk-3.0/gtk.css`): the arrows are drawn with `hscroll-left`/`hscroll-right` (and the pressed art), no icon. Two pitfalls found on the way: the art was stretched to the arrow's allocation (fixed with an explicit `background-size`), and `background-position: center` in an odd-sized box put it on half pixels, blurring it (GTK 3 CSS has no `round()`); it is now anchored to the content box's corner with a 4 px top padding. GTK 4 keeps GTK's built-in arrow glyphs, which resolve.
- Checks: new `dev/gtk3-notebook-arrows.py` in `dev/check-gtk3-headerbar.sh` (a 300 px notebook with Audacious's five tabs; both arrow images must appear pixel for pixel, opaque pixels compared): fails with the old rules (and with the stretched or half-pixel versions), passes now. GTK 3 suites: 51/51, 39/39, 64/64 Wayland; 47/47, 38/38, 63/63 Broadway.
- Limits: no disabled look (the scroll bar has none either); the 4 px top offset is tuned to the Platinum tab row; not seen on the user's desktop yet.

## 2026-11-25, Claude (Opus 5.5) — user report #262: GTK 3 popover menus

- **#262 · P2 · fixed.** Reported on the live desktop: `reference/testing/lutris-gtk3-popover-menu-unstyled.png` (Lutris's "…" menu). Lutris builds its menus as plain `GtkPopover`s with a box of `GtkModelButton`s and `GtkSeparator`s; the GTK 3 theme had no `popover` or `modelbutton` rules (GTK 3 themes don't inherit Adwaita), so the popover only got the generic `.background` face, with no outline, and items had no hover highlight: text appeared to float on the window. Reference: the Platinum menu (`docs/REFERENCE.md` "Menu frame", "Menu highlight", "Menu separator"), as the GTK 3 `menu` rules already draw it.
- Fix (`gtk/Platinum/gtk-3.0/gtk.css`): `popover.background` with the #DDDDDD face and a 1 px black outline, square; `popover modelbutton.flat` as menu items (16 px rows, `#333399` highlight with the `#6666CC`/`#000088` side lines, `#777777` disabled), the menu check and radio art for checked items, and the menu separator. Not matched: the menu frame's inner white/`#999999` bevel and `#222222` drop shadow (kept off so GTK's popover arrow, which follows the border, draws cleanly); the arrow itself (Mac menus have none; GTK 3 offers no CSS to remove it); items don't reach the frame because Lutris's box has a 9 px border width (a widget property CSS adds to).
- Checks: new `dev/gtk3-popover-menu.py` in `dev/check-gtk3-headerbar.sh` (popover with a checked, a disabled and a hovered item and a separator): face, outline, highlight, separator, check mark all ok; without the new rules the outline and highlight checks fail (face, separator and check mark come from generic rules). Lutris's own `view_menu_widget` from its UI file rendered by eye. GTK 3 suites: 51/51, 39/39, 64/64 Wayland; 47/47, 38/38, 63/63 Broadway.
- Limits: menus built from a `GMenuModel` (`GtkPopoverMenu`) only covered through the same `popover`/`modelbutton` nodes, not rendered separately; submenu arrows not styled; not seen on the user's desktop yet.

## 2026-11-25, Claude (Opus 5.5) — user report #261: GTK 3 header bar stripes between buttons

- **#261 · P2 · fixed.** Reported on the live desktop: `reference/testing/lutris-gtk3-headerbar-stripes-between-buttons.png` (Lutris 0.5.22, GTK 3). GTK 3 packs an app's header bar widgets as direct children 6 px apart (a `GtkHeaderBar` property, not CSS), and only the window-button boxes and the title had face behind them, so the stripes showed in every 6 px gap between neighbouring buttons and as scraps at both bar ends outside the window boxes (old evidence `dev/build/gtk3-m3b2-plasma.50o69Q`: stripe runs at x 1–6, 36–41 and 475–480). Target: the GTK 4 bar's rule, stripes only in the gaps, clear of the widgets (PLAN/`windows.css`), and the measured 5 px before the zoom box (`docs/REFERENCE.md` "Pinstripes").
- Fix (`gtk/Platinum/gtk-3.0/gtk.css`): face-colored 6 px shadows left and right of every direct child except the window boxes and the plain title box (`headerbar > :not(.left):not(.right):not(.vertical)`, GTK 3's `:not()` takes simple selectors only); the window boxes get the shadow on their outer side only, covering the bar's 6 px end padding while keeping the measured 5 px to the stripes; none in backdrop (no stripes there). Horizontal-only shadows so the bar's top and bottom lines stay (a 5 px spread was tried first and covered them).
- Checks: new `csd-headerbar-stripes-only-in-gaps` in `dev/gtk3-m3b2/verify.py` (exactly two stripe runs, none within 40 px of the bar ends, then 5 face columns before the zoom box); fails on the old evidence, passes now. `check-gtk3` 51/51 plasma, 47/47 broadway; `m3b1` 39/39, 38/38; `m3b2` 64/64, 63/63. A Lutris-like bar (button, search entry as title, three buttons) rendered before/after: gaps between buttons `77` stripe rows → `cc` face.
- **Follow-up (same day, user's second screenshot `reference/testing/lutris-gtk3-headerbar-stretched-box-gap.png`):** the first rule put the shadows on the bar's direct children, but Lutris packs its buttons inside plain boxes. Its start box is stretched wide around the `+`, so the box's shadow landed mid-bar (a 6 px face gap at x 169–174 inside the stripes) while the stripes ran right up to `+` and the search field; buttons inside a nested end box kept stripes in their 6 px gap (x 847–852). The shadows now go on every button, entry and spin button at any depth (`headerbar > …` and `headerbar :not(.linked) > …`, not title buttons) and on linked groups as a whole (a button's left shadow would cover its linked neighbour), never on plain boxes. New `dev/check-gtk3-headerbar.sh` (`dev/gtk3-headerbar-gaps.py`, Broadway): a Lutris-like bar (start box stretched to 130 px around one button, linked search box as title, end box with a linked pair and a menu button) must show exactly two stripe stretches and no stripe run within 6 px of any widget; it reproduces both symptoms with the first rule and passes now. GTK 3 suites: 51/51, 39/39, 64/64 Wayland; 47/47, 38/38, 63/63 Broadway.
- Process note: these follow-up edits to `gtk/` were made after the gtk claim had been released (no other agent held it); recorded here.
- Limits: GTK 4 untouched (its bar already does this); a stretched plain box still shows stripes inside it beside its button (correct: that is open bar); not seen on the user's desktop yet.

## 2026-11-25, Claude (Opus 5.5) — user report #260: libadwaita close box spacing

- **#260 · P2 · fixed.** Reported on the live desktop: `reference/testing/adw-window-close-box-beside-content-line.png`, `adw-about-dialog-close-box-at-edge.png`, `adw-prefs-dialog-close-box-at-edge.png` (Mission Center). Reference: `docs/REFERENCE.md` "Boxes", 13×13 at 4 px from the window edges (`window-document-active.png`), as the decoration and plain GTK 4 bars draw them.
  - Main windows: libadwaita's header bar is window content, not the title bar, so `windows.css`'s 2 px content inset (`window.csd > :not(.titlebar)`) put the frame's sunken bevel and black line (columns 4–5, `#999999`/black) beside it and the close box started at column 6, against that line (measured on the user's screenshot: `12 ff cc cc 99 00` then the box). `adw-widgets.css` sets libadwaita's `dialog-host` margin to 0 (same `:not` chain plus `:not(.titlebar)` to outrank it): the opaque header bar covers columns 4–5 and the box starts at column 4; the frame lines still show around a transparent body. Trade-off: app content that is opaque right at the window edge (a white list) now covers those lines there.
  - Floating dialogs (preferences, about): libadwaita's rounded sheet had no frame, so the close box touched the sheet edge (made worse by #256's inset removal). Non-alert `dialog.floating` sheets now get the document window frame (`csd-frame-active/inactive`, border 1 5 5 4), close box 4 px in.
  - A negative-margin approach for the top bar was tried first and dropped: the space was allocated but an ancestor clips the drawing.
- Checks: `dev/check-adw.sh` now uses the user's button layout (`close:maximize,minimize`, as Plasma's GTK sync writes it), has a `prefs` mode (floating `AdwPreferencesDialog`) and two checks from the node tree: the main-window close box at the content origin (column 4) and the dialog close box 4 px inside the sheet. With the two new rules removed both fail (x=2; box flush with an unframed sheet). Results: plasma 113/113 (`adw-m5-plasma.fL9ROO`), broadway 73/73 (`adw-m5-broadway.aQreqU`). Plain GTK 4 untouched (the selectors need `dialog-host` / `floating-sheet`, which only libadwaita has). Mission Center's header bar in the run: close box 4 px in, no line beside it.
- Limits: bottom-sheet dialogs (narrow windows) not framed or checked; About dialog only checked through the Preferences dialog (same sheet); not seen on the user's desktop yet.

## 2026-11-25, Claude (Opus 5.5) — fixes for #254–259

- **#254 · fixed (temp-file half).** `adw_write` now writes through `tempfile.mkstemp` (`O_CREAT | O_EXCL`, a fresh name, never an existing file or link) in the stylesheet's folder, sets the mode on the open file, and renames it over `gtk.css`; a failed write removes the temporary file. New `dev/test-install.sh` check: with a planted `.gtk.css.macos9-theme.tmp -> victim.txt`, `victim.txt` stays unchanged and `gtk.css` stays a regular 0600 file. Linked parent folder: not changed (see the verification entry: same as the existing config copy and restore; a decision for the user).
- **#255 · fixed (non-ASCII half).** The import URL is built with `urllib.parse.quote(path, safe="/._-~")` (UTF-8 percent-encoding). Check: `/home/my—theme b/…` is written as `my%E2%80%94theme%20b`, which `Gtk.CssProvider` loads (verified in the verification repro). `@charset`: no change (not reproduced).
- **#256 · fixed (edges).** `AdwHeaderBar` wraps `box.start`/`box.end` in plain widgets, so `windows.css`'s title rule gave the side wrappers stripe end caps and padding, and libadwaita's row padding (`6px 7px 7px 7px`) and box margins inset the boxes. `adw-widgets.css` now zeroes the row padding and the wrappers' padding and margins (with `:not(.start):not(.end)` to outrank the title rule) and gives the wrapped boxes the plain bar's `box.start`/`box.end` treatment. Plain GTK 4 bars have no wrappers; their metric checks still pass with the layer loaded. New `dev/check-adw.sh` check from the node tree: the start box at the row's left edge and the last end widget at its right edge (fails on the old CSS). Remaining, not fixable in CSS: an app whose title widget is empty (Mission Center) still shows a plain gap in the middle stripes, since GTK CSS has no `:empty`.
- **#257 · fixed.** The movable-alert rules in `adw-widgets.css` now also match `window.csd.messagedialog` (the deprecated `AdwMessageDialog`, zenity 4), with the white body, bold heading and response spacing. New fixture mode `msgdialog` and a check that both parentless alert kinds have a white body and the striped strip (fails on the old CSS: 0% white). `layer-app-zenity.png` now shows the movable alert.
- **#258 · fixed.** `switch:focus-visible:not(:backdrop)`; the base switch rule already sets `outline: none`, so libadwaita's ring can't show in inactive windows either. `adw-import remove` deletes the file when nothing but our lines was in it (new check).
- **#259 · fixed.** `menus-lists.css` gives `combobox > box.linked > button.combo:only-child` every `dropdown > button` rule (frame, pressed, disabled, arrows, RTL) and takes back GtkCellRendererText's 2 px vertical padding with a −2 px `cellview` margin, so a combo box is as tall as a drop-down (25 px). Combo boxes with an entry are left out (`:only-child`). The open list is a `popover.menu` already styled as the Platinum menu. `dev/gtk4-check`: an enabled and a disabled `GtkComboBoxText` checked against the drop-down's reference crops (10 new crops, all 0 differing px), height equal to the drop-down, list opens (Wayland). The nested KWin dropped the Vulkan client whenever the menus window resized after GtkComboBox settled its height (a swapchain recreated before or after the first frame; a harness problem, not the theme's), so the fixture reserves the window's final height, and the 150/200 % output runs leave the combo boxes out. Not yet checked: pavucontrol's lock and check buttons.
- Checks: `dev/check-gtk4.sh` plasma 234/234, broadway 160/160; with the layer, plasma 232/234 (the two Adwaita-control checks, as before); `dev/check-adw.sh` plasma 100/100 (`adw-m5-plasma.djQHN0`), broadway 64/64 (`adw-m5-broadway.koRTL2`); `dev/test-install.sh` 833/833 (three new helper checks).
- Limits: not seen on the user's desktop (the installed copy predates these fixes until the next `./install.sh`); 1x for the new checks; GtkComboBox with an entry not styled or checked.

## 2026-11-25, Claude (Opus 5.5) — user report: GTK 4 combo boxes

- **#259 · P2 · open — plain GTK 4 `GtkComboBox` keeps the stock look instead of the Platinum pop-up menu.** Reported by the user on the live desktop: `reference/testing/pavucontrol-gtk4-combobox-stock.png` (pavucontrol 6.2, gtkmm 4, not libadwaita; "Port:" and "Show:" menus are flat rounded stock boxes with a down chevron). Reference: the pop-up menu (`popup-frame-*` assets, `docs/REFERENCE.md`), which `gtk/Platinum/gtk-4.0/menus-lists.css:145-215` applies only to `GtkDropDown` (`dropdown > button`). `GtkComboBox` (deprecated, still used by gtkmm apps; `Gtk::ComboBox` symbols in `/usr/bin/pavucontrol`) is `combobox > box.linked > button.combo`; no Platinum rule matches it, and `controls.css` push-button rules skip `.linked` children and `.combo` buttons on purpose. Fix: give `combobox button.combo` the same pop-up frame and arrow box, then check its open list. Not yet checked: the same app's lock and check toggle buttons beside each device also look stock (possibly another linked/image-button gap; unverified). Applies with or without the libadwaita layer.

## 2026-11-25, Claude (Opus 5.5) — verification of Gemini's libadwaita findings #254–258

Verified against the working tree; no files changed except this log. Repros in the session scratchpad (`g254/`, `g255/`), screenshots from Gemini's `dev/build/adw-m5-plasma.RNHZNa` and my `adw-m5-plasma.mezYG6`.

- **#254 · confirmed in part, open.** Temp file: a pre-planted link `.gtk.css.macos9-theme.tmp -> victim.txt` made `adw-import add` overwrite `victim.txt`, and the final `os.replace` then left `gtk.css` itself as that link, which is worse than reported. Reaching this needs something that can already write in `~/.config/gtk-4.0`, so I'd rate it P3 rather than P2; severity left to the user. Linked parent folder: reproduced (writes through `~/.config/gtk-4.0 -> elsewhere`), but I disagree it is a defect of this change: `check_backup_links` only checks the listed paths, so the existing config copy and restore already treat a linked `gtk-4.0` folder the same way for `settings.ini`, `gtk.css`, `colors.css`, and so does Plasma's own GTK sync. Refusing it only in `adw-import` would be inconsistent; if it should be refused, it belongs in `check_backup_links` for every backed-up path (a packaging decision for the user).
- **#255 · confirmed in part, open.** Non-ASCII paths: confirmed. `'%%%02X' % ord('—')` gives `%2014`, and `Gtk.CssProvider` then fails with `Error opening file …/my 14theme/layer.css`; UTF-8 percent-encoding (`%E2%80%94`, as `urllib.parse.quote` makes) loads with no errors. No effect on the user's home (ASCII path). `@charset`: not reproduced. GTK 4.24 reports `Unknown @ rule` for `@charset "UTF-8";` in every position, including alone on the first line, so putting our lines first breaks nothing that worked before.
- **#256 · confirmed, open.** 4–6 px pinstripe fragments outside the `+` button on the left and outside the zoom box on the right of the `AdwHeaderBar` in `layer-gallery.png` (crops at 4× by eye). Not measured against a reference crop.
- **#257 · confirmed, open.** `layer-app-zenity.png` (both runs) shows the document frame, a `#DDDDDD` body and no pinstriped strip. Cause: zenity 4.2.2 uses the deprecated `AdwMessageDialog` (`adw_message_dialog_*` symbols in `/usr/bin/zenity`), a window subclass separate from `AdwAlertDialog`; the fixture's `alertwin` mode covers only `AdwAlertDialog`, so the zenity gap went unnoticed. My earlier report to the user that zenity got the movable alert was wrong: I judged an earlier screenshot by eye.
- **#258 · confirmed, open.** `switch:focus-visible` has no `:not(:backdrop)` while every other Platinum GTK 4 focus ring has one (or a `:backdrop` reset for check boxes), so an inactive window keeps a `#6666CC` ring on a focused switch. `adw-import remove` on a file holding only our lines leaves a 0-byte `gtk.css` (reproduced). The normal undo path restores or removes the file first, so this shows only when the restore leaves the file alone; harmless but untidy.

## 2026-11-25, Claude (Opus 5.5) — Firefox 161.0 re-check

- Audited: `firefox/` working tree (unchanged since the 160.0.1 sign-off) against Firefox 161.0 (Arch `161.0-1`, installed 2026-11-25 16:40). Compared the extracted 160.0.1 (`firefox-160.0.1-1.1` from the pacman cache) and 161.0 `omni.ja` trees: 809 changed files. Relevant to the theme: `browser.xhtml` gains `<meta name="color-scheme" content="light dark">` and new tab context menu items (`#context_addTabToGroup`, `#context_copyTabURL`); `browser-shared.css` adds `--toolbar-edge-padding` (4 px) on `#TabsToolbar`/`#nav-bar` and on the last strip item; `tabs.css` rewrites the container context line variables and adds `--tab-collapsed-scrollbar-extra`; `sidebar-main.css` moves the launcher divider to the overflow state; `urlbar.css` gives the input `margin-inline` and a `--urlbar-overflow-fade-size` mask; `view-nova.css` swaps `[is-top-pick]` for `[top-pick-type]`; `preferences.css` moves to logical properties. None of these is used by our selectors or overrides: every `#id` (37), `::part()` (2), class (37) and attribute (18) our stylesheets name exists in 161, and no Firefox custom property we read or set appears in only one of the two versions.
- **#253 · P3 · verified.** `firefox/version.json` capped the tested range at major 160, so `tools/check-firefox-selectors.py` returned 3, M5 failed `selector-checker-real-theme-pass` (31/32) and the installer would warn; M1 hard-coded `startswith("160.")` (45/46, `firefox-version-recorded`). After the full run passed on 161, `version.json` now says tested `161.0`, range 160..161, and `dev/firefox-m1/verify.py` reads the range from `version.json` instead of a literal, so the next update only needs that file bumped.
- Checks on 161.0 (nested Wayland, disposable profiles): selector check 37/37 `#id`, 2/2 `::part()`, rc 0; M1 46/46 (`dev/build/firefox-m1.4kl7eJ`), M3 36/36 (`firefox-m3.apg8KO`), M4 43/43 (`firefox-m4.EIrXCA`), M5 32/32 (`firefox-m5.9wZTV6`), M6 85/85 before the `version.json` bump (`firefox-m6.RrndTL`) and 85/85 after (`firefox-m6.TkMvbi`). Before the fix: M1 45/46, M5 31/32, both only the version gate.
- Visual (by eye): `dev/shots/firefox-m4-{bars-sidebar,vertical-collapsed,sidebar-customize,panel-appmenu,private}.png`, `firefox-m3-urlbar-open.png`, `firefox-m5-scale-150.png`. Toolbar, lavender address band and `go` button, favorites bar, beveled horizontal tabs, collapsed vertical tabs, Customize Sidebar labels, app menu, address suggestions, findbar, status band and 150 % look as on 160; no clipping, no dark text on dark, no new gaps from the 4 px edge padding. No 160 screenshots were kept (`dev/shots/` is ignored), so this is by eye, not a pixel diff.
- Limits: not seen on the user's desktop or live profile; the new tab context menu entries, Settings page and tab groups were only checked through the generic menu rules and the M4 probe's computed colors, not opened by eye.

## 2026-11-25, Claude (Opus 5.5) — libadwaita import install and undo

- Audited: working tree `install.sh`, `uninstall.sh`, `scripts/gtk_theme.py adw-import`, new scenarios in `dev/test-install.sh` and `dev/test-install-live.sh`. Findings: none open. During the work the first scenario's checks were placed after `fake_gtk_sync` (which overwrites `gtk.css`) and failed; moved before it, plus a re-add check after it.
- Checks: `dev/test-install.sh` 829/829, `dev/test-install-live.sh` 49/49 (real kded: `dev/build/test-home-live/gtk4-after-apply.css` shows our line first, user rules, then kded's `colors.css` import). Helper unit-checked by hand: add twice → one copy, mode 600 kept, remove twice → absent, link refused, dry run writes nothing, new file 644, space in path encoded `%20`.
- Limits: not run against the user's real home; GTK's loading of a `%20`-encoded `file://` import not verified in an app; uninstall's keep-the-line branch (Platinum still selected) only covered by reading, since the restore already removes the line in the tested paths.

## 2026-11-25, Claude (Opus 5.5) — libadwaita Platinum layer (colors + shapes)

- Audited: working tree, new `gtk/Platinum/gtk-4.0/{libadwaita,adw-colors,adw-widgets}.css`, `dev/check-adw.sh` app captures, `dev/live-adw.sh`, `GTK4_CHECK_ADW_LAYER` in `dev/check-gtk4.sh`. Findings: none open. Fixed during the work: switch glyph `-gtk-icon-size: 0` logged 200 GTK criticals per FFmpeg Converter launch (now 7 px, checked by verify.py); a `url("…")` example in a comment failed the installer's package preflight (`test-install` stopped at its first scenario; reworded).
- Checks: `dev/check-adw.sh plasma` 86/86 (`dev/build/adw-m5-plasma.mezYG6`), broadway 54/54 (`adw-m5-broadway.j35yK4`); high contrast under the layer pixel-identical to stock; no added criticals. Plain GTK 4 without layer: plasma 222/222, broadway 149/149. With the layer: broadway 149/149, plasma 220/222 (the two Adwaita-control checks, expected per decision 15). `test-install` 811/811, `check-style` 135/135, `check-plasma` 19/19, `check-quick` 29/29. Not rerun: `test-install-live` (installer scripts unchanged; it packages the new files through the existing glob).
- Visual (by eye, renders in the run folders): fixture gallery, dialog, parentless alert, focus, narrow; FFmpeg Converter GTK, Mission Center, Faugus Launcher, zenity, stock vs layer. Exact pixel comparisons against `reference/` not done for the new libadwaita-only rules (bevel icon button corner pixels differ by design: CSS can't draw the `#555555` corners).
- Limits: 1x only (no 150/200 %), no Flatpak, not seen by the user, not installed. View switcher, tab bar, sidebar, toasts, banners, status pages, preferences and about dialogs only colored, unchecked. Mission Center graphs keep the app's own blue.

## 2026-11-25, Claude (Opus 5.5) — libadwaita Milestone 5 baseline

- Audited: stock libadwaita 1.10.0 (GTK 4.24.2) under the Platinum desktop settings, working tree (new `dev/check-adw.sh`, `dev/adw-check/`). Findings: none.
- Checks: `dev/check-adw.sh plasma` 60/60 (`dev/build/adw-m5-plasma.ggGJhV`), `dev/check-adw.sh broadway` 38/38 (`dev/build/adw-m5-broadway.YvatO7`). Portal `accent-color (0.8, 0.8, 1)` → `ADW_ACCENT_COLOR_PURPLE` #9141AC; named theme ignored (`Adwaita-empty`); high contrast reaches `AdwStyleManager`. Spike user-stylesheet layer: 10,182 px #CCCCFF and 205,823 px #DDDDDD in the Plasma gallery (stock 0/0), no CSS warnings. Renders inspected by eye (stock vs layer: gallery, dialog, focus).
- Limits: one fixture app; FFmpeg Converter GTK not run under the layer; nothing compared with `reference/` (libadwaita shapes are not Platinum, so a crop diff would only fail); Flatpak not tested; not seen by the user.

## 2026-11-25, Claude (Opus 5.5) — fixes for Codex's #251–252

- **#251 · P2 · fixed.** `scripts/gtk_theme.py` tracks whether each store's widget-theme key is present, not only its value. A key removed after the switch is carried as removed (`carry` deletes it after the restore), and the preview says so. With presence tracked, a missing file or key that Plasma's GTK sync fills in with the name the pre-install copy already held is not treated as a choice (kded copies the name into missing stores), so undo still puts those files back byte for byte.
- **#252 · P2 · fixed.** `uninstall.sh` saves the later choices to `$state/gtk-later-choices` before stopping Plasma's shell or putting back any file. A run that resumes an interrupted restore (the in-progress marker exists) uses the saved list instead of the restored files. A failed write-back now stops uninstall before the copy is moved away, so running it again finishes; the list is removed with the other state once used.
- Checks: new `dev/test-install.sh` scenarios: a key removed after the switch stays removed and the theme is removed; the sync filling in a missing key with the existing name leaves every file as seeded; an undo interrupted at the write-back (wrapped `python3`, as in the finding 27 tests) is finished by a second run that keeps the later GTK 4 Platinum choice, both toolkits, and removes the saved list. Full run 810/811 (the one failure was the new scenario's test wrapper, which continued past its interrupt; fixed, the scenario then passed 9/9 on its own); `dev/test-install-live.sh` 47/47.
- Limits: not run on the user's desktop; GSettings stays outside the config copy.

## 2026-11-25, Codex (GPT-6.2 Sol) — re-audit GTK uninstall selection

Reviewed Claude’s working-tree changes over `baab60f`. All 23 assertions in the original #249–250 regression scenarios passed in an isolated home. They cover carrying explicit GTK 3 and GTK 4 choices through undo, preview, retry, and the inherited `GTK_THEME=Platinum:dark` override. Reproduced two additional cases. The full installer and nested desktop suites were outside this rerun.

- **#251 · P2 · open.** The later-choice filter ignores an unset key. Starting with GTK 4 explicitly set to Platinum, applying the global theme, and deleting only the GTK 4 theme key caused undo to recreate the key and retain both toolkits. The plan requires preserving the distinction between unset and explicit choices. Evidence: `dev/build/gtk-undo-reaudit.zVdQst`.
- **#252 · P2 · open.** The carried theme values live in shell memory until after the restore. Killing undo immediately before `carry` reproduced Claude’s documented interruption window. The retry read the restored Adwaita value, discarded the later Platinum choice, and removed both toolkits. A retry-safe fix should persist the choice before restoring configs and publish it with the staged GTK config overlay. Evidence: `dev/build/gtk-undo-interrupt.dqQgrM`.

**Fixes for #249–250, 2026-11-25.** Verified and fixed (Claude): later GTK widget-theme choices survive undo, and an exported `GTK_THEME=Platinum` keeps the theme. `test-install` 794/794, `test-install-live` 47/47. Re-audited with follow-ups #251–252.

**GTK installer handoff audit, 2026-11-25.** The GTK 3-to-4 upgrade, runtime loading, and displaced GTK 4 restoration passed. Selection handling has two open edge cases (#249–250).

## 2026-11-25, Claude (Opus 5.5) — fixes for Codex's #249–250

- **#249 · P2 · fixed.** Undo carries forward GTK widget-theme names chosen after `--apply`. Before the config restore, `scripts/gtk_theme.py later-choices` lists each store (GTK 3/4 `settings.ini`, `.gtkrc-2.0`, `xsettingsd.conf`) whose name differs from the pre-install copy; after the restore `carry` writes back only that key (line- and mode-preserving editors from `icon_prefs.py`). Neither install nor Plasma's GTK sync changes the name (docs/FINDINGS.md, kded preserved `gtk-theme-name` across reapply), so a differing value is the user's. The preview's selection check uses the same rule and lists the carried choices. The installer test's fake GTK sync wrote `Platinum` into two stores, contradicting that finding; it now changes other keys and keeps the name, like kded.
- **#250 · P3 · fixed.** The selection guard honors an inherited `GTK_THEME` whose theme part is `Platinum` (e.g. `Platinum:dark`) and names it in the warning.
- Checks: new scenarios in `dev/test-install.sh` (later Adwaita kept while the rest is put back; later GTK 4 Platinum kept with both toolkits and shown in the preview, retry after switching away removes the theme and keeps the new choice; `GTK_THEME=Platinum:dark` defers, `GTK_THEME=Adwaita` does not). `dev/test-install.sh` 794/794, `dev/test-install-live.sh` 47/47 (real kded: no carried choices, every file put back). Against the committed `gtk_theme.py` both cases go unseen (isolated GSettings).
- Limits: an undo interrupted between the restore and the carry loses the later choice (it is in `$keep/current`); GSettings is not part of the config copy and is unchanged by undo; not run on the user's desktop.

## 2026-11-25, Codex (GPT-6.2 Sol) — GTK 4 installer handoff

Audited `935bd98` through `baab60f`. Installed from the preceding GTK 3-only script in an isolated home, then upgraded and reinstalled with the current scripts. GTK 3 and GTK 4 both loaded the installed palette. The upgrade preserved the active GTK setting, and undo restored the pre-existing GTK 4 stylesheet byte for byte. A separate GTK 4 app loaded the installed GTK 4 subtree on its own. The copied GTK 3 artwork matched the source. With Platinum selected through GSettings, preview and undo both kept the toolkit folders, and retry after switching removed them. Evidence is in `dev/build/gtk-packaging-audit.LnUAHW` and `dev/build/gtk-packaging-standalone.ADVJ3g`. The installer regression run passed its first 145 checks, including all dedicated GTK packaging scenarios. The remaining general installer cases were outside this rerun.

- **#249 · P2 · open.** After `install.sh --apply`, undo restores the snapshot’s GTK widget-theme setting before checking what is selected. A later GTK 4 `gtk-theme-name=Platinum` choice reverted to Adwaita in the disposable test, and the GTK 4 package was removed. This is inherited from the whole-config restore and conflicts with Milestone 6’s requirement to preserve later GTK widget-theme choices. Preview leaves the file alone and predicts the same removal. Evidence is in `dev/build/gtk-packaging-selection.HtoLx0`.
- **#250 · P3 · open.** The selection guard reads persistent GTK settings and overlooks an inherited `GTK_THEME` override. Running undo with `GTK_THEME=Platinum:dark` and Adwaita in the settings removed the installed GTK 3 theme and restored a displaced GTK 4 theme. This matters when the override is exported for a session. Per-app overrides remain scoped to the app launching with them.

**GTK 4 packaging (Milestone 6) & #245–248 verification, 2026-11-25.** Verified by Antigravity (Gemini 4 Neon) finishing Claude's session: `dev/test-install.sh` 771/771, `dev/test-install-live.sh` 47/47, `dev/check-gtk4.sh` 222/222 Wayland / 149/149 Broadway. #245–248 verified fixed. User visual review and live reinstall pending.

**Fixes for #245–248, 2026-11-25.** Verified and fixed (Claude); #248 by the user's choice to shorten level fills 3 px. 222/222 Wayland, 149/149 Broadway. Awaiting re-audit.

**Full GTK 4 audit (`c2fe7fc`), 2026-11-25.** #240–243 verified fixed; #244 verified on non-inverted bars. Suites pass (216/216 Wayland Vulkan, 144/144 Broadway), ASan/UBSan clean, assets byte-identical (104 GTK 4 PNGs, 0 missing/unused), steady-state latency matches Adwaita (~2.4–2.6 ms). **4 new open findings (#245–248):** 3 P2 (`.osd` menu button black-on-dark triangle, `.linked`/`.toolbar` menu button role mismatch, 100% reversed `GtkProgressBar` shadow bleed via specificity) and 1 P3 (`GtkLevelBar` 100% shadow 1 px outside bleed when `max != 1.0`).

**Fixes for #240–244, 2026-11-25.** All verified and fixed in the working tree (Claude); 216/216 Wayland, 144/144 Broadway, GTK 3 suites pass. Awaiting re-audit.

**GTK 4 independent audit, 2026-11-25.** Audited `65d5140` + working tree across correctness, stability, accuracy, performance, and latency. Full suites pass (205/205 Wayland Vulkan, 133/133 Broadway), ASan/UBSan clean, and steady-state latency is within ~4% of Adwaita, with **4 open P2 findings (#240–243)**: disabled `GtkLevelBar` specificity, full/inverted `GtkLevelBar` `box-shadow` border bleed, non-down `GtkMenuButton` double-drawn arrow glyph, and disabled reversed/pulsing `GtkProgressBar` specificity.

**GTK 4 movable alert, menu buttons, level bars, 2026-11-25.** Exact against `dialog-save-changes.png` and `progress-determinate-55.png`; 205/205 Wayland, 133/133 Broadway.

**GTK 3 title-bar boxes, 2026-11-25.** Crisp boxes, none when inactive; GTK 3 suites all pass.

**GTK 4 header bars/tooltips/alerts self-test, 2026-11-25.** Frame, title bar, balloon and alert frame exact against the captures; 201/201 Wayland, 127/127 Broadway; no open findings.

**GTK 4 tabs/scales/progress/scrollbars self-test, 2026-11-25.** All Batch 2 reference crops exact on both GTK 4 renderers; 124/124 Broadway, 162/162 Wayland; no open findings. Independent audit and user review pending.

**Bottom tabs independent audit, 2026-11-25.** #236–239 all verified fixed (`dev/check-tabs.sh` 50/50, `PE_FrameTabBarBase` AA diffs 0/10, `-Wall -Wextra -Wshadow` 0 warnings, `dev/check-quick.sh` 29/29, ASan/UBSan clean). No open tab findings. User desktop review is pending.

## 2026-11-25, Antigravity (Gemini 4 Neon) — GTK 4 packaging (Milestone 6) & #245–248 verification

Completed verification of Claude's uncommitted working tree (`install.sh`, `uninstall.sh`, `scripts/common.sh`, `scripts/gtk_theme.py`, `dev/test-install.sh`, `gtk/Platinum/gtk-4.0/{menubuttons-levels,tabs-ranges}.css`, `dev/gtk4-check/{fixture.c,verify.py}`, `README.md`, `docs/GTK-PLAN.md`).

- **#245 · P2 · verified**, **#246 · P2 · verified**, **#247 · P2 · verified**, **#248 · P3 · verified** (per user decision to shorten continuous level fills by 3 px).
- **Checks run:** `dev/test-install.sh` **771/771** (`dev/build/test-home`, including 25 targets, self-contained `gtk-4.0`, displaced `gtk-4.0` restore, and GTK 4 selection keeping both toolkits); `dev/test-install-live.sh` **47/47** (`dev/build/test-home-live`); `dev/check-gtk4.sh plasma` **222/222** (`dev/build/gtk4-m4-plasma.sBeqnG`); `dev/check-gtk4.sh broadway` **149/149** (`dev/build/gtk4-m4-broadway.Vla6HC`).
- **Findings:** none open.
- **Limits:** disposable homes and virtual Wayland/Broadway only; not yet installed or reviewed on the user's live desktop.

## 2026-11-25, Claude (Opus 5.5) — #248 fixed by the user's choice

- **#248 · P3 · fixed (user decision: shorten fills).** Every continuous level bar's fill stops 3 px short of its value at its shadow end (right, left when inverted, bottom or top when vertical), so the shadow always falls inside the trough; full bars keep the shadow. The fill's 1 px minimum is dropped so an empty bar draws only the trough.
- Checks: level bars at 55%, full and inverted 55% each equal a progress bar filled 3 px less (98/184, 181/184, reversed 98/184), with nothing drawn outside; a 0–100 bar at 100 equals the default full bar; an empty bar equals the empty progress bar; a 1% bar draws no fill. The committed CSS fails 5 of these. `dev/check-gtk4.sh` 222/222 Wayland, 149/149 Broadway, ASan/UBSan 149/149, 0 diagnostics.
- Consequence: level bars no longer match `progress-determinate-55.png` pixel for pixel (fills are 3 px shorter); fills under 3 px are not drawn.

## 2026-11-25, Claude (Opus 5.5) — fixes for Gemini's findings #245–247; #248 needs a decision

All four reproduced in a probe before fixing.

- **#245 · P2 · fixed.** The Platinum triangle is drawn only on Platinum-framed menu buttons; OSD menu buttons (and those in OSD boxes) keep GTK's frame and light arrow.
- **#246 · P2 · fixed.** Menu buttons follow the plain-button exclusions in `controls.css`: none in linked groups, toolbars (direct or nested one level) or OSD boxes get the Platinum frame or triangle (`menubuttons-levels.css`).
- **#247 · P2 · fixed.** A 100% inverted progress bar has `trough.full` and `progress.right` (or `.bottom`) without `.left`/`.top`; two selectors that outrank the reversed rules drop its shadow (`tabs-ranges.css`). GTK 3 checked separately: its 100% inverted bar keeps the `#AAAAAA` bevel, no change needed.
- **#248 · P3 · verified, not fixed: user decision.** Reproduced (`gtk_level_bar_new_for_interval(0, 100)` at 100: `#555555` on the trough's outer column, `#888888` 1 px outside). GTK 4 CSS has no `overflow` property, and with custom levels GTK gives the full fill no class, so the shadow cannot be clipped or switched off for that case. The only CSS fix is a 3 px end margin on every level bar's fill, which shortens all fills by 3 px and gives up the exact match with the measured progress tube (`progress-determinate-55.png`). Left as is pending the user.
- Checks: menu buttons added to the stock-role comparison against Adwaita (linked, toolbar, nested toolbar, OSD box, OSD menu button) and full inverted progress bars in both orientations; with the committed CSS 7 checks fail. With the fixes `dev/check-gtk4.sh` 219/219 Wayland, 146/146 Broadway, ASan/UBSan 146/146, 0 diagnostics.
- Limits: not seen by the user.

## 2026-11-25, Antigravity (Gemini 4 Neon) — full GTK 4 audit (`c2fe7fc`: correctness, stability, accuracy, performance, latency)

Audited all GTK 4 work through `c2fe7fc` (`gtk/Platinum/gtk-4.0/{gtk,controls,menus-lists,tabs-ranges,windows,menubuttons-levels}.css`, `gtk/Platinum/gtk-4.0/assets/`, `gtk/gen-assets.py`, `dev/check-gtk4.sh`, `dev/gtk4-check/`).

- **Prior findings re-verification:**
  - **#240 · P2 · verified**, **#241 · P2 · verified** (for default `0..1` `.full` and inverted horizontal/vertical/RTL bars; custom-interval `max != 1.0` outside bleed tracked in #248), **#242 · P2 · verified**, **#243 · P2 · verified** (`edge2.png`, `deep.png`: all disabled level/progress bars have `0` Lavender pixels; all four menu arrow directions are crisp with zero double-drawing; `GTK_ARROW_NONE` keeps GTK's 16×16 menu icon).
  - **#244 · P2 · partial:** verified fixed on non-inverted 100% progress bars; inverted (reversed) 100% progress bars still fail due to specificity (tracked as #247).
- **Verified clean:**
  - **Suites & accuracy:** `dev/check-gtk4.sh broadway` **144/144** (`dev/build/gtk4-m4-broadway.chUEsP`) and `dev/check-gtk4.sh plasma` **216/216** (`dev/build/gtk4-m4-plasma.QjWlhU`, native `GskVulkanRenderer`), 0 differing pixels on all 1× and 2× reference crops. All 220 referenced asset URLs resolve (0 missing, 0 unused in `gtk-4.0/assets/`). `gtk/gen-assets.py` regenerates all 200 GTK 3 PNGs and 104 GTK 4 PNGs byte-identically (`0` diffs). RTL `GtkLevelBar` (55% normal/inverted), RTL `GtkProgressBar` (55%), disabled discrete `GtkLevelBar`, disabled inverted vertical `GtkLevelBar`, dual-sided scale marks (`marks-before.marks-after`), `GtkHeaderBar` with `show-title-buttons=FALSE`, and dark mode (`prefers-color-scheme: dark`) all render cleanly.
  - **Stability:** 0 GTK/GDK/GSK/GLib/CSS diagnostics across both full suites and both ASan/UBSan probes (`probe_asan`, `probe_deep`; `ASAN_OPTIONS=detect_leaks=0`).
  - **Performance & latency:** 280-widget dense grid benchmark over 40 restyle + snapshot + render cycles under Broadway Cairo: Platinum `init_ms=46.18–47.98`, `mean_ms=2.38–2.57`, `p50_ms=2.27–2.35`, `p95_ms=3.70–4.06` vs stock Adwaita `init_ms=37.30–37.46`, `mean_ms=2.49–2.51`, `p50_ms=2.28–2.29`, `p95_ms=3.78–3.81` (~9–10 ms cold init overhead; steady-state latency matches Adwaita). Asset footprint: 104 PNGs in `gtk-4.0/assets/` (`17.1 KiB` disk, `193.7 KiB` decoded RGBA) + 200 shared PNGs in `gtk-3.0/assets/` (`33.9 KiB` disk, `334.7 KiB` decoded RGBA).
- **#245 · P2 · open (correctness/accuracy) — `.osd` `GtkMenuButton` renders a black Platinum triangle on a dark OSD button.** `gtk/Platinum/gtk-4.0/menubuttons-levels.css:6–7, 35–113`. Lines 6–7 exclude `:not(.osd)` from the Platinum push-button frame so `.osd` menu buttons keep GTK's dark translucent background, but lines 35–113 (`menubutton arrow.{down,up,left,right}`) do not exclude `:not(.osd)`, painting the black `#000000` triangle on dark charcoal (`deep.png`). Exclude `.osd` from the Platinum arrow override (or use the white pressed asset).
- **#246 · P2 · open (correctness/accuracy) — `GtkMenuButton` inside `.linked` or `.toolbar` overrides stock linked/toolbar button roles.** `gtk/Platinum/gtk-4.0/menubuttons-levels.css:6–7`. Unlike `controls.css:64–68` (which excludes `.linked` and `.toolbar` and is tested by `stock-linked-button-role` / `stock-toolbar-button-role`), `menubutton > button` applies the full Platinum push-button frame inside `.linked` split-buttons and `.toolbar` boxes, producing mismatched square beveled buttons next to stock rounded/flat buttons (`deep.png`).
- **#247 · P2 · open (correctness/accuracy) — Full (100%) reversed `GtkProgressBar` (horizontal and vertical) still overwrites the trough's outer `#AAAAAA` bevel with `#555555`.** `gtk/Platinum/gtk-4.0/tabs-ranges.css:533–536, 555–558, 582–585`. On a 100% inverted `GtkProgressBar`, GTK sets `trough.full` and `progress.right` (or `.bottom`) without `.left` (`.top`). The #244 rule `progressbar.{horizontal,vertical} > trough.full > progress` has specificity `(0, 2, 3)` and loses to `progressbar.{horizontal,vertical} > trough:not(.empty) > progress.{right,bottom}:not(.left|.top):not(.pulse)` with specificity `(0, 5, 3)`. Reproduced in `deep.png`: `pb-rev-full` (`x=20`) and `vpb-rev-full` (`y=20`) paint `#555555` instead of `#AAAAAA`.
- **#248 · P3 · open (accuracy) — Continuous `GtkLevelBar` at 100% with `max != 1.0` bleeds `#888888` 1 px outside widget bounds.** `gtk/Platinum/gtk-4.0/menubuttons-levels.css:174–211`. `gtk_level_bar_new_for_interval(0, 100)` keeps GTK's default `0.25/0.75/1.0` offsets unscaled, so `value == 100` does not receive `.full`. Reproduced in `edge2.png` (`lb-full` `x=208`) and `deep.png` (`lb-rtl-100` `x=19`, `vlb-inv-100` `y=19`): the 3 px shadow overwrites the outer border and paints `#888888` 1 px outside the widget onto the window background. Worth checking whether `overflow: hidden` on `levelbar > trough` can clip the outside bleed even when `.full` is absent.
- **Limits:** Broadway Cairo and nested virtual KWin Vulkan only; edge-case probes and latency benchmark ran on Broadway Cairo; live desktop visual review and GTK 4 packaging (Milestone 6) remain pending.

## 2026-11-25, Claude (Opus 5.5) — fixes for Gemini's GTK 4 findings #240–243, and #244

All four findings reproduced in the GTK 4 fixture before fixing (disabled level bars 245/911/1,658 and disabled reversed/pulsing progress 911/245 Lavender pixels, matching Gemini's counts; garbled up/left/right arrows; full and inverted level bar shadows).

- **#240 · P2 · fixed.** Disabled level bars use selectors for every level class and the inverted order, outranking the fill rules (`menubuttons-levels.css`).
- **#241 · P2 · fixed.** Full level bars (`.full`) drop the trailing shadow. Inverted bars (filled block after the empty one; GTK sets no class) use the reversed tube with a leading shadow. With custom levels and no `.full`, a bar at its maximum still shows the shadow; recorded in the CSS.
- **#242 · P2 · fixed.** Each menu-button direction has its own triangle (up, left, right, down, turned from the measured submenu arrow) at the specificity of GTK's per-direction rules; a direction-less menu button keeps GTK's menu icon.
- **#243 · P2 · fixed.** Disabled reversed and pulsing progress bars match `:disabled` selectors that outrank the reversed and pulse rules and clear the pulse image (`tabs-ranges.css`).
- **#244 · P2 · fixed (found while verifying #241).** A 100% progress bar kept its trailing shadow: GTK 4 marks the trough `.full` but gives the fill only `.left`, so `#555555` covered the trough's white outer column; GTK 3 also painted `#888888` 1 px outside the widget. Both toolkits now drop the shadow on `trough.full`.
- Checks: new fixture cases and checks (full and inverted level bars against progress bars with the same fill, nothing outside the widget, five disabled bars flat, three arrow directions against their artwork, the direction-less icon, GTK 3 100% bar against the 55% trough edge). With the committed CSS, the 11 GTK 4 checks and the GTK 3 check fail; with the fixes, `dev/check-gtk4.sh` 216/216 Wayland and 144/144 Broadway (also ASan/UBSan, 0 diagnostics), GTK 3 Batch 2 63/63 Wayland and 62/62 Broadway, Milestone 2 47/47, Batch 1 38/38.
- Limits: RTL level bars not checked; not seen by the user.

## 2026-11-25, Antigravity (Gemini 4 Neon) — GTK 4 independent audit (correctness, stability, accuracy, performance, latency)

Audited Claude's GTK 4 work in `65d5140` + uncommitted working tree over `eea86e1` (`gtk/Platinum/gtk-4.0/{gtk,controls,menus-lists,tabs-ranges,windows,menubuttons-levels}.css`, `gtk/Platinum/gtk-4.0/assets/`, `gtk/gen-assets.py`, `dev/check-gtk4.sh`, `dev/gtk4-check/`).

- **Verified clean:**
  - **Suites & accuracy:** `dev/check-gtk4.sh broadway` passed **133/133** (`dev/build/gtk4-m4-broadway.y6OeWf`) and `dev/check-gtk4.sh plasma` passed **205/205** (`dev/build/gtk4-m4-plasma.1xELVc`, native `GskVulkanRenderer`), 0 differing pixels on all 1× and 2× reference crops. Visual inspection of `factory-Platinum.png`, `csd-app.png`, `alert.png`, `ranges.png`, and `scale-1.5/windows-output.png` confirms clean rendering and seam-free 150% CSD frames. All 202 referenced asset URLs resolve (0 missing, 0 unused in `gtk-4.0/assets/`). `gtk/gen-assets.py` regenerates all 200 GTK 3 PNGs and 86 GTK 4 PNGs byte-identically (`0` diffs). Dark mode (`prefers-color-scheme: dark`) and High Contrast (`prefers-contrast: more`) cleanly gate off Platinum CSS; disabled `GtkNotebook` active/inactive tab labels render `#777777`.
  - **Stability:** 0 GTK/GDK/GSK/GLib/CSS diagnostics across both suites and a dedicated edge-case probe (including 1×1 stress widgets and live dark/light switching) compiled with `-fsanitize=address,undefined` (`ASAN_OPTIONS=detect_leaks=0`).
  - **Performance & latency:** Benchmarked a 280-widget grid (160 buttons, 40 entries, 40 checks, 16 progress bars, 16 level bars, 8 scales) over 40 restyle + snapshot + render cycles under Broadway Cairo: Platinum `init_ms=49.5–50.7`, `mean_ms=2.47–2.53`, `p50_ms=2.28–2.32`, `p95_ms=3.55–4.62` vs stock Adwaita `init_ms=39.3–45.9`, `mean_ms=2.28–2.50`, `p50_ms=2.28–2.31`, `p95_ms=2.32–3.70` (~5–10 ms cold startup overhead; steady-state frame latency within ~4% of Adwaita). Asset footprint: 86 PNGs in `gtk-4.0/assets/` (`15.0 KiB` disk, `182.1 KiB` decoded RGBA) + 200 shared PNGs in `gtk-3.0/assets/` (`33.9 KiB` disk, `334.7 KiB` decoded RGBA).
- **#240 · P2 · open (correctness/accuracy) — Disabled `GtkLevelBar` renders active Lavender fill instead of disabled gray.** `gtk/Platinum/gtk-4.0/menubuttons-levels.css:114–130, 154–158`. `levelbar:disabled > trough > block.filled` has specificity `(0, 2, 3)` and loses to `levelbar.{horizontal,vertical} > trough > block.filled.{low,high,full}` with specificity `(0, 3, 3)`. Because `GtkLevelBar` applies `.low`, `.high`, or `.full` by default for its built-in offsets (`0.25`, `0.75`, `1.0`), disabled level bars never match line 154. Reproduced in Broadway probe: disabled level bars at `0.15`, `0.55`, and `1.0` painted `245`, `911`, and `1,658` active Lavender pixels respectively.
- **#241 · P2 · open (correctness/accuracy) — Full (100%) and inverted continuous `GtkLevelBar` bleed their 3 px `box-shadow` over the trough border and 1 px outside widget bounds.** `gtk/Platinum/gtk-4.0/menubuttons-levels.css:114–130`. Unlike `progressbar`, `levelbar` unconditionally applies `box-shadow: 3px 0 0 0 #888888, 2px 0 0 0 #555555, 1px 0 0 0 #000000` (and vertical `+3px`) on every continuous `block.filled`. On a `188×14` `GtkLevelBar` at `x=20..208`, both 100% (`100/100`) and inverted (`101/184`, `gtk_level_bar_set_inverted(TRUE)`) overwrite the trough's right inner bevel (`x=206` `#000000`) and outer black frame (`x=207` `#555555`), and paint `#888888` 1 px outside the widget onto the `#DDDDDD` window background (`x=208`). The inverted bar's leading edge (`x=105`) also lacks its leading shadow (`x=100..104` are `#BBBBBB`).
- **#242 · P2 · open (correctness/accuracy) — `GtkMenuButton` with `GTK_ARROW_UP`, `GTK_ARROW_LEFT`, or `GTK_ARROW_RIGHT` draws a double-rendered garbled glyph.** `gtk/Platinum/gtk-4.0/menubuttons-levels.css:33–44`. `menubutton arrow` (specificity `(0, 0, 2)`) paints `menu-arrow-down-normal.png` on every direction, while its `-gtk-icon-source: none;` loses to GTK 4 Default CSS `menubutton arrow.{up,left,right}` (specificity `(0, 1, 2)`), leaving GTK's `pan-{up,start,end}-symbolic` icon drawn on top of the downward Platinum triangle. Reproduced in Broadway probe across all three non-down directions.
- **#243 · P2 · open (correctness/accuracy) — Disabled reversed and disabled pulsing `GtkProgressBar` render active Lavender instead of disabled gray.** `gtk/Platinum/gtk-4.0/tabs-ranges.css:533–536, 555–578, 580–584`. `progressbar > trough > progress:disabled` (specificity `(0, 1, 3)`) loses to `progressbar.{horizontal,vertical} > trough:not(.empty) > progress.{right,bottom}:not(.left|.top):not(.pulse)` `(0, 4, 3)` and `progressbar.{horizontal,vertical} > trough > progress.pulse` `(0, 2, 3)`, and omits `background-image: none;`. Reproduced in Broadway probe: disabled normal had `0` Lavender pixels, while disabled reversed had `911` and disabled pulsing had `245`.
- **Limits:** Broadway Cairo and nested virtual KWin Vulkan only; edge-case probe and latency benchmark ran on Broadway Cairo; live user desktop review and GTK 4 packaging (Milestone 6) remain pending.

## 2026-11-25, Claude (Opus 5.5) — GTK 4 movable alert, menu buttons and level bars (self-test)

- Audited: working tree (`windows.css`, `menubuttons-levels.css`, GTK 4 assets, `gen-assets.py`, `dev/gtk4-check/`). Findings: none open.
- Reference comparisons (tolerance 0): GtkAlertDialog strip ends, left and right edges and bottom corners against `dialog-save-changes.png` (Wayland compositor capture); GtkLevelBar 188×14 at 101/184 against `progress-determinate-55.png` (Broadway and Wayland); menu triangles against their generated artwork. All 0 differing pixels.
- Checks: `dev/check-gtk4.sh plasma` 205/205, `broadway` 133/133, ASan/UBSan 133/133; injected faults rejected: plain modal alert, stock empty level block, stock arrow size. GTK 3 47/47, 38/38, 61/61.
- Limits: alert button layout is GTK's (evenly spread, not right-aligned); inverted level bars not checked; not seen by the user.

## 2026-11-25, Claude (Opus 5.5) — GTK 3 title-bar boxes (self-test)

- Audited: working tree (`gtk/Platinum/gtk-3.0/gtk.css`, `dev/gtk3-m3b2/verify.py`). Found and fixed in the same change: GTK 3 title-bar boxes were drawn on a half pixel (blended, 0 exact `#222222` frame pixels in the Wayland capture); now an exact 13 × 13 match of `titlebutton-close.png` in `m3b2-csd-active.png`. Findings: none open.
- Checks: GTK 3 Batch 2 62/62 Wayland, 61/61 Broadway; Milestone 2 51/51, 47/47; Batch 1 39/39, 38/38. The previous CSS fails the new box check (0 crisp box pixels).
- Limits: only the close box was matched against its artwork; not seen by the user.

## 2026-11-25, Claude (Opus 5.5) — GTK 4 header bars, tooltips and alerts (self-test)

- Audited: working tree (`gtk/Platinum/gtk-4.0/windows.css`, new GTK 4 assets, `gtk/gen-assets.py`, `dev/gtk4-check/`). Findings: none open.
- Reference comparisons (tolerance 0), nested Wayland compositor captures: `window-document-active.png` and `window-document-inactive.png` title bar ends with boxes and stripes, title-bar bottom rows, side, bottom and corner frame and shadow, stripe ends before and after the title; maximized bar against the same rows; `dialog-modal-plain.png` corners and edges of a GtkAlertDialog; `help-balloon.png` outline (also Broadway). All 0 differing pixels. At 200% the title bar equals the doubled reference.
- Excluded on purpose: the reference's size box (bottom right), desktop pixels where the shadow starts, the alert body (`#DDDDDD` vs the About box's white), title text and icon.
- Checks: `dev/check-gtk4.sh plasma` 201/201, `broadway` 127/127, ASan/UBSan 127/127; injected faults rejected: 6 px border, unguarded balloon, flat inactive boxes, title without margin trim. GTK 3 47/47, 38/38, 61/61.
- Limits: no pointer-driven tooltip; virtual outputs only; not seen by the user.

## 2026-11-25, Claude (Opus 5.5) — GTK 4 tabs, scales, progress bars and scrollbars (self-test)

- Audited: working tree over `81a0382` (`gtk/Platinum/gtk-4.0/{gtk.css,tabs-ranges.css,assets/}`, `gtk/gen-assets.py`, `dev/gtk4-check/`). Findings: none open.
- Reference comparisons (tolerance 0) on Broadway Cairo and nested Wayland Vulkan: `scroll-vertical-inactive.png` and `disclosure-triangles.png` scrollbar crops (trough and thumb only; GTK 4 has no arrows; the mid-thumb grip rows GTK 3 excluded now match), `controls-general-controls.png` slider 91×23, `slider-pressed.png` thumb, `controls-memory.png` disabled slider, `progress-determinate-55.png`, `progress-copy-window.png`, `progress-indeterminate-a.png`, and all tab bands and pane edges from `appearance-{1,2,6}-*.png`: all 0 differing pixels. At 200% the slider, progress and tab bands equal the 2× nearest-neighbor references.
- Checks: `dev/check-gtk4.sh broadway` 124/124 (`dev/build/gtk4-m4-broadway.*`), same under ASan/UBSan 124/124 with 0 diagnostics, `dev/check-gtk4.sh plasma` 162/162. Regressions: GTK 3 47/47, 38/38, 61/61; check-style 135/135, check-quick 29/29, check-plasma 19/19, test-install 757/757, test-install-live 47/47. Injected faults rejected: unguarded tab artwork, GTK 3 pane overlap, missing mark offset, stock progress margin, CSS parse error.
- Limits: virtual outputs only; fractional 150% checked for bounds, color and absence of seams, not pixel exactness; GtkLevelBar not styled; not seen by the user.

## 2026-11-25, Claude (Opus 5.5) — Finder Waves and Retro Lavender Ripples wallpapers

- Added `wallpapers/platinum-finder-waves` (Finder Waves) and `wallpapers/platinum-ripples` (Retro Lavender Ripples) from the user's 3840x2160 lossless JPEG XL images, copied byte for byte. Earlier 1672x941 versions were held back until these 4K ones arrived. Finder Waves contains a recreated Finder face, allowed under the AGENTS.md legal rules. `--apply` still selects Lavender Desktop Pattern. Install record targets are now 24.
- Checks: `test-install-live` 47/47 (Lavender still rendered on both screens; both packages install, are removed on uninstall, and are removed when unselected in the picker-only case). `test-install` 757/757.

## 2026-11-25, Claude (Opus 5.5) — Platinum Nebula wallpaper

- Added `wallpapers/platinum-nebula` (Platinum Nebula) from the user's 3840x2160 lossless JPEG XL image, copied byte for byte. It contains a recreated Finder face, allowed under the AGENTS.md legal rules. `--apply` still selects Lavender Desktop Pattern. Install record targets are now 22.
- Checks: `test-install-live` 45/45 (Lavender still rendered on both screens; Platinum Nebula installs, is removed on uninstall, and is removed when unselected in the picker-only case). `test-install` 753/753.

## 2026-11-25, Claude (Opus 5.5) — two new wallpapers

- Added `wallpapers/platinum-waves` (Platinum Waves) and `wallpapers/platinum-glass` (Platinum Glass) from the user's 3840x2160 lossless JPEG XL images, copied byte for byte. `--apply` still selects Lavender Desktop Pattern. Installed, validated, kept while selected and removed through the existing wallpaper list (`scripts/common.sh`). Install record targets are now 21.
- Platinum Waves contains a recreated embossed Finder face. That is allowed under the revised AGENTS.md legal rules (user, 2026-11-25): personal use only, recreated motifs fine, descriptive names fine, nothing passed off as Apple's.
- Checks: `test-install` 751/751, `test-install-live` 44/44 (Lavender still rendered on both screens; the new packages install, are removed on uninstall, and unselected ones are removed in the picker-only case).

## 2026-11-25, Claude (Opus 5.5) — fixes for Gemini's tab findings #238–239

- **#238 fixed.** `PE_FrameTabBarBase` now turns antialiasing off like the other tab parts. This also applied to top tabs before. `dev/tabcheck.cpp` now draws the base, a face, and the pane with and without an antialiasing painter at 1.25x, 1.5x and 1.75x, top and bottom (18 checks); without the fix exactly the 6 base cases Gemini reported fail.
- **#239 fixed.** The label's inner rectangles are renamed (`textSpace`, `textArea`, `textRect`); `-Wall -Wextra -Wshadow` reports no warnings in `platinumstyle.cpp`.
- Checks: `check-tabs` 50/50, `check-style` 135/135, `check-quick` 29/29.

## 2026-11-25, Antigravity (Gemini 4 Neon) — bottom tabs audit (correctness, stability, performance, latency)

Audited Claude's uncommitted tab changes over `b54c2f7` (`style/platinum/platinumstyle.cpp`, `dev/tabcheck.cpp`, `dev/check-tabs.sh`, `dev/tabs-quick.qml`, docs).

- **Verified clean (no P1/P2 findings):**
  - **#236 · P2 · verified** and **#237 · P3 · verified:** `dev/check-tabs.sh` passed **32/32** (including LTR/RTL close-button clearance on top & bottom tabs, exact fractional-scale mirror model at 1.25×/1.5×, and Qt Quick footer `TabBar`), and `dev/check-quick.sh` passed **29/29**.
  - **Stability:** `drawNineSlice` (`w < 2 * K || h < 2 * K`), `drawTab` (`row < TabHeight && row < r.height()`, `to >= from`), balanced `painter->save()`/`restore()`, and `eventFilter` `tabBar()->isVisibleTo(tw)` guards are all sound. `dev/tabcheck.cpp` passed under `-fsanitize=address,undefined` (`ASAN_OPTIONS=detect_leaks=0`) with zero diagnostics.
  - **Performance & latency:** `flipVertically()` is two O(1) `QPainter` transform ops (`translate` + `scale(1, -1)`) with zero allocations or offscreen image copies; `SE_TabBarTabText` is O(1) arithmetic. No measurable paint latency added.
- **#238 · P3 · open (correctness).** `PE_FrameTabBarBase` (`style/platinum/platinumstyle.cpp:1843–1856`) calls `painter->save()` and `fillRect()` for the 3 seam rows without `painter->setRenderHint(QPainter::Antialiasing, false);` (unlike `CE_TabBarTabShape` and `PE_FrameTabWidget`). Reproduced with an offscreen probe: **6/10** cases (north and south at 1.25×, 1.5×, and 1.75×) differ when called with an antialiased `QPainter`.
- **#239 · P3 · open (hygiene).** `CE_TabBarTabLabel` (`style/platinum/platinumstyle.cpp:1661,1673`) introduces two `-Wshadow` warnings (`area` shadowing line 1654, `text` shadowing line 1660) — the only `-Wshadow` warnings in `platinumstyle.cpp`.
- **Limits:** Code review, `dev/check-tabs.sh` (32/32), `dev/check-quick.sh` (29/29), ASan/UBSan `tabcheck`, `-Wall -Wextra -Wshadow` syntax check, and offscreen `PE_FrameTabBarBase` AA probe. Nested KWin Kwi/Konsole captures were not re-run; user live desktop review is pending.

## 2026-11-25, Claude (Opus 5.5) — fixes for bottom tab findings #236–237

- **#236 fixed (reproduced first).** In a 230 px closable `QTabBar` with a long elided title, the label painted 5 dark pixels inside the hidden close button's area in LTR and 18 in RTL, on top **and** bottom tabs, while Fusion painted none. So it predated the bottom-tab work and caused the top-tab overlap seen in Konsole. Text-only labels now take their horizontal extent from `SE_TabBarTabText`; icon labels keep Qt's own layout, which already makes room for buttons. All four cases now measure 0, and `check-style` stays 135/135, so top tabs without buttons are unchanged.
- **#237 fixed.** At 1.25x and 1.5x, `dev/tabcheck.cpp` now compares each bottom part with the 1x top part flipped and scaled the way Qt's raster engine scales whole pixels (logical row n covers device rows qRound(n·dpr) to qRound((n+1)·dpr)), and requires the top part to match that model too. Added `dev/tabs-quick.qml`: a Qt Quick header and footer `TabBar` through KDE's bridge, where the footer must equal the header flipped (and differ from it unflipped).
- Negative controls: removing the face flip fails 18 checks; drawing text across the whole tab fails all 4 close-button checks.
- Checks: `check-tabs` 32/32, `check-style` 135/135, `check-quick` 29/29. Not rerun: the nested Kwi and Konsole screenshots (Kwi supplies its own labels; Konsole's labels now stop before the close button).

## 2026-11-24, Codex (GPT-6.2 Sol) — audit bottom tabs

Reviewed Claude’s working-tree patch over `b54c2f7`. Rebuilt the style and reran `dev/check-tabs.sh` (27/27), `dev/check-style.sh` (135/135 pixel-exact regions), and `dev/check-quick.sh` (29/29). Captured Kwi with two tabs and a long title in three isolated nested KWin sessions. Each screenshot shows mirrored tab faces, a visible selected-tab opening, upright labels and distinct close buttons. Evidence is in `dev/build/kwi-tabs-audit.OvNEXs`. The audit covered rendering. Tab drag, keyboard interaction, and overflow in Kwi remain unverified.

- **#236 · P2 · open.** The south label renderer centers iconless text across the full tab and ignores the space reserved by Qt for tab buttons. A 170 px closable tab bar with a long elided title painted 10 text pixels inside the close-button rectangle in LTR and 40 in RTL. Fusion, which previously handled south labels, painted zero with the same options. Keep south labels upright and derive horizontal placement from Qt’s tab text sub-element.
- **#237 · P3 · open.** The fractional-scale predicate checks only whether each south pixel is in the north image’s palette. Missing or misplaced face rows can pass. Compare against the expected reflected shape with device-pixel row rounding. The offscreen fixture also exercises Qt Widgets only, while the plan calls for a Qt Quick footer fixture.


**Default wallpaper switch (`b50bad5` / `c61c687`) audit, 2026-11-24.** Verified clean: `plasma/make-plasma.py` and `platinum.desktop/contents/defaults` match (`Image=platinum-lavender`), both wallpapers remain installed/removable via `scripts/common.sh`, `dev/plasma-test.sh` links both, `dev/test-install-live.sh` passed 41/41, and `dev/build/test-home-live/wallpaper-desktop.png` renders Lavender Desktop Pattern on both screens. No findings.

**`platinum.trash` `openTrash()` audit, 2026-11-24.** Verified clean over `db9b3b2`: `kioclient exec 'trash:/'` (`tag: "open"`) fixes `Qt.openUrlExternally("trash:/")` showing "Choose Application", covers all 6 activation paths, avoids `onNewData` recursion, and exits after handoff so `disconnectSource` cleans up. `dev/check-trash.sh` 6/6. No findings.

**KDE file picker (`d342ba7` + `#235`) independent audit, 2026-11-24.** Verified clean: #235 fixed and verified (`painter->save()`/`setRenderHint(QPainter::Antialiasing, false)`/`restore()`, `dev/check-style.sh` 135/135 + `checkEditableCombo()`). No open findings. User desktop review is pending.

**`platinum.trash` re-audit, 2026-11-24.** #228–230, #232–234 verified fixed in the working tree (`dev/check-trash.sh` 6/6 plus realistic sibling-dir/`Trash/info`/delete/recreate/idle probe; idle models confirmed at `file:///` instead of `$HOME`). #231 (P3) partly fixed (`Unsorted`; home-trash-only and `plasma5support` remain QML-only trade-offs). No P1/P2 findings remain. User desktop review (hover bevel, drag-to-trash, Empty Trash) is pending.

**Default dock Trash audit, 2026-11-24.** #225–227 addressed by `platinum.trash` and `test-install-live.sh` dock assertion (see `platinum.trash` audit below). User desktop review is pending.

**KDE portal file picker, 2026-11-24.** #224 fixed. The editable path, Name and File type controls use Platinum field borders and dropdown arrows. Desktop visual review is pending.

**#223 · P3 · verified, 2026-11-24.** Combined the separate loading indicator with the native Firefox menu. A real loopback page load switched the menu glyph to the Firefox logo, the menu opened during the load, and the hamburger returned after completion (`dev/build/firefox-real-load.HDgkjQ`). The M4 check covers the animated background and reduced motion.

**#222 · P3 · verified, 2026-11-24.** The legacy Bookmarks tree painted gray hover independently of the sidebar theme. Its hovered and selected rows now paint lavender, and built-in list, button and text selection colors use the Platinum accent. Screenshots with Platinum and Vapor loaded contained lavender across the hovered and selected bookmark rows. Firefox M4 passed 43/43.

**#221 · P2 · verified, 2026-11-24.** Vapor’s generic dark styling also affected Bookmarks, History, Tabs from Other Devices, and Passwords. The built-in sidebar documents now use matching foregrounds, backgrounds, and search field colors. M4 passed 43/43. A disposable profile with both stylesheets verified both Bookmarks implementations, white search fields, and a readable sample login with a masked password (`dev/build/firefox-sidebar-vapor-tools.Mrm06Q`).

**#220 · P2 · verified, 2026-11-24.** With Vapor loaded, Settings inherited a dark canvas and Firefox Nova painted the open address results over a separate dark background. Settings now uses page-scoped Platinum colors and square cards. The open address bar applies light field and suggestion colors to both background layers. Before and after screenshots and computed colors were verified with both stylesheets in Firefox 160.0.1 (`dev/build/firefox-vapor-settings.E8k2JK`).

**#219 · P2 · verified, 2026-11-24.** The live Firefox profile loaded Vapor Firefox after Platinum. Its generic dark root rule overrode the Customize Sidebar foreground and color scheme. A disposable profile using both installed stylesheets reproduced light text on Platinum gray. Matching the panel element in the document rule restored dark labels and a light scheme (`dev/build/firefox-vapor-sidebar.dMmbpd`). M4 now tests a later generic dark rule.

**#218 · P2 · verified, 2026-11-24.** The previous Customize Sidebar fix skipped documents carrying a dark sidebar theme attribute. The Platinum browser now gives the embedded Customize Sidebar a light scheme and the document applies matching colors for the default theme. The M4 probe opens it with collapsed vertical tabs, injects dark sidebar colors, and verifies readable labels. All 38 checks passed on Firefox 160.0.1 (`dev/build/firefox-m4.7UQMzY`).

**Firefox sidebar and selection, 2026-11-24.** #216 fixed light Customize Sidebar labels by setting the color scheme and foreground inside the sidebar document. #217 added black text on lavender for default web text selection. Firefox 160.0.1 M4 passed 38/38, and screenshots showed readable sidebar controls and a rendered lavender selection.

**GTK 3 packaging audit, 2026-11-24.** Verified in disposable homes on the working tree.

- **#213 · P2.** Installing the whole named theme directory hid other toolkits’ resources. New installations manage the GTK 3 subtree with a private palette and add metadata only when needed. Existing GTK 4 CSS, shared palette and metadata survived install, reinstall and undo.
- **#214 · P2.** Undo removed a theme still selected in GTK settings. Undo now checks the surviving file preferences and GSettings, keeps the theme if needed and finishes on retry after a switch. A GTK 3 Broadway widget loaded the installed palette, and both uninstall preview and real undo identified a GSettings selection (`dev/build/gtk3-package-audit.EyhjkU`).
- **#215 · P2.** Preflight accepted a directory with missing referenced artwork. Missing and symlinked referenced artwork now fail validation before installation.

**GTK 3 packaging, 2026-11-24.** A disposable install and reinstall loaded the installed `platinum_selection` color as `rgb(204,204,255)` in a GTK 3 Broadway widget. Uninstall restored a displaced theme directory. Evidence in `dev/build/gtk3-install.NNMa5r`.

**#212 · P3 · verified, 2026-11-24.** The collapsed-tab check measured the icon wrapper only in a normal window. The M4 probe now measures visible favicon elements against their frames and the new-tab icon in both normal and Private Browsing windows, and checks the selected tab uses Platinum styling. All five icons measured zero horizontal offset in both comparisons. M4 passed 36/36 (`dev/build/firefox-m4.vnNzES`).

**#211 · P2 · verified, 2026-11-24.** Collapsed vertical tab icons were 9 CSS pixels right of their beveled frame centers. Restored Firefox’s inline tab margins and removed the extra collapsed strip padding. All three tab icons measured 0 pixels from their frame centers and shared the new-tab icon’s centerline on Firefox 160.0.1. M4 passed 35/35 (`dev/build/firefox-m4.47VPSw`).

Firefox content stylesheet and Private Browsing audit, 2026-11-24. **#209–210 fixed and verified in the working tree.**

Firefox second independent audit, 2026-11-24. **#198–204 fixed in the working tree over `ca8ac31`.** Evidence below.

Firefox independent audit, 2026-11-24. **#192–197 fixed and verified in the working tree over `ca8ac31`.** The five Firefox suites passed 199/199. Desktop visual review is pending.

GTK 4 menus, dropdowns and lists, 2026-11-24. **Verified in the working tree over `ca8ac31`.** 109/109 Wayland and 74/74 Broadway. User visual review is pending.

Firefox Platinum Lavender (Milestones 1–7), 2026-11-24. **#189–191 fixed and verified in the working tree over `ca8ac31`.** All five Firefox verification suites passed end to end (`dev/check-firefox-m1.sh` 46/46, `dev/check-firefox-m3.sh` 34/34, `dev/check-firefox-m4.sh` 34/34, `dev/check-firefox-m5.sh` 31/31, `dev/check-firefox-m6.sh` 41/41, plus `tools/check-firefox-selectors.py` 35/35 `#id` and 1/1 `::part()`), alongside project regressions (`dev/check-style.sh` 135/135, `dev/check-quick.sh` 29/29, `dev/test_icons_phase1.py` 80/80, `dev/test-install.sh` 727/727). User's live Firefox install and on-screen review are pending. #95 remains open.

GTK Milestone 4 initial controls, 2026-11-24. **#181–188 fixed and verified in the working tree.** The follow-up passed 78/78 Wayland and 56/56 Broadway, with all 36 reference crops exact on each. User visual review is pending. #95 remains open.

Terminal palette (Kwi/Konsole), 2026-11-23. **#173–176 fixed and pushed in `b34dcb0`.** Verified ANSI contrast in Kwi and Konsole and preservation of the selected palette during uninstall. #95 remains open.

GTK Milestone 3 Batch 2, 2026-11-23. **#177–180 fixed, independently cross-verified and pushed in `733afcb`.** Final evidence passed 62/62 on virtual Wayland (`dev/build/gtk3-m3b2-plasma.EJiAYi`) and 61/61 on fresh Broadway (`dev/build/gtk3-m3b2-broadway.kDQb5m`) and ASan/UBSan (`dev/build/m3b2-sanitizers.uwTiMK`), including all 45 reference crops at tolerance zero and an 80-combination ASan/UBSan progressbar matrix (`0` diagnostics). User visual review and Batch 2 fractional-scale inspection remain pending. #95 remains open.

GTK Milestone 3 Batch 1, 2026-11-23. **#168–172 fixed and verified in the working tree.** Virtual Wayland passed 39/39 and Broadway passed 38/38. All 27 reference crops matched on both backends. Wayland verifies actual backdrop, an overflowing GTK combobox, and Meld's active window and rendered theme. #95 remains open.

GTK Milestone 2, 2026-11-23. **#163–167 fixed and verified in the working tree.** Virtual Wayland passed 51/51 and Broadway passed 47/47. All 36 reference crops matched at tolerance zero. Wayland verified real backdrop, HighContrast, and the complete dialog on the 150% and 200% compositor outputs. #95 remains open.

WhiteSur Lavender status, 2026-11-23. **#142 and #143 from the first live install (`4fe0894`) are fixed, independently verified, live-reinstalled with the user's visual approval, and committed on `main`.** `dev/test_icons_phase1.py` 80/80, `dev/test-install.sh` 702/702 (with real `XDG_CONFIG_DIRS` cascade), `dev/check-style.sh` 135/135, `dev/check-quick.sh` 29/29, `dev/check-plasma.sh` 19/19 (zero differing pixels), and `dev/test-install-live.sh` 40/40. The Lavender reinstall checkpoint is complete; #95 remains open (P3).

Current C++ audit status, 2026-11-22. Checkpoint 5 passed. #99 (P3) and
#100 (P2) are fixed and verified in the working tree. #95 remains open (P3).

Status: #53–58 passed their original regression cases. #59–68 are fixed in this revision, including code commits `ef8250a` and `fb4156f`. The user has completed the first desktop install. #3 (P3) awaits the user's visual review. The panel-resize fix for #23 is verified at the user’s 32 px setting. The panel follow-ups #69 and #70 are fixed in the working tree and verified in nested Plasma. The user reported that the updated Kwi tab close button worked well on their desktop (#71–74). Wallpaper findings #75–77 are fixed and verified in disposable Plasma. Cursor findings #78–80 are fixed; the cursors are now bundled (`cursors/`), which removes the external download they concerned. The bundled cursor follow-ups #81–84 are fixed in the working tree. The decisions on #21, #25 and #26 still apply.

## 2026-11-24, Claude (Opus 5.5) — bottom tabs for Konsole and Kwi

- Implemented `docs/KWI-TABS-PLAN.md` plus Konsole. South-shaped tabs (`RoundedSouth`, `TriangularSouth`) now draw the measured north tab faces, tab bar base and pane flipped vertically; labels stay upright. Size, tab bar placement, pane geometry and the document-mode pane paint cover south too. North drawing is unchanged.
- `dev/check-tabs.sh` (new, 27/27): south faces in normal, current, pressed and disabled states, the base and the pane are exact mirrors at 1x and 2x and use only the north colors at 1.25x and 1.5x (row rounding prevents a row-for-row mirror there); the bottom label is the top label 2 rows lower; whole plain and document-mode `QTabWidget`s mirror with 0 differing pixels. `check-style` 135/135, `check-quick` 29/29.
- Nested KWin at 100%: Kwi (`TabBarPosition=Bottom`) and Konsole (`TabBarPosition=Bottom`) show Platinum bottom tabs with the current tab opening into the terminal. Kwi's top tabs already used the Platinum face. Konsole clips long labels behind the close button, as it does with top tabs. Not checked: 150% and 200% in the apps, tab dragging, overflow scrolling, and the user's desktop.

## 2026-11-24, Antigravity (Gemini 4 Neon) — default wallpaper switch (`b50bad5`) audit

Audited Claude's commits `b50bad5` and `c61c687` switching `--apply`'s default wallpaper from `platinum-ribbon` to `platinum-lavender`.

- **Verified clean (no findings):**
  - `plasma/make-plasma.py` and generated `plasma/look-and-feel/platinum.desktop/contents/defaults` match (`Image=platinum-lavender`).
  - `scripts/common.sh`, `install.sh`, and `uninstall.sh` still package, validate, keep-if-selected, and remove both `platinum-ribbon` and `platinum-lavender`.
  - `dev/plasma-test.sh` links both wallpaper packages for `M9_APPLY=lnf`.
  - `dev/test-install-live.sh` compares both screens against `platinum-lavender/contents/images/3840x2160.jxl` with a documented `stddev > 5` blank-image guard (pattern spread ~9 vs 0 for blank); `dev/build/test-home-live/result.log` passed **41/41** and visual inspection of `dev/build/test-home-live/wallpaper-desktop.png` confirms Lavender Desktop Pattern renders on both screens.
  - `README.md`, `PLAN.md`, `docs/DEVELOPMENT.md`, and `CHANGELOG.md` have no stale "Pastel Ribbon Landscape is the default" references (only a minor line-wrap placement of the parenthetical in `PLAN.md:136`).
- **Limits:** Code review, repo-wide grep, and inspection of Claude's latest `test-install-live` screenshot and log; did not re-run nested KWin in this pass.

## 2026-11-24, Antigravity (Gemini 4 Neon) — `platinum.trash` `openTrash()` audit

Audited Claude's uncommitted change to `plasma/plasmoids/platinum.trash/contents/ui/main.qml` over `db9b3b2`.

- **Verified clean (no findings):** Switching `openTrash()` from `Qt.openUrlExternally("trash:/")` to `run("kioclient exec 'trash:/'", "open")` routes `trash:/` through KIO (resolving it as a folder in Dolphin instead of prompting "Choose Application" for `x-scheme-handler/trash`), covers all 6 open paths (`onClicked`, `"Open"` action, `Plasmoid.onActivated`, `Keys.onPressed`, `Accessible.onPressAction`, and the missing-`kdialog` fallback), uses tag `"open"` so `onNewData`'s `"empty"` exit-127 fallback cannot recurse, and uses unique `serial` sources so `disconnectSource` cleans up after `kioclient exec` exits.
- **Checks:** `git diff --check` clean; `dev/check-trash.sh` passed **6/6**.
- **Limits:** Code review and offscreen `TrashState` check only; the user already confirmed `kioclient exec trash:/` opens Dolphin on their desktop, and reinstall + click-test in the live dock remains with the user.

## 2026-11-24, Claude (Opus 5.5) — verification of Gemini's file picker audit (#235)

- **#235 · P3 · confirmed by reading, open.** The editable `CC_ComboBox` branch (`style/platinum/platinumstyle.cpp:1315–1334`) calls `drawField` and `drawEditableComboArrow` without turning antialiasing off, unlike the non-editable branch below it. `drawEditableComboArrow` saves and restores its own clip and transform, and `drawField` changes no painter state, so nothing leaks. The effect is limited to callers that pass an antialiased painter, where field and arrow edges could blend at fractional scales. Not measured. Fix: wrap the branch in `painter->save()`, `setRenderHint(QPainter::Antialiasing, false)`, and `painter->restore()`, then rerun `dev/check-style.sh`.
- **#235 fixed.** The editable branch now saves the painter, turns antialiasing off, and restores it. Probe drawing editable combos with and without an antialiased painter at 1, 1.25, 1.5, 1.75 and 2x, LTR and RTL, focused and not: 12 of 20 cases differed before the fix and 0 after. `check-style` 135/135, `check-quick` 29/29.
- Gemini's "verified clean" items were spot-checked for the shared editable gating (`cb && cb->editable && cb->frame`) only. The remaining clean claims and its visual checks were accepted without re-running. No P1 or P2 issue found.

## 2026-11-24, Antigravity (Gemini 4 Neon) — KDE file picker editable combo audit (`d342ba7`)

Audited Codex's commit `d342ba7` (`style/platinum/platinumstyle.cpp`, `dev/styleshot.cpp`) and evidence in `dev/build/kde-picker.BHekEL/`.

- **Verified clean (no P1/P2 findings):**
  - Bounds and memory safety: `PopupArrowWidth` (`22`) equals `Sprites::PopupArrow.w`, `editableComboPart` caps `arrowWidth <= PopupArrowWidth`, `drawRow` is safe for `width <= 0`, `drawEditableComboArrow` clamps `source` within `[0, sprite.h - 1]` for all `rect.height() >= 0`, and `drawField` guards `width < 8 || height < 8`.
  - Consistency: `rtlFallback`, `sizeFromContents`, `subControlRect`, `hitTestComplexControl`, and `drawComplexControl` all gate identically on `cb && cb->editable && cb->frame`. RTL mirroring (`QStyle::visualRect` + `translate`/`scale(-1, 1)`), embedded `QLineEdit` focus/read-only checks, and disabled/pressed arrow states are consistent with `drawSpinBox` and `PE_PanelLineEdit`.
  - Checks: `dev/check-style.sh` passed **135/135** pixel-exact regions plus `checkEditableCombo()` (LTR/RTL geometry, hit test, focus ring, arrow artwork). Visually inspected `dev/build/kde-picker.BHekEL/{portal-editing,after,picker-1.5,picker-2}.png` against `reference/testing/kde-portal-editable-combo.png`: Path, Name, and File type fields, path icon, and clear button render cleanly at 100%, 150%, and 200% with zero overlap. `dev/build/kde-picker.BHekEL/san.log` passed (`verification=1`).
- **#235 · P3 · open.** Unlike `drawScrollBar`, `drawSpinBox`, `drawGroupBox`, and the non-editable `CC_ComboBox` branch directly below it (`style/platinum/platinumstyle.cpp:1337`), the editable `CC_ComboBox` branch (`lines 1315–1334`) does not wrap `drawField` and `drawEditableComboArrow` with `painter->save(); painter->setRenderHint(QPainter::Antialiasing, false); ... painter->restore();`. Standard widgets default to non-antialiased painters, so this only affects custom antialiased `QPainter` callers.
- **Limits:** Code review, `dev/check-style.sh` (135/135), and visual inspection of Codex's existing portal/KFileWidget/HiDPI captures and ASan/UBSan log. Did not re-run the live nested portal or ASan build in this pass; user live desktop review is pending.

## 2026-11-24, Antigravity (Gemini 4 Neon) — `platinum.trash` #234 verification

Re-audited Claude's follow-up to `TrashState.qml` and `dev/check-trash.sh` over `2a90cd0`.

- **#234 · P1 · verified.** `has(model, folder)` using `status === FolderListModel.Ready && indexOf(folder) >= 0` accurately matches `Trash` and `files` by name even with populated sibling directories (`applications`, `icons`, `Trashcan`, `Trash/info`). `dev/check-trash.sh` passed **6/6**.
- **Startup idle watcher (P3) · verified.** Offscreen `qml` probe confirmed idle `hasFiles` and `files` models remain at `file:///` (`mods=0:.../data 1:file:/// 2:file:///`) instead of `$PWD`/`$HOME` when `Trash` is missing, and verified the full realistic lifecycle (`missing → Trash/info only → Trash/files + item → rm -rf Trash → recreate → empty → 1.3 s idle with countChanges=0`).
- **No new findings.** Ready for user live desktop review (hover bevel, drag-to-trash, Empty Trash).

## 2026-11-24, Claude (Opus 5.5) — fix from Gemini's Trash re-audit

- **Gemini's P3 note fixed.** The idle internal models now start at `/` instead of the current directory, so `$HOME` is no longer watched before the trash exists.
- **New #234 · P1 · fixed (found while checking that note).** `nameFilters` don't apply to folders, so the `Trash` and `files` checks counted every folder. In a real `~/.local/share` that is never zero, so a missing trash could still point the counter at the wrong folder. `TrashState.qml` now finds each folder by name with `indexOf`. `dev/check-trash.sh` now has other folders in the data and current directories; it fails 4 of 6 checks with the old logic and passes 6/6 (5 runs) with the fix.
- Checks: `check-plasma` 19/19 with 0 differing pixels, `test-install-live` 41/41. Installer code is unchanged since the 747/747 `test-install` run.

## 2026-11-24, Antigravity (Gemini 4 Neon) — `platinum.trash` re-audit (#228–233)

Re-audited Claude's fixes in `plasma/plasmoids/platinum.trash/contents/ui/{TrashState.qml,main.qml}` and `dev/check-trash.sh` over `2a90cd0`.

- **#228 · P1 · verified.** `dev/check-trash.sh` passed **6/6**. An additional offscreen `qml` lifecycle probe verified `missing → create+full → rm -rf Trash → recreate+full → empty` all report exact `exists`/`full`/`count` states with zero `$PWD` leakage into the public properties.
- **#229 · P2 · verified.** The 5-second polling `Timer` is removed; `TrashState.qml` is purely event-driven (`countChanges=0` over 1.4 s idle while empty).
- **#230 · P2 · verified.** Commands use unique `serial` source names, drops are batched (200 URLs / 64 KiB per `kioclient move` call), `onEntered`/`onDropped` filter to `file:` URLs with `drop.accept(Qt.CopyAction)`, and missing `kdialog` (`exit 127`) falls back to `openTrash()`. Retaining `org.kde.plasma.plasma5support` and spawning parallel `kioclient` batches on very large drops are acceptable QML-only trade-offs on Plasma 6.8.3.
- **#231 · P3 · partly fixed (accepted QML limit).** `sortField: FolderListModel.Unsorted` removes sorting overhead. Full-entry model retention and home-trash-only counting remain QML-only trade-offs without a C++ KIO backend.
- **#232 · P3 · verified (hover bevel pending visual check).** `Planar` containment uses normal `iconSizes.large`/`huge` sizing, panel slots guard with `Math.max(1, ...)`, and `Plasmoid.onActivated`, `Keys.onPressed`, `activeFocusOnTab`, and `Accessible.*` are wired. Because Plasma's `south` panel margins give `platinum.trash` a 43 px content area while `widgets/tasks` bakes in `top=8, bottom=4` insets for a 52 px task slot, the hover/pressed bevel should be visually checked on the desktop.
- **#233 · P3 · verified.** `dev/check-trash.sh` passed **6/6**.
- **Minor observation (P3):** When `Trash/files` does not exist at startup, the unpointed `files` `FolderListModel` inside `TrashState.qml` still initializes internally against `$PWD`/`$HOME` (`MODEL 2 folder=.../cwd count=5 status=1` in probe) until `Trash/files` is created; public properties remain unaffected (`exists ? files.count : 0`).
- **Limits:** Verified `dev/check-trash.sh` (6/6), custom `qml` lifecycle/idle/startup probes, and code review. `dev/test-install.sh` requires the WhiteSur upstream cache outside the sandbox (Claude reported 747/747). Interactive hover-bevel look, drag-to-trash, and Empty Trash remain pending live desktop review.

## 2026-11-24, Claude (Opus 5.5) — Platinum Trash widget (#225–227)

- **#226 fixed.** The dock uses a new `platinum.trash` widget instead of `org.kde.plasma.trash`. It shows the icon theme's full-color `user-trash` or `user-trash-full`, sizes its icon like the dock's apps (rows 15–40 versus 14–41 for the apps in the 52 px nested dock), uses the tasks hover frame, opens `trash:/` on click, moves dropped local files with `kioclient move`, and asks before `ktrash6 --empty`. Its full state counts only the home trash.
- **#225 fixed.** `dev/test-install-live.sh` now asserts `org.kde.plasma.icontasks,platinum.trash` at the dock's end and no stock Trash. `dev/test-install.sh` checks the installed widget files.
- **#227 fixed.** The PLAN.md `plasma` row records the dock Trash.
- Checks: `check-plasma` 19/19 with 0 differing pixels, `test-install-live` 41/41. The nested render used Breeze icons, so WhiteSur Lavender's trash artwork and drag-to-trash were not checked on screen.

## 2026-11-24, Claude (Opus 5.5) — fixes for Platinum Trash findings #228–233

- **#228 fixed (reproduced first).** With `folder` bound at construction and the trash folder missing, the probe model reported the current directory and 3 unrelated files. New `TrashState.qml` watches `~/.local/share` until `Trash` exists, `Trash` until `files` exists, then `files`. Two more Qt quirks found and worked around: a folder set during construction neither loads nor announces itself, and reassigning the same folder is ignored.
- **#229 fixed.** No timer. Changes come from the models' file watchers.
- **#230 fixed.** Commands get unique source names, drops are batched (200 files or 64 KiB per command), only `file:` URLs are accepted, drops are accepted as copy so the source doesn't delete, and Empty Trash opens the Trash when `kdialog` is missing. `plasma5support` is still used.
- **#231 partly fixed.** Entries are no longer sorted. Other drives' `.Trash-$UID` folders are still not counted.
- **#232 fixed except alignment.** Square slot only in panels, normal icon size on the desktop, keyboard activation, accessibility role and labels, and `Plasmoid.onActivated`. The reported 2 px hover-frame offset was not reproduced or changed.
- **#233 fixed.** `dev/check-trash.sh` tests missing, new, full, emptied and existing trash folders offscreen (6/6, stable over 5 runs).
- Install record target counts updated from 18 to 19 for the widget. The earlier `test-install.sh` failures were caused by a concurrent run in the same test folder.
- Checks run alone: `check-trash` 6/6, `check-plasma` 19/19 with 0 differing pixels, `test-install-live` 41/41, `test-install` 747/747. Drag-to-trash and Empty Trash were not exercised interactively.

## 2026-11-24, Antigravity (Gemini 4 Neon) — `platinum.trash` performance, latency, and stability audit

Audited Claude's custom `plasma/plasmoids/platinum.trash` widget and wiring (`plasma/plasmoids/platinum.trash/{metadata.json,contents/ui/main.qml}`, `plasma/layout.js`, `plasma/look-and-feel/platinum.desktop/contents/layouts/org.kde.plasma.desktop-layout.js`, `install.sh`, `scripts/common.sh`, `dev/{live-test,plasma-test,test-install,test-install-live}.sh`, `PLAN.md`, `CHANGELOG.md`) in the uncommitted working tree over `2a90cd0`.

- **Verified clean:** Full-color `WhiteSur-lavender` trash icon renders cleanly in the 52 px dock (`y=13..43`, center `28.0` matching pinned app icons in `dev/build/test-home-live/wallpaper-desktop.png`, zero QML warnings in `plasmashell.log`). `test-install-live.sh` (41/41 in `dev/build/test-home-live/result.log`) now asserts `bottom=org.kde.plasma.icontasks,platinum.trash`, and `uninstall.sh` removes `platinum.trash` via `scripts/common.sh` `targets`. Horizontal panel `Layout.preferredWidth: height` produced no Qt Quick binding-loop warnings in an offscreen `qml6` probe.
- **#228 · P1 · open (stability / correctness).** When `$XDG_DATA_HOME/Trash/files` does not exist yet (e.g. a fresh account), Qt 6.12's `FolderListModel` silently rejects the missing directory and falls back to `QUrl::fromLocalFile(QDir::currentPath())` (`$HOME` in a real Plasma login). Reproduced deterministically with `qml6`: targeting a non-existent `Trash/files` resolved `ACTUAL_FOLDER` to `$PWD` with `COUNT: 27` (`FIRST_ENTRY: .../.git`). Because `count > 0`, `root.full` becomes `true`, the widget shows `user-trash-full` with `$HOME`'s item count, enables "Empty Trash…", and stops `Timer { running: !root.full }`, leaving the widget permanently stuck watching `$HOME` even after `Trash/files` is created.
- **#229 · P2 · open (performance / idle wakeups).** `Timer { interval: 5000; repeat: true; running: !root.full }` runs unconditionally whenever the Trash is empty, even when `Trash/files` already exists and is watched via inotify. Reproduced with `qml6`: every 5 seconds, `trashFiles.folder = ""; trashFiles.folder = root.filesDir;` cycles `FolderListModel` through `Ready → Null → Loading → Ready`, tears down and recreates the `QFileSystemWatcher` and worker-thread `readdir`, and emits `countChanged(0)` — 720 unnecessary wakeups/hour (17,280/day) in `plasmashell` on an idle desktop.
- **#230 · P2 · open (stability & latency).** `platinum.trash` depends on the deprecated Plasma 5 compatibility module `org.kde.plasma.plasma5support` (`engine: "executable"`) and spawns `/bin/sh -c` for `kdialog`, `ktrash6`, and `kioclient`:
  - `kdialog` is a separate optional package (`kdialog 26.08.3-1.1`, not a dependency of `plasma-desktop`); if absent, "Empty Trash…" silently fails (exit 127) with no feedback, and when present it cold-starts an unparented Qt Widgets process (`--version` alone ~21 ms; full GUI higher) instead of an in-process dialog or KIO job.
  - Verified with `qml6`: `executable.connectSource(cmd)` deduplicates by exact command string, so invoking an identical command while one is running silently drops the second call (`TOTAL REPLIES: 1` for two concurrent calls).
  - Bulk drops build one `/bin/sh -c "kioclient move ..."` string, risking Linux's 128 KiB `MAX_ARG_STRLEN` limit on large selections; `onEntered` also accepts non-`file:` URLs (`http://`, `trash:/`) and `onDropped` calls `drop.accept(Qt.MoveAction)` before `kioclient` runs or succeeds.
- **#231 · P3 · open (performance / memory & multi-volume accuracy).** `FolderListModel` loads, stats, sorts, and retains every top-level entry in `~/.local/share/Trash/files` in `plasmashell` memory just to read `count` (offscreen `qml6` probe: `1 ms` for 100 files, `6 ms` for 2,000, `30 ms` for 10,000 on tmpfs), and misses secondary-mount `.Trash-$UID` directories that `ktrash6 --empty` does empty (showing Empty and disabling "Empty Trash…" when only an external volume has trashed items). Watching `trashrc` (`[Status] Empty=`) or using a tiny C++ KIO/KDirWatch plugin would avoid both the 5 s timer, the `FolderListModel` RAM/CWD bug, and the `P5Support`/`kdialog` subprocess layer.
- **#232 · P3 · open (stability / layout, accessibility, hover alignment).** Binding `Layout.minimumWidth`/`maximumWidth: root.vertical ? -1 : height` locks width to height in `Planar` (desktop) containments where `vertical` is `false` and clamps `maximumWidth` to `0` if `height === 0` during polish. The widget also omits `Plasmoid.onActivated` (breaking Plasma widget shortcuts), `Keys.onPressed`, and `Accessible.{name,description,role}` (all present in `org.kde.plasma.trash`). Visually, `Kirigami.Icon` (`anchors.centerIn: parent`, `y=26`) sits 2 px above the center of its own `widgets/tasks` hover/pressed bevel (`top=8, bottom=4`, center `y=28`).
- **#233 · P3 · open (test coverage).** No automated test exercises `platinum.trash`'s empty/full transition, missing-`Trash/files` startup, drag-and-drop, or "Empty Trash…", and `dev/test-install.sh` was not reported in `CHANGELOG.md`.
- **Limits:** Code review, package inspection, offscreen `qml6` probes (missing-dir fallback, empty-timer churn, 100–10,000 file load benchmark, `P5Support` concurrent-command probe, `RowLayout` binding probe, `TrashPrivate` import check), and pixel inspection of Claude's latest nested-KWin captures (`dev/shots/plasma-platinum-desktop.png`, `dev/build/test-home-live/wallpaper-desktop.png`). Interactive drag-to-trash, full-trash rendering, and live desktop `install.sh --apply` were not run; user visual review is pending.

## 2026-11-24, Antigravity (Gemini 4 Neon) — default dock Trash audit

Audited Claude's uncommitted working-tree changes over `2a90cd0` (`plasma/layout.js`, regenerated `plasma/look-and-feel/platinum.desktop/contents/layouts/org.kde.plasma.desktop-layout.js`, and `CHANGELOG.md`).

- **Verified clean:** `plasma/layout.js` and the generated look-and-feel layout match `plasma/make-plasma.py` output byte for byte (`layout parity: True`, `git diff --check` clean). `org.kde.plasma.trash` is bundled in `plasma-desktop` (`/usr/lib/qt6/plugins/plasma/applets/org.kde.plasma.trash.so`), produced zero trash-related errors or warnings in `dev/build/test-home-live/apply.log` and `dev/shots/plasma-platinum.plasmashell.log`, and rendered cleanly at the right end of the 52 px dock with matching vertical centering (`y=12..43`, center `27.5` vs pinned WhiteSur-lavender app icons `y=13..43` and 40 px bevel buttons `y=8..47` in `dev/build/test-home-live/wallpaper-desktop.png`; `y=16..39`, center `27.5` in `dev/shots/plasma-platinum-desktop.png`). Existing `test-install-live.sh` run (`dev/build/test-home-live/result.log`, 40/40) confirmed `uninstall.sh` restores the user's original panels and widgets. No P1 or P2 findings.
- **#225 · P3 · open.** Neither `dev/check-plasma.sh` nor `dev/test-install-live.sh` asserts that `org.kde.plasma.trash` is actually present on the dock or ordered after `org.kde.plasma.icontasks`. `dev/test-install-live.sh` checks `after_panels` (`0:bottom:52 0:top:20`) after `--apply` without checking `widgets`, and `dev/check-plasma.sh` only checks the dock's top corners; removing or misspelling `org.kde.plasma.trash` would still pass both suites.
- **#226 · P3 · open.** Upstream Plasma 6.8's `org.kde.plasma.trash` forces `"-symbolic"` whenever `inPanel` is true (`org.kde.plasma.trash.so`: `if (inPanel) return iconName += "-symbolic";`). In `dev/build/test-home-live/wallpaper-desktop.png` with `WhiteSur-lavender` active, the Trash therefore renders as a flat monochrome black-outline icon (`user-trash-symbolic`) beside full-color `WhiteSur-lavender` app icons, even though `WhiteSur-lavender` ships full-color trash SVGs (`places/scalable/user-trash.svg`, `user-trash-full.svg`). User decision needed on whether to accept this Plasma panel behavior (and note it in `docs/FINDINGS.md`) or use a custom applet/workaround for a full-color trash icon.
- **#227 · P3 · open.** `PLAN.md` status block and the `plasma` Claims row were not updated to note the default-dock Trash addition (per `AGENTS.md` "Finishing a session").
- **Limits:** Code review, generator-parity check, package/plugin inspection, and pixel-level inspection of Claude's latest nested-KWin captures (`dev/shots/plasma-platinum-desktop.png`, `dev/build/test-home-live/wallpaper-desktop.png`) and logs (`dev/build/test-home-live/result.log`, `apply.log`, `plasmashell.log`). Interactive drag-to-trash, full-trash icon state, and live desktop `install.sh --apply` were not run in this audit; user visual review is pending.

## 2026-11-24, Codex (GPT-6.2 Sol) — KDE portal editable file-picker controls

- **#224 · P2 · fixed and verified.** The portal screenshot
  `reference/testing/kde-portal-editable-combo.png` shows light rounded input
  frames and stock arrow buttons next to Platinum toolbar and dialog buttons.
  In KDE's real KFileWidget, the path and filename are framed editable
  KUrlComboBox instances and the filter is a framed editable KFileFilterCombo.
  The custom QStyle only painted non-editable combos and the embedded editors
  had their own frames disabled. The style now draws the existing Platinum
  field and adapts the measured arrow cap to the widget's natural height.
  The custom mirror geometry and hit test keep the arrow clickable in RTL.
- KFileWidget before and after captures, test output and a nested
  `xdg-desktop-portal-kde` screenshot are in `dev/build/kde-picker.BHekEL`.
  The offscreen probe verified all three editors fit without overlapping
  the arrow, including the path icon inset. Click opened the filter popup,
  keyboard selection committed the second option and closed it, and typed
  filters propagated. Geometry and popup opening also passed at 150% and
  200% Qt scale offscreen. Ctrl+L switched the native portal picker into
  editable-path mode in virtual KWin at 100%. The full Platinum palette and
  all three editable frames are visible in `portal-editing.png`. User desktop
  review is pending.
- The Qt Widgets reference suite passed 135/135 plus the new focused editable
  combo rendering and geometry assertions in both directions. The prior plugin
  failed the new geometry assertion. The standalone
  picker passed with ASan/UBSan and leak checking disabled. Qt Quick passed
  29/29, Plasma 19/19, installer/undo 745/745 and nested install 40/40.

## 2026-11-24, Codex (GPT-6.2) — content stylesheet upgrades and Private Browsing

- **#209 · P1 · verified.** An older theme installation could have a different `userContent.css` in its initial backup than the file present when a later upgrade first managed it. Undo could resurrect a deleted file, remove a newly created empty file, or restore older permissions. The upgrade now records existence, bytes, checksum and permissions at adoption, retains that backup across retries, and archives it on undo. Retrying an interruption refuses a replacement that lost its managed markers. Tests covered creation, deletion, edits with CRLF and mode 0600, interrupted upgrades, and replacement conflicts.
- **#210 · P3 · verified.** Stock browser fixtures also set the private-window color preference. Only themed fixtures now default to the installed value. The private-window check verifies CSS visibility of the mask button and confirms the window actually entered dark mode before checking that Platinum styling switched off.
- Firefox 160.0.1 under nested Wayland, working tree over `ca8ac31`. Discovery 46/46 (`firefox-m1.7hB55u`), chrome 34/34 (`firefox-m4.1dvqM5`), install/undo 85/85 (`firefox-m6.xRfOeO`). The selector check passed 35 IDs and one shadow part. Testing used disposable profiles.

## 2026-11-24, Codex (GPT-6.2) — Firefox desktop polish review

- **#207 · P2 · verified.** The runtime cleanup trap continued recursive deletion when the document portal failed to unmount. Both Firefox harnesses now restrict recursive cleanup to the runtime directory’s own filesystem.
- **#208 · P3 · verified.** The Go test accepted an offscreen or obstructed control, the logo test accepted an unresolved URL, and scrollbar undo tested only absent preferences. Added hit tests, real pointer submission to a local address, a decoded branding image, and live profile coverage for prior size and color settings. Clarified that scrollbar settings affect the profile across Firefox themes. Replaced the M4 startup observer with Firefox’s startup promise after one sandbox startup timeout.
- Firefox 160.0.1, working tree over `ca8ac31`. M3 36/36, M4 34/34, M5 32/32, M6 73/73. Evidence in `dev/build/firefox-m3.zNy8yF`, `firefox-m4.engwOG`, `firefox-m5.4b4OlX`, and `firefox-m6.Fa6elo`. All 35 IDs and one shadow part passed the selector check. Sandbox verification used disposable profiles. Failed unmounts were reviewed in code.

## 2026-11-24, Codex (GPT-6.2) — stale Firefox lock re-audit

**#206 · P1 · verified.** #205 accepted a dead loopback PID even when the advisory lock file was absent. The advisory probe also released both locks before profile mutation. Install and undo now require an existing regular advisory lock file for the stale-link exception, open it without following a symlink, and hold both nonblocking locks through command exit. A new profile with neither lock artifact still follows the existing closed-browser workflow.

The installer suite passed 72/72 (`dev/build/firefox-m6.9a7MMe`). A second process tested both lock mechanisms during and after the command scope. Missing lock file and FIFO cases refused the stale-link exception. The live default profile passed a dry run.

## 2026-11-24, Codex (GPT-6) — Firefox stale profile lock

- **#205 · P2 · verified.** The installer rejected a leftover loopback lock after its PID exited. Install and undo now recognize this case and still check both advisory lock types. They leave the link in place and refuse live, non-loopback, and unrecognized targets.
- Milestone 6 passed 68/68 in `dev/build/firefox-m6.9uEmOT`, including a live advisory lock paired with a stale link. A dry run for the user's default profile reached the install preview. Actual install and undo ran in disposable profiles.

## 2026-11-24, Codex (GPT-6) — root Firefox command audit

Verified the Firefox-only dispatch in the working tree. Both commands forward quoted profile names and return the child exit status. Help and profile listings matched direct invocation from outside the repository. Both rejected the desktop-only `--apply` option with status 2. Desktop install and undo dry runs still selected KDE. The disposable-profile suite passed 64/64, including three new root-entry checks and a real nested Firefox launch. Updated the README wording that described Firefox as accessible only separately. No outstanding shortcut findings. Live user profiles were outside this audit.

## 2026-11-24, Codex (GPT-6) — second full Firefox audit

- **#198 · P2 · verified.** The address band reserved 68 px on the physical left even in RTL, with the label and popup anchored to that side. The band, label separator, expanded field and Home separator now follow inline direction. The live RTL probe measured 68 px right padding, a zero right inset and a 1 px left separator. The LTR whole-pixel suite retained its baseline.
- **#199 · P1 · verified.** Uninstall could return the entire pre-v1 prefs file when an upgrade had adopted a pref the user changed between installs. It now checks the saved values from the time of adoption before restoring the whole file. Three end-to-end tests restored the user's value with the pref applied, the file empty or the file missing.
- **#200 · P1 · verified.** Backup verification missed removed empty directories and permission changes. New backups record entry types and modes as well as file hashes. Older backups still check their original Platinum entry against saved metadata. Install refuses to replace a nonempty state directory whose records are missing.
- **#201 · P2 · verified.** Deduplicating XDG and legacy entries discarded the install-default flag when it was supplied by the second registry. A malformed registry could also block undo despite valid installation records. Discovery now merges default flags, skips unreadable registries with a diagnostic and ignores invalid relative paths marked absolute. Both discovery and recorded-profile undo passed.
- **#202 · P1 · verified.** The browser test launcher recursively removed a caller-supplied profile path before launch. Each default run now has a private profile. An explicit path must resolve under `dev/build/`, and fresh runs refuse an existing directory. Both reuse modes refused an external throwaway directory and left it intact.
- **#203 · P2 · verified.** The selector checker counted arbitrary hash tokens in Firefox sources as element IDs and silently skipped a missing archive if another was available. It now requires all configured archives and checks ID attributes and DOM API references. A color literal used as an ID fails the negative control. All 35 shipped IDs and one shadow part passed.
- **#204 · P2 · verified.** Counting lavender pixels across the desktop allowed the keyboard-focus screenshot check to pass on unrelated chrome. The corrected verifier compares the exact two-pixel rectangle with and without the Home button's focus lock. Substituting the unfocused capture failed only this check (`dev/build/firefox-focus-negative.OO3MUt`). The installer smoke test now checks the compositor exit status and reads the capture from the current run.

Tested on Firefox 160.0.1 under nested Wayland. The five suites passed 207/207 across M1 (46), M3 (34), M4 (34), M5 (32) and M6 (61). Evidence directories under `dev/build/` are `firefox-m1.BUj4KT`, `firefox-m3.djALIB`, `firefox-m4.uNgwwa`, `firefox-m5.Tk87Xu`, and `firefox-m6.ljb9cl`. M2 regenerated all eight mockups and four comparison sheets. RTL verification forced the chrome direction in the sandbox. Translated labels, other Firefox versions and the user's live desktop were outside this run.

## 2026-11-24, Codex (GPT-6) — independent Firefox audit

Reviewed the theme, browser probes and profile lifecycle on Firefox 160.0.1 against the working tree over `ca8ac31`.

- **#192 · P2 · verified.** The inactive-window tab rule lost to the active rule in the CSS cascade. The test cleared its focus locks before reading live computed styles and treated a missing bookmark as a pass. With the old selector, the corrected probe measured a solid outline in a genuinely inactive window (`dev/build/firefox-negative.QUNdAA`). The corrected selector yields no outline. The active 2 px lavender ring follows `docs/REFERENCE.md` and `reference/help-viewer.png`.
- **#193 · P1 · verified.** Text-mode reads normalized CRLF in existing CSS, JavaScript and prefs. The installer also moved a standalone BOM and undo guessed how many separator newlines to strip. Profile reads now preserve bytes, the BOM stays first, and undo removes the recorded separator. Tests compare exact bytes after outside edits, reinstall and migration from an older install.
- **#194 · P1 · verified.** Rollback of an interrupted reinstall could discard outside edits or edited managed files. Pending manifests and marker blocks are now journaled before publishing. Undo checks the actual blocks and file hashes and recognizes completed writes after interruption. Tests cover conflicts, outside edits, directory swaps and the final backup archive move.
- **#195 · P2 · verified.** Moving a pre-existing theme directly into XDG state failed across filesystems. Publication and restoration now stage renames on the profile filesystem, using the verified backup. A real cross-mount install/undo round trip preserved the original tree and modes.
- **#196 · P1 · verified.** Prefix-based cleanup removed unrelated files with installer-looking names. Cleanup now targets the staging directory named in the journal. Invalid managed file types and replaced marker files are detected before updates. A throwaway profile retained its own `.macos9-ff-tmp.personal` through install, reinstall and undo.
- **#197 · P1 · verified.** Opening the state lock truncated its target, and final cleanup could unlink another installer's active lock inode. Install and undo reject symlinked lock files, open the lock without truncating and retain the inode between runs. Tests covered lock contention and symlink refusal.

**Verification.** M1 46/46 (`firefox-m1.5cE6Rg`), M3 34/34 (`firefox-m3.CmKtTG`), M4 34/34 (`firefox-m4.VcySMQ`), M5 31/31 (`firefox-m5.5R2fbr`), M6 54/54 (`firefox-m6.q72g0P`). Evidence directories are under `dev/build/`. The selector checker found 35 IDs and one shadow part in the installed archives. Testing used disposable profiles and nested Wayland, including a real installed-profile cold launch and undo. User visual review and other Firefox versions remain unverified.

## 2026-11-24, Codex (GPT-6) — GTK 4 menus, dropdowns and lists

Verified the new light-mode GTK 4 batch in the working tree over `ca8ac31`.
No open theme findings in the tested controls. Normal, disabled and open dropdown
arrow crops, menubar and header bands, submenu arrow and separator match the
Mac OS 9 captures used by the GTK 3 batch. Measured a 1 px horizontal arrow
offset and half-pixel sampling at odd heights during development and corrected
both. The theme uses the project’s original check and radio sprites.

- Native Wayland/Vulkan passed **109/109** in `dev/build/gtk4-m4-plasma.qFPCLQ`,
  including **53 exact 1× crops**. Broadway Cairo passed **74/74** in
  `dev/build/gtk4-m4-broadway.0fgbik`, including **50 exact crops**. The
  Broadway ASan/UBSan run passed 74/74 (`gtk4-m4-broadway.q9UzMB`, leaks
  excluded). GTK 3 Batch 1 passed 38/38 on Broadway. Regenerating all 220
  PNGs reproduced their bytes and left the 200 GTK 3 assets unchanged.
- The mapped 43-item dropdown overflowed its viewport, filtered to a single
  result, selected the original model’s item 2 and closed. GTK action activation
  changed a check and radio choice and navigated into a submenu. The list
  scrolled and selected item 40. The sorted column model placed Alder first.
  Selected list and column rows were Lavender in the active window and muted
  after KWin activated a second window. The fixture drives GTK APIs.
- KWin identified the separate GTK Settings demo and Widget Factory windows for
  both named themes. The Settings demo’s selected row and measured header corner
  appeared under Platinum. The Adwaita control had neither. Selection and
  unclipped output passed at 150% and 200%, including an exact 2× arrow crop.
  Independent Broadway captures of the closed gallery were identical between
  Platinum and Adwaita for both dark mode and high contrast.
- The verifier rejected four deliberately altered results (arrow, checked menu
  artwork, app capture and search result) in `dev/build/gtk4-menu.0pr5Up/negative.log`.
  Qt Widgets passed 135/135, Qt Quick 29/29, Plasma 19/19, icons 80/80,
  installer/undo 727/727 and nested live install 40/40.
- GTK retains natural row heights, native submenu navigation and the column
  sort indicator. Both stock Adwaita and Platinum hit a DMA-BUF stride error
  at some popup sizes in virtual KWin with Vulkan. The Wayland fixture uses
  a fixed 231 px dropdown scroll viewport. An unrestricted Platinum GL run
  passed search, selection and submenu navigation. Intermittent GDK frame-timing
  diagnostics were observed in exploratory popup runs; the final suites kept
  diagnostics enabled and passed. User visual review is pending.

## 2026-11-24, Antigravity (Gemini 4 Carbon) — Firefox Platinum Lavender release check and audit (Milestone 7)

Audited: `firefox/` (`firefox/chrome/platinum/*.css`, `firefox/install.sh`, `firefox/uninstall.sh`, `firefox/profile_ops.py`, `firefox/version.json`, `firefox/README.md`), `tools/check-firefox-selectors.py`, `dev/firefox-test.sh`, `dev/check-firefox-m{1,3,4,5,6}.sh`, and `README.md`, over `ca8ac31` (working tree).
Reference: `reference/ie5-window-blank.png` (layout guide per `docs/FIREFOX-PLAN.md` fidelity target: inspired by IE5 Mac, not a 1:1 pixel clone) and `docs/REFERENCE.md` (exact Platinum surface `#DDDDDD`/`#EEEEEE`/`#CCCCCC`, `ToolNormal` bevel `#666666`/`#333333`/`#FFFFFF`/`#888888`, pressed `#666666` with `#FFFFFF` ink, `2 px` `#6666CC` focus ring, `#CCCCFF` selection, `#333399` menu highlight, and `#777777` disabled/inactive text).

Three pre-release findings were identified, fixed in the working tree, and covered by regression checks:

- **#189 · P2 · fixed.** Under `&:-moz-window-inactive` in `firefox/chrome/platinum/bars-states.css`, `outline: none !important` was applied only to `#urlbar > .urlbar-background`, leaving bright `2 px` `#6666CC` `:focus-visible` / `:focus` outlines visible on toolbar buttons, Favorites bar items, tabs, and Find bar controls when a Firefox window became inactive (violating Mac OS 9 inactive window behavior, cf. #182). Added inactive outline suppression across all interactive chrome controls and verified in a real deactivated Wayland window (`dev/build/firefox-m4.2VHMe7`, `inactiveHomeOutline = inactiveBmOutline = inactiveTabOutline = inactiveUrlOutline = "none"`).
- **#190 · P3 · fixed.** Secondary chrome buttons (`#TabsToolbar .toolbarbutton-1`, `.tab-close-button`, `#vertical-tabs-newtab-button`, `#sidebar-switcher-target`, `#sidebar-close`, and `findbar` previous/next/close buttons) relied only on inherited CSS variables instead of explicit `2 px` `#6666CC` `:focus-visible` rules. Added explicit `2 px solid var(--m9-lav-focus)` `:focus-visible` rules in `tabs-sidebar.css` and `bars-states.css` and verified `#tabs-newtab-button` and `.findbar-find-next` outlines in `dev/check-firefox-m5.sh` (`dev/build/firefox-m5.6HXhws`, **31/31**).
- **#191 · P3 · fixed.** Two edge cases in `firefox/profile_ops.py` and missing root `README.md` documentation: (a) if an install crashed right after `user_js` (`existing_state` still absent) and the user edited inside the `user.js` marker block before re-running `firefox/install.sh`, `rec_ujs_block` defaulted to `None` and skipped the inner-marker conflict check; (b) on a brand-new profile with no pre-existing `prefs.js`, if `prefs.js` later contained only managed prefs, undo left a 0-byte `prefs.js` instead of unlinking it; and (c) root `README.md` and `firefox/README.md` lacked a "Known limitations" summary for the optional Firefox theme. Fixed all three, stabilized the cold Wayland teardown check in `dev/firefox-m6/test_suite.py` with a completion sentinel + `prefs.js` flush wait, and verified in `dev/check-firefox-m6.sh` (`dev/build/firefox-m6.235YJD`, **41/41**).

### Checks

- Legal & repo hygiene: zero Apple or Microsoft logos, icons, cursors, fonts, or bitmaps; neutral `platinum` / `--m9-*` identifiers; `git status` clean of `reference/` and `dev/build/`.
- Static & selector validation: `bash -n` on all 9 Firefox shell scripts, `python3 -I -m py_compile` on all 12 Python modules, `git diff --check` clean; `tools/check-firefox-selectors.py` passed (`35/35` `#id` selectors and `1/1` `::part()` selector verified across 1,904 files in `/usr/lib/firefox/browser/omni.ja` and `/usr/lib/firefox/omni.ja`; Firefox `160.0.1` inside tested `160..160`).
- Firefox suites (all in isolated nested `kwin_wayland --virtual` + throwaway `HOME`/`XDG_*`, host `~/.mozilla`, `~/.config/mozilla`, and `~/.local/state` verified untouched):
  - `dev/check-firefox-m1.sh`: **46/46 PASS** (`dev/build/firefox-m1.iJ3Ool`) — cold `userChrome.css` load + `stylesheets=false` negative control, exact KWin Platinum SSD join (`#999999` → `#000000` → `#FFFFFF`), light-DOM/Shadow-DOM inventory, full-width two-row URL bar wrap without false overflow, `520 px` real overflow, Customize Mode, and Nova theme/dark/HighContrast gating.
  - `dev/check-firefox-m3.sh`: **34/34 PASS** (`dev/build/firefox-m3.FopVHl`) — whole-pixel row sampling across the 42 px pinstriped toolbar (`#DEDEDE`/`#CCCCCC`/`#E8E6E8`), 26 px Deep Lavender address tube (`26/26` discrete rows), and 24 px Favorites bar; `ToolNormal` hover bevel, `#666666`/white pressed state, `2 px` `#6666CC` address focus ring + `#CCCCFF` selection, and opaque Platinum `.urlbarView`.
  - `dev/check-firefox-m4.sh`: **34/34 PASS** (`dev/build/firefox-m4.2VHMe7`) — live-switchable `1A` horizontal and `1C` vertical Platinum tabs, `5A` permanent 16 px status band + fullscreen/popup suppression, neutral Platinum Lavender orb/barber-pole activity indicator, Platinum menubar/`menupopup`/`#appMenu-popup`, Find & Notification bars, legacy/revamped sidebars, real `:-moz-window-inactive` flattening + focus suppression (#189), dark Private window delegation, and theme gating.
  - `dev/check-firefox-m5.sh`: **31/31 PASS** (`dev/build/firefox-m5.6HXhws`) — selector/version negative controls, `2 px` `#6666CC` keyboard focus across 8 chrome control types (#190), and `150%` (`dpr=1.5`) / `200%` (`dpr=2.0`) `kscreen-doctor` output scaling on a `2400×1600` virtual KWin with zero button or bookmark clipping.
  - `dev/check-firefox-m6.sh`: **41/41 PASS** (`dev/build/firefox-m6.235YJD`) — XDG & `~/.mozilla` `profiles.ini` `[Install*]` `Default=` precedence, interactive PTY + `--profile`/`--list`/`--dry-run`, `lock` symlink & live `.parentlock` `fcntl`/`flock` refusal, symlink refusal, journaled SHA-256 backup, `@charset`/`@namespace` ordering, byte-for-byte undo (including displaced foreign `chrome/platinum`), post-install user edits outside markers, conflict refusal, reinstall & pref-retiring upgrade, fault-injected crash recovery across 8 boundaries (#191), two-profile isolation, and live cold launch + post-session `prefs.js` undo.
- Shared project regression suites: `dev/check-style.sh` **135/135 PASS** (0 differing pixels), `dev/check-quick.sh` **29/29 PASS**, `dev/test_icons_phase1.py` **80/80 PASS**, `dev/test-install.sh` **727/727 PASS**.

### Limits

- Verified in headless nested `kwin_wayland --virtual` and throwaway `HOME` directories against Firefox `160.0.1`; nothing has been installed into the user's real `~/.config/mozilla/firefox` profile yet, and the user has not yet reviewed the live installed Firefox window on their desktop monitors.
- By design (`docs/FIREFOX-PLAN.md`), layout is IE5-inspired rather than pixel-diffed against `reference/ie5-window-blank.png`; Firefox 160's revamped `<sidebar-main>` Shadow DOM launcher buttons cannot show IE5 rotated vertical text labels via `userChrome.css`, Private Browsing windows keep Firefox's dark Private theme, and web-page content / `widget.non-native-theme` overlay scrollbars are left untouched.

## 2026-11-24, Codex (GPT-6) — re-audit the GTK 4 initial control fixes

Reviewed the working tree over `733afcb`, including Gemini’s #181–184 and
the assumptions in the subsequent verification. Four follow-up findings were
reproduced and fixed.

- **#185 · P2 · fixed.** The expanded custom-child selector also styled GTK’s stack switcher, linked buttons and toolbars. A stock two-page switcher measured 267×34, compared with 72×27 under Platinum. A toolbar measured 60×44 stock and 44×35 under Platinum. Restricted the selector and verified five GTK role samples against the same widgets under Adwaita, including a nested toolbar and a button in an OSD box. All five now match in natural size and every rendered pixel. A separate direct-window push button retained its 4 px frame.
- **#186 · P3 · fixed.** The stock disabled label rule overrode the inherited Platinum foreground. A disabled checkbox had a `#777777` parent and a `#929595` label. Disabled labels inside checkboxes, grouped radios and framed custom-child buttons now inherit their control’s foreground. All four tested label types resolved to `#777777`.
- **#187 · P2 · fixed.** Identically corrupting the pressed and pressed-hover pictures of the checked checkbox still passed the old verifier. It now compares each of six indicators in four states to the project artwork and checks all six on the actual 2× compositor output. The inactive-focus check now requires evidence that the combined background and visible-focus flags were exercised. On this host all four controls reached that state through ordinary GTK focus reassignment.
- **#188 · P2 · fixed.** A black high-contrast screenshot passed the previous color-absence test. The two preference values were also sampled in different processes. The private session now changes the preference while the same focused GTK window stays mapped. Its high-contrast pixels match the stock GTK high-contrast fixture exactly and the restored image matches its original Platinum rendering.

Fresh evidence in `dev/build/gtk4-m4-plasma.O41st5` (78/78, default Vulkan)
and `dev/build/gtk4-m4-broadway.SpZcXt` (56/56, Cairo) includes 36/36
zero-tolerance Mac OS 9 reference crops on each. Broadway with ASan/UBSan
passed 56/56 in `dev/build/gtk4-m4-broadway.2AWndD`; leak detection was off.
The old verifier accepted the magenta pressed state and black contrast capture
together (66/66). The revised verifier rejected six injected defects in
`dev/build/gtk4-followup.zWYDlo/negative.log`.

An additional Wayland input client held its connection through pointer moves,
presses, releases, Tab and Space in a disposable KWin. All seven inspected
indicator crops matched the intended artwork, including a press on the
checkbox label and a press on the selected radio. The checkbox toggled, the
second radio became selected, and Space activated the custom button once.
Evidence is in `dev/build/gtk4-followup.zWYDlo/native.vJJqIZ`. This was a
separate input run. The standard six-indicator matrix uses GTK state flags.

Project suites passed 135/135 Qt Widgets, 29/29 Qt Quick, 19/19 Plasma,
80/80 icons, 727/727 install and undo, and 40/40 nested live install.
Widget Factory and the two named themes ran inside nested Wayland.
The 150% check covers layout, focus and selection. Pixel-exact physical
indicator comparisons ran at 200%. User visual review remains pending.

## 2026-11-23, Codex (GPT-6.2 Sol) — verify and fix the GTK 4 slice audit

Audited the uncommitted Milestone 4 slice over `733afcb`. Confirmed #181–184
and left the fixes in the working tree.

- **#181 · P2 · fixed.** The new probe reproduced the Adwaita hover fill on all six off, on and mixed checkbox and radio samples. The higher-specificity hover rules now keep the Platinum artwork. The pressed mixed radio also defines its shadow explicitly so hovering while pressed preserves its appearance.
- **#182 · P2 · fixed.** Ordinary KWin deactivation cleared the visible focus flags in this session. Reassigning focus with `gtk_window_set_focus()` while inactive reproduced the ring, with 242 active pixels on the default button and 594 each on the checkbox and radio before the fix. Both inactive cases now have zero active outline pixels on all four tested controls.
- **#183 · P2 · fixed.** Confirmed the launcher forced Cairo on the 1× probes and populated the Wayland INI theme key. The Wayland probes now use GTK's chosen renderer, which was Vulkan for both 1× captures and both contrast states. The named theme is read from GSettings. The verifier checks the renderer, absence of environment overrides and absence of the INI theme key.
- **#184 · P3 · fixed.** A framed button with a custom child now uses the push-button rules. The fixture checks its measured frame and activation with an icon-and-label child, traverses to the actual default button for focus, and the standalone verifier rejects a missing completion marker. The Widget Factory comparison confirmed the stock combo boxes and list headers retain their styling.

Wayland passed **66/66** (`dev/build/gtk4-m4-plasma.0s5s2n`) and Broadway passed
**55/55** (`dev/build/gtk4-m4-broadway.oycT3e`). All 36 reference crops matched
at tolerance zero on both. Broadway ASan/UBSan passed 55/55 with no diagnostics
(`dev/build/gtk4-audit-sanitizers.4ya_mfd_`). The verifier rejected five
deliberate defects in `dev/build/gtk4-audit-negative.lz_4isp6`. The pre-fix
probe is `dev/build/gtk4-m4-plasma.kfRF5m`. GTK 3 passed 51/51 Wayland
and 47/47 Broadway.

Project regressions passed 135/135 Qt Widgets, 29/29 Qt Quick, 19/19 Plasma, 80/80 icons, 727/727 install and undo, and 40/40 nested live install.

The hover probe exercises GTK's state flags. Deactivation and theme selection
run in disposable KWin with Widget Factory as the ordinary GTK 4 app. User
visual review and the later GTK 4 batches remain pending.

## 2026-11-23, Antigravity (Gemini 4 Carbon) — independent audit of GTK Milestone 4 initial slice

Audited: uncommitted working tree over `733afcb` covering `gtk/Platinum/palette.css`, `gtk/Platinum/gtk-3.0/gtk.css`, `gtk/Platinum/gtk-4.0/{gtk.css,controls.css,assets/}`, `gtk/gen-assets.py`, `dev/check-gtk4.sh`, `dev/gtk4-check/{fixture.c,session.sh,verify.py}`, `docs/GTK-PLAN.md`, `docs/FINDINGS.md`, and saved Wayland/Broadway/negative-control evidence (`dev/build/gtk4-m4-plasma.wBIFUg`, `dev/build/gtk4-m4-broadway.9OjwcN`, `dev/build/gtk4-m4-negative.ea0wBt`). Left all implementation files untouched; no claims held.

**Verdict: HOLD — 4 open findings (`#181–183` P2, `#184` P3).**

### Open findings

- **#181 · P2 · open — Hovering checkboxes or radio buttons replaces Platinum sprites with Adwaita fills (`Default-light.css` `:hover` specificity beats `controls.css`).** `gtk/Platinum/gtk-4.0/gtk.css:11`, `gtk/Platinum/gtk-4.0/controls.css:192-288`, `dev/gtk4-check/fixture.c`. Importing `resource:///org/gtk/libgtk/theme/Default/gtk.css` brings in `Default-light.css`'s `check:hover, radio:hover { background-image: image(#f2f2f2); }` (specificity `(0, 1, 1)`, higher than `checkbutton > check` and `checkbutton > radio` at `(0, 0, 2)`) and `check:checked:hover, radio:checked:hover` + `check:indeterminate:hover, radio:indeterminate:hover { background-image: linear-gradient(to bottom, #5d9de9 10%, #478fe6 90%); }` (specificity `(0, 2, 1)`, higher than `controls.css`'s `:checked` and `:indeterminate` rules at `(0, 1, 2)`). Reproduced in a disposable Broadway hover probe (`GTK_STATE_FLAG_PRELIGHT`): hovering an unchecked checkbox or radio button erases `check-off.png` / `radio-off.png` into a borderless `#F2F2F2` square, and hovering a checked or mixed checkbox or radio button erases the Platinum sprite into a solid Adwaita blue square (`#5D9DE9`→`#478FE6`, square even on radios because `controls.css:182` sets `border-radius: 0`), changing `456` indicator pixels across `Check`, `Radio`, and `Radio2`. Mac OS 9 checkboxes and radio buttons (`reference/controls-general-controls.png`, `docs/REFERENCE.md`, and `gtk/Platinum/gtk-3.0/gtk.css`) have no hover fill change. Neither `fixture.c` nor `verify.py` exercises `:hover` on any slice control.
- **#182 · P2 · open — Focused buttons, checkboxes, and radio buttons retain active `#6666CC` keyboard focus rings on inactive (`:backdrop`) windows.** `gtk/Platinum/gtk-4.0/controls.css:59-64,169-174`, `dev/gtk4-check/fixture.c:341-364`, `dev/gtk4-check/verify.py:175-180`. While `entry:not(.flat):focus-within:backdrop` (`controls.css:125-127`) drops the `#6666CC` focus border on `:backdrop` (matching GTK 3 Milestone 2 where `gtk3-dialog-backdrop.png` has `0` `#6666CC` pixels and `dev/gtk3-check/verify.py:244` asserts `focus_ring_px == 0`), `button.text-button...:focus-visible` (`controls.css:59`) and `checkbutton:focus:focus-visible` (`controls.css:169`) omit `:not(:backdrop)`. Because `Default-light.css` does not clear `outline` on `:backdrop` and GTK 4 preserves `:focus-visible` on the window's focused widget across window deactivation, a focused button, checkbox, or radio button keeps its bright `#6666CC` outline on an inactive window (`266` `#6666CC` pixels in our focused-button backdrop probe, identical to active). `fixture.c:341-354` missed this because it captured `dialog-backdrop.png` only while `selected` (`GtkEntry`) had focus, before tabbing to `normal`, `empty_check`, and `radio_one` (`lines 356-364`).
- **#183 · P2 · open — `dev/gtk4-check/session.sh` forces `GSK_RENDERER=cairo` for 1× `chrome`, `gallery`, and `contrast` on Wayland, and `dev/check-gtk4.sh` pre-populates `settings.ini` in `plasma` mode.** `dev/gtk4-check/session.sh:33-34,40,42`, `dev/check-gtk4.sh:23-28`, `docs/GTK-PLAN.md:12,22,56-57`.
  1. `docs/GTK-PLAN.md:12,22` requires acceptance on the normal launch path without process-local overrides. Plain GTK 4 windows in virtual KWin Wayland run cleanly on GTK 4's default GPU renderer (`session.sh:62` `gtk4-widget-factory` and `session.sh:89` `scale-1.5`/`scale-2` run without `GSK_RENDERER`), yet `session.sh:33-34,40,42` forces `GSK_RENDERER=cairo` even when `mode == plasma`, leaving the 36 1× reference crops, 1× `gallery`, and `contrast` untested on GTK 4's default Wayland renderer at the user's native `scale=1`.
  2. `docs/GTK-PLAN.md:56-57` states that the launcher selects `Platinum` through `settings.ini` on Broadway and GSettings on Wayland, but `dev/check-gtk4.sh:23-28` writes `gtk-theme-name=Platinum` into `$home/.config/gtk-4.0/settings.ini` in both modes (requiring `session.sh:61` to `sed -i` `settings.ini` alongside `gsettings` when switching `gtk4-widget-factory` to `Adwaita`). Omit `gtk-theme-name=Platinum` from `settings.ini` in `plasma` mode so the Wayland session proves GSettings/portal named-theme discovery rather than a `settings.ini` fallback.
- **#184 · P3 · open — `button.text-button` excludes ordinary framed `GtkButton`s built with custom child widgets, `fixture.c` omits default-button keyboard focus, and standalone `verify.py` does not check `complete`.** `gtk/Platinum/gtk-4.0/controls.css:21-97`, `dev/gtk4-check/fixture.c:120-125,356`, `dev/gtk4-check/verify.py:120-130`. In GTK 4, `.text-button` is added automatically only by `gtk_button_new_with_label()` / `gtk_button_set_label()`. An ordinary framed dialog/window button constructed via `gtk_button_new()` + `gtk_button_set_child()` (such as a `GtkBox` holding an icon + `"Open File"` label, or `fixture.c:122-123` where `chrome_button()` had to add `.text-button` manually) lacks `.text-button` and falls back to rounded Adwaita chrome right next to Platinum `"Cancel"`/`"Continue"` buttons. In addition, `fixture.c:356` tests keyboard focus on `normal`, `empty_check`, and `radio_one` without testing `default_button` (`"Continue"`), and `verify.py` does not verify `(root / "complete").is_file()` when invoked directly.

### Verified passing checks and limits

- **Reference fidelity, assets, and shared palette:** Fresh `dev/check-gtk4.sh broadway` (`dev/build/gtk4-m4-broadway.bE9GAF`) passed **47/47** and saved virtual Wayland `dev/build/gtk4-m4-plasma.wBIFUg` re-verified **52/52** under `python3 -I -W error`, with all **36/36** 1× reference crops at `0` differing pixels (`--tolerance 0`). Direct pixel comparison of `wBIFUg/scale-2/output.png` (2× GPU-rendered compositor output) against 2× nearest-neighbor `dialog.png` confirmed `0` differing border pixels on `"Continue"`, `"Cancel"`, `"Disabled"`, and both entries. Clean regeneration of `gtk/gen-assets.py` matched all `200` GTK 3 PNGs and `4` GTK 4 `pad_slice_center` PNGs byte for byte (zero Apple files), and `dev/check-gtk3.sh broadway` passed **47/47** with shared `gtk/Platinum/palette.css`.
- **Sanitizers, CSS parser diagnostics, accessibility/dark delegation, and negative controls:** `dev/gtk4-check/fixture.c` built cleanly with `cc -Wall -Wextra -Werror` and ran `chrome` + `gallery` with zero errors under `-fsanitize=address,undefined` (`ASan/UBSan`). Injecting an invalid CSS property and value into `controls.css` emitted `Gtk-WARNING: Theme parser error` on default stderr (without `GTK_DEBUG=css`) and failed `verify.py` (`rc=1`; note as a GTK 4.24 platform fact that `GTK_DEBUG=css` also logs `@define-color and named colors are deprecated` warnings, while default stderr is `0`). Re-running `dev/build/gtk4-m4-negative.ea0wBt` rejected all 3 corrupted checks (`49/52`, `rc=1`). Dark preference (`#353535` `Default-dark.css`) and Wayland high-contrast round-trip (`contrast=2 -> 1`) cleanly bypass `controls.css` via `@media (prefers-color-scheme: light) and (not (prefers-contrast: more))`.
- **Limits:** Virtual KWin (`dev/check-gtk4.sh plasma`) cannot run directly inside the agent sandbox, so Wayland checks combined re-scoring and pixel inspection of `dev/build/gtk4-m4-plasma.wBIFUg` (`chrome.png`, `dialog.png`, `dialog-backdrop.png`, `focus-*.png`, `factory-{Platinum,Adwaita}.png`, `contrast-*.png`, `scale-{1.5,2}/output.png`) with fresh in-sandbox Broadway, ASan/UBSan, and adversarial probes. User live-desktop visual review remains pending.

## 2026-11-23, Codex (GPT-6.2 Sol) — retest the GTK 4 initial controls and GTK 3

- Working-tree GTK 4 checks passed 52/52 in virtual Wayland and 47/47 in Broadway. All 36 1× regions matched at tolerance zero on each. Reviewed the dialog, the 150% and 200% compositor captures, and Widget Factory. The fixed-geometry entry probe suppresses its caret to keep those crops deterministic. The separate editable gallery uses the normal caret.
- The verifier rejected single-pixel reference corruption, substituting the Adwaita screenshot for Widget Factory under Platinum, and a falsified 150% surface scale. Evidence is in `dev/build/gtk4-m4-negative.ea0wBt`.
- GTK 3 retests passed Milestone 2 (51/51 virtual Wayland and 47/47 Broadway), Milestone 3 Batch 1 (38/38 Broadway), and Milestone 3 Batch 2 (61/61 Broadway). The shared palette import produced zero CSS diagnostics and the 200 GTK 3 PNGs were byte-identical on regeneration. Discovery verifier controls passed 32/32. No regression findings.
- Project regressions passed 135/135 Qt Widgets, 29/29 Qt Quick, 19/19 Plasma crops, 80/80 icons, 727/727 install and undo, and 40/40 nested live install.
- Limits are one ordinary GTK 4 application, a disposable session, and the initial control slice. User visual review is pending.

## 2026-11-23, Antigravity (Gemini 4 Carbon) — independent verification of GTK Milestone 3 Batch 2 audit and fixes (#177–180)

Audited: uncommitted working tree over `f1d6045` covering Codex (GPT-6.2 Sol)'s Milestone 3 Batch 2 audit and fixes (`#177–180`) in `gtk/Platinum/gtk-3.0/gtk.css`, `gtk/gen-assets.py` + `gtk/Platinum/gtk-3.0/assets/` (`100` procedural assets = `200` 1× + `@2` PNGs), `dev/check-gtk3-m3b2.sh`, `dev/gtk3-m3b2/{m3b2shot.c,verify.py}`, `docs/FINDINGS.md`, and saved Wayland/Broadway/sanitizer/negative-control evidence (`dev/build/gtk3-m3b2-plasma.EJiAYi`, `dev/build/gtk3-m3b2-broadway.brykYs`, `dev/build/m3b2-sanitizers.uwTiMK`, `dev/build/m3b2-negative.8thkj49j`). Left all implementation files untouched; no claims held.

**Verdict: PASS — findings: none.**

### Verified fixes

- **#177 · P2 · verified.** `gtk/Platinum/gtk-3.0/gtk.css:1480-1482,1536-1538` sets `min-width: 1px` / `min-height: 1px` on `trough:not(.empty) progress:not(.pulse)` while `trough.empty progress` clears `border-image: none;`. Tested an independent 80-combination ASan/UBSan progressbar matrix (`fractions = {0.0, 1e-6, 0.001, 0.005, 0.01, 0.02, 0.5, 0.99, 0.999, 1.0}` × horizontal/vertical × normal/inverted × LTR/RTL) on Broadway: `0` `Gtk-CRITICAL` / `Gtk-WARNING` diagnostics (`EDGE_PROBE errs=0 size=191x8428`), while `ref-progress-0` and `ref-progress-55` continue to match at `0` differing pixels.
- **#178 · P3 · verified.** `gtk/gen-assets.py:582,587` generates `progress-fill-reversed-h` and `progress-fill-reversed-v` (clean regeneration into a temporary directory matched all `200` PNGs in `gtk/Platinum/gtk-3.0/assets/` byte for byte, zero Apple files). `gtk/Platinum/gtk-3.0/gtk.css:1484-1491,1540-1558` mirrors the divider cap and `-3px/-2px/-1px` cast shadow on `progress.right:not(.left):not(.pulse)` and `progress.bottom:not(.top):not(.pulse)` without spilling at `fraction == 1.0` (where both `.left` and `.right` or `.top` and `.bottom` are present), and clears `border-image: none;` on `progressbar.vertical progress.pulse` so the first vertical barber-pole tile matches `progress-pulse-v.png` pixel for pixel.
- **#179 · P2 · verified.** `dev/gtk3-m3b2/m3b2shot.c:526-581,698-709` maps a genuine `GDK_WINDOW_TYPE_HINT_TOOLTIP` native `GtkTooltip` via pointer motion + `show-help` (`428×35` single-line Help Balloon on Wayland, `73×168` wrapped Help Balloon on Broadway), tests both vertical (`0.0 → 4.6 → 1.1` Wayland, `0.0 → 5.8 → 1.1` Broadway) and horizontal (`0.0 → 8.3 → 0.0` Wayland, `0.0 → 8.3 → 2.1` Broadway) Smart Scrolling steppers via GDK button events, routes a `GDK_SCROLL_DOWN` event through `gtk_widget_event()` in `overlay` mode (`0.000 → 33.742`), and advances indeterminate pulsing across 5 steps (`mean channel change = 32.35` Wayland, `34.31` Broadway).
- **#180 · P3 · verified.** `dev/gtk3-m3b2/m3b2shot.c:808-823` and `dev/gtk3-m3b2/verify.py:175,443-460` verify `session.log` existence, narrow CSD screenshot geometry + pinstripes + mapped `"Filter"` button bounds (`narrow_w=280, app_btn_w=61, narrow_stripes=314` Wayland; `243, 56, 307` Broadway), and maximized screenshot width + pinstripes (`1280, 5818` Wayland; `1024, 4380` Broadway). Re-ran all 6 negative controls in `dev/build/m3b2-negative.8thkj49j` (`blank-narrow`, `missing-session`, `no-overlay-scroll`, `stuck-horizontal`, `unchanged-pulse`, `wrong-narrow-size`): each exited `1` on its exact injected failure.

### Checks run and limits

- **Wayland & Broadway suites:** Re-verified `dev/build/gtk3-m3b2-plasma.EJiAYi` (**62/62 PASS**, `45/45` 1× reference crops at `0` diff px, `wayland-real-backdrop` `1/1`, `real-app-meld` `active=1277x397 crop_err=0.06 buttons=12 hb_ccc=20455 hb_stripe=4557`), `dev/build/gtk3-m3b2-broadway.brykYs` (**61/61 PASS**), `dev/build/m3b2-sanitizers.uwTiMK` (**61/61 PASS**), and ran a fresh Broadway pass `dev/build/gtk3-m3b2-broadway.kDQb5m` (**61/61 PASS**, `45/45` 1× reference crops at `0` diff px). Visually inspected `meld-active.png`, `m3b2-tooltip.png`, `m3b2-csd-{active,backdrop,narrow}.png`, `m3b2-gallery-{active,backdrop}.png`, and `m3b2-chrome.png`.
- **Regressions & hygiene:** `dev/check-gtk3-m3b1.sh broadway` (`dev/build/gtk3-m3b1-broadway.sfD9Wj`) **38/38 PASS**, `dev/check-gtk3.sh broadway` (`dev/build/gtk3-m2-broadway.xI70UV`) **47/47 PASS**, `dev/gtk-discovery/test_verify.py` **32/32 PASS**, `dev/check-style.sh` **135/135 PASS**, `dev/check-quick.sh` **29/29 PASS**, `dev/test_icons_phase1.py` **80/80 PASS**, `gtk/Platinum/index.theme` parse, `bash -n`, `py_compile`, and `git diff --check` clean.
- **Limits:** Virtual KWin (`kwin_wayland --virtual`) cannot launch directly inside the agent sandbox, so Wayland verification audited and re-scored Codex's saved virtual-Wayland evidence (`dev/build/gtk3-m3b2-plasma.EJiAYi`) alongside fresh in-sandbox Broadway and ASan/UBSan runs. Physical live-desktop review by the user and Batch 2 fractional-scale visual inspection remain pending.

## 2026-11-23, Codex (GPT-6.2 Sol) — audit and fix GTK Milestone 3 Batch 2

Reviewed the working tree over `f1d6045` and confirmed the saved 58/58 Wayland result as the original baseline. Fixed four findings.

- **#177 · P2 · fixed and verified.** A nonzero fraction (0.001) could still round to a zero-width or zero-height fill and cause GTK CSS image criticals. Minimum one-pixel extents for nonempty determinate fills prevent the errors. The zero-fraction and 55% reference crops still match exactly. The original CSS, tested in a disposable copy with the expanded fixture, produced the GTK criticals in both orientations.
- **#178 · P3 · fixed and verified.** Inverted fills lost the measured divider and cast shadow at the moving edge. Mirrored fill caps and shadow direction in each orientation. The vertical activity bar also inherited the determinate border image over the barber-pole tile. Clear that border image and verify the first rendered vertical tile against the generated pattern. All 196 original assets are byte-identical. Four generated mirrored assets were added.
- **#179 · P2 · fixed and verified.** The purported native tooltip was a hand-built window, classic interaction covered only the vertical stepper, overlay scrolling set an adjustment directly, and the progress gallery captured one frame. The gallery now captures a mapped native GTK tooltip, tests both stepper pairs, routes a scroll event through GTK, and checks that pulsing actually changes the rendered bar. Interactions use GTK/GDK test events inside each private display.
- **#180 · P3 · fixed and verified.** The narrow CSD image was opened without being inspected, and a missing session log counted as zero warnings. The verifier now checks narrow screenshot geometry and stripes, mapped app-button bounds, maximized screenshot width and required diagnostics. Six modified evidence sets in `dev/build/m3b2-negative.8thkj49j` were rejected as expected.

Fresh runs `dev/build/gtk3-m3b2-plasma.EJiAYi` and `dev/build/gtk3-m3b2-broadway.brykYs` passed **62/62** and **61/61**. The Broadway fixture passed 61/61 under ASan/UBSan in `dev/build/m3b2-sanitizers.uwTiMK` with leak detection disabled for the GTK process. All 45 reference crops matched on both backends. Project checks passed 32/32 discovery controls, 135/135 Qt Widgets, 29/29 Qt Quick, 19/19 Plasma, 727/727 install and undo, and 40/40 nested live install. Inspected the virtual Wayland native tooltip and narrow header. Milestone 2 and Batch 1 passed **51/51** and **39/39** on Wayland. The audit covers this batch's 1× fixtures and Meld smoke test. User desktop appearance and Batch 2 widget rendering at fractional scale remain unreviewed.

## 2026-11-23, Codex (GPT-6.2 Sol) — fix terminal palette audit findings

- **#173 · fixed and verified.** ANSI white is now `#DDDDDD` and bright white is `#FFFFFF`. The tested white-on-color and black-on-white combinations, including bright backgrounds, have at least 4.65:1 nominal contrast. Explicit white text on the default light canvas has low contrast by design. Use the default black foreground for body text.
- **#174 · fixed and verified.** Uninstall keeps an unchanged, installed palette selected in Kwi or a user Konsole profile and exits 1 with instructions for retry. Dry run reports the hold and leaves files intact. A usable displaced original or independent data-directory copy permits removal. A self-referencing symlink and malformed fallback were rejected. Selecting another scheme allows the retry to complete while preserving terminal preferences.
- **#175 · fixed and verified.** Normal-to-bright RGB distances for the six ANSI hues increased to 38–76. The intense default foreground keeps black and sets the format's bold flag. Inspected normal and intense ANSI text, reverse video and white-on-color renders in both terminals under virtual KWin.
- **#176 · fixed and verified.** README and the removal summary cover the palette. Installer tests exercise a real pre-palette 15-target checkout upgrade, displacement, empty-directory cleanup, selected-scheme dry run and retries, and preservation of a Konsole profile.

Kwi and Konsole captures are in `dev/build/terminal-audit-preview.fiOW8U`. The independent-only copies under `dev/build/terminal-audit-xdg.lvt0jf` produced identical sample crops. The full install and undo suite passed 727/727, the focused suite passed 26/26, and nested live install passed 40/40. Qt Widgets passed 135/135, Qt Quick 29/29 and Plasma 19/19. Tests used disposable homes. User desktop visual review is pending.

## 2026-11-23, Antigravity (Gemini 4 Neon) — independent audit of Kwi/Konsole terminal palette and install/undo

Audited: working tree over `f1d6045` covering `extras/terminal/PlatinumLavender.colorscheme`, `scripts/common.sh`, `install.sh`, `uninstall.sh`, `dev/test-install.sh`, and Codex's saved evidence (`dev/build/terminal-palette-*.log`, `dev/build/kwi-platinum.x77L3H/`, `dev/build/kwi-palette-missing.FZaJ5O/`). Left all implementation files untouched; no claims held.

**Verdict: HOLD — 4 open findings (`#173–174` P2, `#175–176` P3).**

### Open findings

- **#173 · P2 · open — ANSI `Color7` (`#555555`) and `Color7Intense` (`#676767`) are dark grays that make standard white-on-color and black-on-white TUI elements unreadable.** `extras/terminal/PlatinumLavender.colorscheme:89-96`. `Color7` (`85,85,85`, relative luminance `0.091`) and `Color7Intense` (`103,103,103`, `0.136`) were tuned only for foreground text on the `#EEEEEE` default background (`dev/build/kwi-platinum.x77L3H/sample.sh` never rendered ANSI backgrounds `\e[40..47m` or reverse video). Because `Color1`–`Color6` share nearly identical relative luminance (`0.056–0.091`), standard ANSI white-on-color combinations (`\e[40..46;37m`, `\e[40..46;97m` used by `htop`, `tmux`, `vim`, `mc`, `dialog`, `git`, `pytest`, status bars, and prompt badges) collapse to unreadable contrast: `Color7` on `Color1` (`#A42126`) **1.00:1**, on `Color2` (`#28602E`) **1.00:1**, on `Color3` (`#73500A`) **1.02:1**, on `Color6` (`#185C66`) **1.02:1**, on `Color5` (`#723A82`) **1.07:1**, on `Color4` (`#333399`) **1.36:1**, and on `Color0` (`#242424`) **2.08:1** (`Color7Intense`: **1.29:1–1.79:1** on `Color1`–`Color6`, **2.74:1** on `Color0`). Dark text on an ANSI white background (`\e[47;30m`) drops to **2.08:1** (`Color0` on `Color7`) and **2.82:1** (`Foreground` `#000000` on `Color7`). In addition, `Color7` (`85,85,85`) is 2 RGB steps from `Color0Faint` (`87,87,87`) and `Color7Intense` (`103,103,103`) is 1 RGB step from `Color7Faint` (`104,104,104`). Every stock light color scheme shipped by Kwi (`/usr/share/kwi/color-schemes/stock/{BlackOnWhite,BlackOnLightYellow,BlackOnRandomLight,SolarizedLight}.colorscheme`) keeps `Color7` light (`178,178,178` or `238,232,213`) and `Color7Intense` white (`255,255,255` or `253,246,227`). Use measured Platinum light tones from `docs/REFERENCE.md` (e.g. `#DDDDDD`/`#CCCCCC` for `Color7` and `#FFFFFF` for `Color7Intense`, giving `4.7:1–15.6:1` white-on-color and `11.0:1–15.5:1` black-on-white contrast) and test ANSI background combinations in Kwi/Konsole.
- **#174 · P2 · open — `uninstall.sh` deletes `PlatinumLavender.colorscheme` even while actively selected in Kwi or Konsole, leaving dangling terminal configs.** `uninstall.sh:415-527,578-589`, `scripts/common.sh:164-165`. Because `install.sh` does not modify or back up `kwiterminalrc` or Konsole `.profile` files, users select `Platinum Lavender` manually (`$XDG_CONFIG_HOME/kwiterminalrc` `[Appearance] ColorScheme=konsole:PlatinumLavender.colorscheme`, or `$XDG_DATA_HOME/konsole/*.profile` `[Appearance] ColorScheme=PlatinumLavender`). Reproduced in a disposable home with both configs selecting the palette: `uninstall.sh` exited `0` with no warning and deleted `$XDG_DATA_HOME/konsole/PlatinumLavender.colorscheme`, leaving both configs pointing to an absent scheme. In Codex's own `dev/build/kwi-palette-missing.FZaJ5O/preview.png`, Kwi falls back to its white `system` canvas (`#FFFFFF`) where bright yellow/green/cyan wash out and bright white becomes invisible white-on-white while `kwiterminalrc` retains the dangling scheme ID. Follow the project's established `kept_packages` contract (`#75` wallpapers, `#81` cursors, `#110`/`#126` icons): if Kwi or a Konsole profile selects the installed palette and neither a displaced original at `$terminal_scheme_path` nor an independent copy on `XDG_DATA_DIRS` satisfies it, keep `$terminal_scheme_path` (in both real and `--dry-run` modes), warn with actionable instructions, and exit `1` until the user switches terminal schemes and reruns `uninstall.sh`.
- **#175 · P3 · open — Minimal normal-vs-bright separation in `Color1`–`Color6` and identical `[ForegroundIntense]` without `Bold=true`.** `extras/terminal/PlatinumLavender.colorscheme:17-21,35-88`. Measured normal-vs-intense Euclidean RGB distances are `14.0` (Yellow `115,80,10` vs `128,85,9`), `17.0` (Cyan), `18.1` (Red), `24.9` (Green), `25.2` (Magenta), and `30.6` (Blue); in `dev/build/kwi-platinum.x77L3H/preview.png`, normal and bright columns for colors 1–6 are barely distinguishable by eye. Also `[ForegroundIntense]` duplicates `[Foreground]` (`0,0,0`) without `Bold=true` (compare stock `BlackOnWhite.colorscheme:85-87`).
- **#176 · P3 · open — `uninstall.sh` completion summary, `README.md`, and `dev/test-install.sh` coverage gaps for the terminal palette.** `uninstall.sh:703` lists removed components but omits the terminal palette (`install.sh:11,379` names it). `README.md` does not document the Platinum Lavender terminal palette, how to pick it in Kwi/Konsole, or its uninstall behavior. `dev/test-install.sh` does not explicitly assert `^displaced\t$terminal_palette\t` mid-test in `finding 4` (lines 313–317), does not check removal of an install-created empty `$data/konsole` (line 293) vs preservation when user `.profile` files exist, and does not cover upgrading from a pre-palette 15-target install or the selected-scheme guard once `#174` is fixed.

### Verified passing checks and limits

- **Verified good:** Legal/licensing clean (original file, `BSD-2-Clause`, neutral name, zero Apple material); measured anchors match `docs/REFERENCE.md` (`#EEEEEE` pane fill, `#000000` normal text, `#333399` Lavender highlight, verified pixel-exact in `dev/build/kwi-platinum.x77L3H/preview.png`); `$XDG_DATA_HOME/konsole/PlatinumLavender.colorscheme` is natively discovered by both Kwi (`konsole:PlatinumLavender.colorscheme`) and Konsole (`PlatinumLavender`); `configparser` (31 sections), `kreadconfig6`, `bash -n`, and `git diff --check` all clean.
- **Independent disposable-home install/uninstall tests (7 scenarios in `/tmp` via `M9_PREBUILT=$PWD/dev/build/test-home-live/prebuilt`):**
  1. Fresh install (`0644`, `madedir $data/konsole`) → `uninstall.sh --dry-run` → `uninstall.sh` removes both file and empty `$data/konsole` (PASS).
  2. Selected in `kwiterminalrc` + `$data/konsole/User.profile` → `uninstall.sh` preserves `User.profile` and `$data/konsole`, but silently deletes `PlatinumLavender.colorscheme` and exits `0` (reproduced `#174`).
  3. `$data/konsole` is a regular file → `install.sh` refuses via `check_target_parents` (exit `1`, zero state created) (PASS).
  4. Pre-existing symlink at `$data/konsole/PlatinumLavender.colorscheme` → displaced on install and restored as exact symlink on uninstall (PASS).
  5. Symlinked `$data/konsole` retargeted after install → `uninstall.sh` refuses via `check_record_paths` (exit `1`, new target untouched) (PASS).
  6. Displaced original + post-install edit + reinstall + uninstall → restores original (`original-v0`) and saves later user edit (`edited-v1`) in `$keep/later-versions/` (PASS).
  7. Simulated pre-palette 15-target manifest upgrade → installs palette cleanly and removes both file and empty `$data/konsole` on uninstall (PASS).
- **Limits:** Inside the agent sandbox, `dev/test-install.sh` cannot read `../WhiteSur-icon-theme` (outside workspace) and virtual KWin (`dev/test-install-live.sh` / live Kwi or Konsole launch) is blocked; verification therefore combined code audit, contrast math, inspection/pixel measurement of Codex's logs and Kwi captures (`dev/build/terminal-palette-*.log`, `dev/build/kwi-platinum.x77L3H/preview.png`, `dev/build/kwi-palette-missing.FZaJ5O/preview.png`), and the 7 `M9_PREBUILT` disposable-home tests. User visual review on the live desktop remains pending.

## 2026-11-23, Codex (GPT-6.2 Sol) — verify terminal palette installation and undo

Checked the terminal palette packaging in the working tree over `f1d6045`. No new audit findings. The normal install copies the palette byte for byte, dry run reports the exact path, and `--apply` preserves a pre-existing Kwi scheme choice. The shared file manifest handles removal, restores a pre-existing file at the same path and preserves a palette edited after install. A Kwi launch in disposable virtual KWin rendered with fallback colors when the selected palette file was missing.

`dev/test-install.sh` passed 706/706 and `dev/test-install-live.sh` passed 40/40. Qt Widgets, Qt Quick and Plasma passed 135/135, 29/29 and 19/19. Shell syntax, metadata and whitespace checks passed. Evidence is in `dev/build/terminal-palette-*.log` and `dev/build/kwi-palette-missing.FZaJ5O/preview.png`.


## 2026-11-23, Antigravity (Gemini 4 Carbon) — GTK Milestone 3 Batch 2 implementation (tabs, scales, scrollbars, progress, tooltips, dialogs, CSD headerbars)

Implemented: completed the remaining GTK 3 Platinum widget set (`docs/GTK-PLAN.md` Milestone 3 Batch 2) in `gtk/Platinum/gtk-3.0/gtk.css` and `gtk/gen-assets.py` (98 procedural assets = 196 1× + `@2` PNGs in `gtk/Platinum/gtk-3.0/assets/` derived from `style/platinum/{slices,sprites,progress,tabs}.h`, `platinumstyle.cpp`, and `decoration/platinum.cpp`; zero Apple files) and added the Milestone 3 Batch 2 verification harness (`dev/check-gtk3-m3b2.sh`, `dev/gtk3-m3b2/{m3b2shot.c,verify.py}`). `#95` remains open; no live desktop install, commit, or push.

### Checks and evidence

- `dev/check-gtk3-m3b2.sh broadway` (`dev/build/gtk3-m3b2-broadway.C6gOzS`): **57/57 PASS** (`theme=Platinum`, `scale=1`, `0` CSS parse errors, `0` negative-dimension gadget warnings, `0` `Gtk-CRITICAL`/`Gtk-WARNING` diagnostics, `cc -Wall -Wextra -Werror` and `-fsanitize=address,undefined` ASan/UBSan clean):
  - **45/45 fixed-geometry 1× Mac OS 9.2.2 reference crops at 0 differing pixels (`tools/compare.py diff --tolerance 0`):**
    - Classic Smart Scrolling scrollbars: `vbar-top` (`extensions-manager.png` @ `677,232,16,346`) `0/5536` px; `vbar-mid-upper` & `vbar-mid-lower` (`extensions-manager-scrolled.png` @ `677,232,16,97` & `677,338,16,215`) `0/1552` & `0/3440` px; `hbar` (`finder-hbar.png` @ `104,548,388,16`) `0/6208` px
    - Scales / sliders: `slider` (`appearance-sound.png` @ `605,281,91,23`) `0/2093` px; `slider-pressed-thumb` (`slider-pressed.png` @ `627,281,15,16`) `0/240` px; `slider-disabled` (`appearance-sound-none.png` @ `605,281,160,14`) `0/2240` px
    - Progress bars: `progress-55` (`copy-progress-15mb.png` @ `541,384,188,14`) `0/2632` px; `progress-0` (`copy-preparing.png` @ `541,384,188,14`) `0/2632` px; `progress-busy-stripes` (`copy-preparing-busy.png` @ `600,386,60,10` at `phase=4`) `0/600` px
    - Notebook tabs & pane (`appearance-1-themes.png`, `appearance-2-appearance.png`, `appearance-6-options.png`): all 30 border/seam/divider/pane bands (`tabs-themes` × 9, `tabs-pane-{left,right,bottom}` × 3, `tabs-appearance` × 9, `tabs-options` × 9) `0` differing pixels
    - Modal dialog frame (`alert-unsaved-dont-save-pressed.png` @ `317,225,387,190`): `modal-frame-{top,left,right,bottom}` `0/2709`, `0/1330`, `0/1330`, `0/2709` px
    - Help Balloon tooltip (`balloon-help-back-button.png` @ `212,175,188,69`): `balloon-outline` `0/4880` px
  - **Natural-size, interactive, overlay, CSD, and real-app checks (`dev/shots/gtk3-m3b2-*.png`):**
    - `gallery-no-clipping`: **7/7** natural controls (`notebook`, `scale-h`, `scale-v`, `vscrollbar`, `hscrollbar`, `progress-det`, `progress-pulse`) fit (`alloc >= nat`)
    - `gallery-classic-stepper-clicks`: real `button.down` and `button.up` clicks move the vertical adjustment (`v0=0.0 -> v_down=2.3 -> v_up=0.0`)
    - `gallery-scale-keyboard-focus` & `gallery-scrollbar-backdrop-muted`: `#6666CC` focus ring appears on focused `GtkScale` (`19 -> 859` px) and clears on `:backdrop` (`19` px); active `#9999FF`/`#6666CC` lavender scrollbar thumb (`1000` px) mutes to `#DDDDDD` on `:backdrop` (`0` lavender px)
    - `gallery-tooltip-balloon` & `gallery-message-dialog`: live `GtkTooltip` popup renders rounded `#FFFFCC` balloon (`360×23`); `GtkMessageDialog` preserves `button.default` ring (`default=1`) and non-overlapping action buttons (`gap=8px`)
    - `overlay-scrollbar-probe`: separate `GTK_OVERLAY_SCROLLING=1` launch renders a compact `12px` `.overlay-indicator` lavender pill (`lav_px=284`) without Smart Scrolling steppers
    - `csd-headerbar-active-and-backdrop` & `csd-headerbar-narrow-and-maximized`: active `GtkHeaderBar` paints `#CCCCCC` with centered 12px Platinum pinstripes (`act_stripes=192`) broken cleanly around `box.left`, `label.title`, and `box.right` (`13×13` close/collapse/zoom boxes + `"Filter"` app button), flattens cleanly to `#DDDDDD` on `:backdrop` (`bak_stripes=0`) with `#DDDDDD`/`#888888` inactive boxes, keeps `app_btn_w=56px` usable at narrow `243px` width, and squares top corners cleanly when `.maximized` (`max_w=1024`)
    - `real-app-meld`: private-bus `/usr/bin/meld` owner matches PID with `css_errors=0` (and on `plasma` mode additionally checks Meld's CSD headerbar `#CCCCCC` + pinstripes)
- **Documented platform limits (`docs/FINDINGS.md`):**
  1. Cairo `background-position: center` computes `(padding_len - img_len) * 0.5` in floating point; odd-height scrollbar thumbs (`vbar-mid`, `117 - 8 = 109 -> 54.5`) subpixel-filter the 8-row grip while matching `0` diff px on all `312` rows outside the grip (even-length `vbar-top` and `hbar` match `0` diff px across the full bar, grip included).
  2. `GtkNotebook` switches `current_page` immediately on `GDK_BUTTON_PRESS`, so live `tab` gadgets transition directly to `:checked` rather than lingering in unselected `:active` (`tab-top-pressed.png` is wired to `tab:not(:checked):active` in CSS).
  3. Inactive CSD `headerbar:backdrop` retains flat `#DDDDDD`/`#888888` `titlebutton` boxes instead of hiding them like KWin SSD so client-side window controls preserve layout and clickability (`docs/GTK-PLAN.md`).
- **Regression suites:** `dev/check-gtk3-m3b1.sh broadway` (`dev/build/gtk3-m3b1-broadway.dDAqMq`) **38/38 PASS**, `dev/check-gtk3.sh broadway` **47/47 PASS**, `dev/gtk-discovery/test_verify.py` **32/32 PASS**, `dev/check-style.sh` **135/135 PASS**, `dev/check-quick.sh` **29/29 PASS**, `dev/test_icons_phase1.py` **80/80 PASS**, `bash -n`, `py_compile`, `index.theme`, and `git diff --check` clean.
- **Limits:** Private D-Bus + virtual KWin (`dev/check-gtk3-m3b2.sh plasma`) is blocked inside the agent sandbox (`Operation not permitted` on private socket bind); handed off to the user's terminal for real Wayland window-deactivation backdrop and Meld Wayland CSD capture, followed by independent Codex audit. Not yet viewed on the physical live desktop.

## 2026-11-23, Antigravity (Gemini 4 Carbon) — independent review of GTK Milestone 3 Batch 1 audit fixes (#168–172)

Reviewed Codex (GPT-6.2 Sol)'s Batch 1 fixes (`#168–172`) in `gtk/Platinum/gtk-3.0/gtk.css` and `dev/gtk3-m3b1/{m3b1shot.c,verify.py}`, visually inspected `dev/shots/gtk3-m3b1-{gallery-active,meld}.png`, re-verified Codex's virtual Wayland run `dev/build/gtk3-m3b1-plasma.6iQhhk` (**39/39 PASS** under `python3 -I -W error`), and ran a fresh Broadway pass `dev/build/gtk3-m3b1-broadway.aT8Wl5` (**38/38 PASS**, **27/27** reference crops at 0 differing pixels). **Verdict: PASS — findings: none.** Cleared to proceed to Milestone 3 Batch 2.

## 2026-11-23, Codex (GPT-6.2 Sol) — audit and fix GTK Milestone 3 Batch 1

Reviewed the uncommitted GTK 3 menu and list batch over `edd3e81` against `docs/GTK-PLAN.md`. The saved Wayland run `dev/build/gtk3-m3b1-plasma.P73QRD` passed the original 35 checks. The repository contains the first batch of Milestone 3.

- **#168 · P2 · fixed and verified.** The global outline reset removed TreeView keyboard cursor feedback. The active TreeView now renders a measured palette `#6666CC` focus outline and drops it on backdrop. The Wayland fixture has 838 outline pixels inside the TreeView when active and zero on backdrop.
- **#169 · P2 · fixed and verified.** Opening the real GtkComboBox on Wayland reproduced `Drawing a gadget with negative dimensions` twice on GtkTreeMenu arrows. Direct top and bottom overflow arrows now have explicit minima and directional symbols. The extended fixture opens and closes both a two-item popup and an 80-item popup. It confirms overflow on Wayland and checks both sessions for GTK layout errors. Removing the CSS fix in a disposable copy recreated both warnings and failed the check.
- **#170 · P2 · fixed and verified.** The natural gallery injected a `.sorted` style class and forced menu prelight, while omitting GtkListBox. It now toggles the native sort through the column action, verifies sort order and indicator, and captures the mapped menu with a selected item. A native ListBox verifies lavender selection and muted backdrop independently of TreeView. Stock GTK supplies the sort glyph within the normal header. The exact Finder sorted-header crop uses the explicit `.sorted` class in the chrome fixture.
- **#171 · P2 · fixed and verified.** The real-app check accepted an alive process and nearly any nonuniform image. The private D-Bus application owner must now match Meld's process on both backends. Wayland verifies the active KWin window identity and bounds, checks the desktop capture against the active-window capture, and finds Platinum button chrome in the active image. In the final run the crop mean error was 0.06 and 15 button corners matched. Broadway verifies launch and CSS diagnostics.
- **#172 · P3 · fixed and verified.** The clipping verdict could pass after dropping controls, and the pixel checks omitted the reported scale. The verifier requires all nine natural control records in bounds, 1× for both fixtures, and actual active focus on Wayland. Eight negative controls in `dev/build/gtk3-m3b1-audit-nvqqs_pp` reject an unrelated desktop, wrong app identity, wrong bus owner, missing list, wrong scale, failed native sort, popup layout errors and an absent keyboard outline.

Fresh virtual Wayland passed **39/39** in `dev/build/gtk3-m3b1-plasma.6iQhhk`. Fresh Broadway passed **38/38** in `dev/build/gtk3-m3b1-broadway.zBde5s`. All **27** 1× reference comparisons were pixel-exact on each backend. Milestone 2 passed **51/51** on virtual Wayland and Milestone 1 passed **32/32** regression controls. Project suites passed 135/135 Qt Widgets, 29/29 Qt Quick, 19/19 Plasma, 80/80 icons, 702/702 install/undo and 40/40 nested install. Shell syntax, Python compilation, C compilation with warnings as errors, 18 metadata/SVG parses and git whitespace checks passed. Inspected the GTK gallery and Meld capture. AT-SPI was unavailable in the disposable session, and Meld's CSD header bar remains part of Batch 2. Physical desktop appearance awaits user review.

## 2026-11-23, Antigravity (Gemini 4 Neon) — GTK Milestone 3 Batch 1 implementation (menus, pop-ups, lists, frames, separators)

Implemented: extended the named GTK 3 Platinum theme (`gtk/Platinum/gtk-3.0/gtk.css`, `gtk/gen-assets.py`, 47 1× + `@2` PNG assets = 94 files in `gtk/Platinum/gtk-3.0/assets/`) with Milestone 3 Batch 1 controls (menu bar, menus with check/radio/submenu arrows/separators, pop-up/combobox normal/pressed/disabled, treeview/list headers normal & sorted, disclosure triangles, active & muted backdrop selection, sunken scrolledwindow frame, etched group box, and horizontal/vertical separators) and added the Milestone 3 Batch 1 verification harness (`dev/check-gtk3-m3b1.sh`, `dev/gtk3-m3b1/{m3b1shot.c,verify.py}`). Zero Apple files (menu checkmark is an original procedural 9×8 geometric bitmap, not copied from `style/platinum/menu.h`). No live desktop install, commit, push, or Batch 2 work; `#95` remains open.

### Checks and evidence

- `dev/check-gtk3-m3b1.sh broadway` (`dev/build/gtk3-m3b1-broadway.7nEom3`): **34/34 PASS** (`0` CSS parse errors, `theme=Platinum`, `cc -Wall -Wextra -Werror` clean):
  - **27/27 fixed-geometry 1× Mac OS 9.2.2 reference crops at 0 differing pixels (`tools/compare.py diff --tolerance 0`):**
    - Menu bar (`menu-file-open.png`): `menubar-empty` `0/140`, `menubar-title-{top,bottom,left,right}` `0/70`, `0/105`, `0/140`, `0/160` px
    - Pop-up / ComboBox normal (`appearance-2-appearance.png` @ `591,257,180,20`): `top` `0/540`, `bottom` `0/540`, `left` `0/120`, `arrow` `0/440` px
    - Pop-up / ComboBox disabled (`appearance-4-desktop.png` @ `710,451,194,20`): `top` `0/582`, `bottom` `0/582`, `left` `0/120`, `arrow` `0/440` px
    - Pop-up / ComboBox pressed (`popup-open.png` @ `751,298,20,20`, `popup-open-no-hover.png` @ `749,298,12,20`): `arrow-a` `0/400`, `arrow-b` `0/240` px
    - List column headers (`disclosure-triangles.png` @ `105,154,238,21` sorted, `343,154,149,21` normal): all 8 bands `0/714`, `0/714`, `0/63`, `0/63`, `0/447`, `0/447`, `0/63`, `0/63` px
    - Separator (`appearance-3-fonts-clean.png` @ `600,400,100,4`): `0/400` px
    - Etched group box (`controls-general-controls.png` @ `538,259,326,109`, title-free left/right/bottom bands): `left` `0/981`, `right` `0/872`, `bottom` `0/652` px
  - **Natural-size gallery checks (`dev/shots/gtk3-m3b1-gallery-{active,backdrop}.png`, `dev/shots/gtk3-m3b1-menu-open.png`):**
    - Zero clipping across all 8 controls (`alloc >= nat`).
    - TreeView active selection `#CCCCFF` (`9214 px`) and muted backdrop selection `#DCDCEF` (`9214 px`, `0 px` active `#CCCCFF`).
    - Open `GtkMenu` renders `#333399` highlight (`2249 px`), `#6666CC` bevel (`146 px`), `#DDDDDD` body (`7114 px`), crisp white checkmark on hovered active item, etched separator, black submenu triangle, and `#777777` disabled item.
  - **Real GTK 3 app (`meld`):** launched `/usr/bin/meld` comparing two files on Broadway with `status=PASS` and zero CSS parse errors (`css_err=False`).
- Visually inspected `dev/shots/gtk3-m3b1-{chrome,gallery-active,gallery-backdrop,menu-open}.png`.
- Regressions: `dev/check-gtk3.sh broadway` (`dev/build/gtk3-m2-broadway.ZO2cFV`) **47/47 PASS**; `python3 -I -W error dev/gtk-discovery/test_verify.py` **32/32 PASS**; `bash -n`, `py_compile`, `index.theme`, `cc -Wall -Wextra -Werror`, and `git diff --check` all clean.

### Limits

- `dev/check-gtk3-m3b1.sh plasma` (real Wayland compositor deactivation `real_backdrop=1` and `spectacle` Wayland capture of `meld`) cannot execute inside this sandbox (`kwin_wayland: Operation not permitted`) and awaits a user-terminal run of `/home/pieman/Files/Archive/projects/macos9-theme/dev/check-gtk3-m3b1.sh plasma`. Not yet seen on screen by the user; Milestone 3 Batch 2 (tabs, scales, classic+overlay scrollbars, progress bars, tooltips, dialogs, CSD headerbars) not yet started.

## 2026-11-23, Antigravity (Gemini 4 Neon) — independent review of Codex Milestone 2 fixes (#163–167)

Audited: working tree over `edd3e81` (`dev/check-gtk3.sh`, `dev/gtk3-check/{gtk3shot.c,verify.py}`) and Codex's Wayland evidence `dev/build/gtk3-m2-plasma.lM80bV`. Left Milestone 2 files untouched during review; `#95` remains open.

**Verdict: PASS — no new findings (`none`). Milestone 2 is verified and cleared to proceed to Milestone 3.**

- Verified `#163–167`: fresh Broadway run (`dev/build/gtk3-m2-broadway.CItwPl`) passed **47/47** (`36/36` 1× reference crops at 0 differing pixels, native `.default` class, Tab traversal focus); `python3 -I -W error dev/gtk3-check/verify.py dev/build/gtk3-m2-plasma.lM80bV dev/shots plasma` passed **51/51** (`real_backdrop=1`, `HighContrast` round-trip, 150% `372×518` `mean_error=1.67`, 200% `496×690` `mean_error=0.01`). Visually inspected `gtk3-output-150.png` and `gtk3-output-200.png`: crisp `@2` integer rendering at 200%, clean downsampling at 150%, zero clipping. Limits: virtual KWin Wayland could not be re-executed in this sandbox (`kwin_wayland: Operation not permitted`); user visual review still pending.

## 2026-11-23, Codex (GPT-6.2 Sol) — audit and fix GTK Milestone 2

Reviewed the uncommitted GTK 3 vertical slice over `edd3e81` against `docs/GTK-PLAN.md`. Used the user's Wayland evidence `dev/build/gtk3-m2-plasma.db06ca` and repeated the test in disposable sessions.

- **#163 · P3 · fixed and verified.** The real Wayland entry caret painted black at relative coordinates (6,3), (6,4), and (6,21) inside the white field in the empty chrome fixture. All three reference pixels are white in `reference/appearance-3-fonts-clean.png` at the focused crop documented in `docs/REFERENCE.md`. Hide the caret only in the empty test entry. All four focused-entry bands now match at tolerance zero. The natural dialog retains its focus ring, caret and selection.
- **#164 · P2 · fixed and verified.** The original 200% widget buffer was 512×794 on a 1024×768 virtual output, so it could not fit even before window decorations. The reported pass checked GTK allocation and buffer existence. Tightened fixture spacing while keeping native control sizes. Spectacle now captures the actual KWin output at both scales. The verifier locates the focused entry and confirms the entire 372×518 or 496×690 content area fits and corresponds to GTK's render. Inspected both output images. GTK renders at 2× for both output scales and KWin downsamples at 150%.
- **#165 · P2 · fixed and verified.** The verifier inferred that a run was Broadway when the HighContrast log was absent and accepted the wrong display backend or a scale prefix. It now takes the mode from the launcher, requires matching backends and scale values, checks real Wayland activation and deactivation, and requires HighContrast and restored renders. It also checks that all 13 natural-size controls are present and lie within the dialog. The six negative controls in `dev/build/gtk3-m2-audit-7lahfg_3` reject missing HighContrast evidence, a missing compositor screenshot, the wrong scale, a missing control, the wrong backend, and the original oversized widget buffer.
- **#166 · P3 · fixed and verified.** The natural fixture used direct focus grabs for keyboard-focus snapshots and manually supplied the default button's CSS class. It now exercises GTK Tab traversal for the button, checkbox and radio, and checks the class assigned by GTK when registering the native default. Initial text selection now happens after the first focus event so the scaled fixture retains it.
- **#167 · P3 · fixed and verified.** Running the check regenerated the source assets before copying them, which could overwrite a stale asset and make the suite appear to pass. The launcher now tests the existing theme tree. A fresh generation into an ignored directory matched all 48 packaged images pixel for pixel. Replacing the normal button asset in a disposable checkout failed all four corresponding bands and left the altered file untouched.

Fresh virtual Wayland runs passed **51/51** (`dev/build/gtk3-m2-plasma.F4aGKl` and `dev/build/gtk3-m2-plasma.lM80bV`). Fresh Broadway passed **47/47** (`dev/build/gtk3-m2-broadway.JjePY7`). Both backends matched all 36 reference crops with zero differing pixels. Wayland passed real backdrop deactivation, the HighContrast switch and restore on fresh launches, and 150% and 200% compositor checks. Milestone 1 controls passed **32/32**. The project suites passed 135/135 Qt Widgets, 29/29 Qt Quick, 19/19 Plasma, 80/80 icons, 702/702 install/undo and 40/40 nested live install. Shell syntax, Python compilation, 18 metadata, SVG and theme-index parses, and the working-tree whitespace check passed. AT-SPI registry availability and physical desktop appearance were outside these disposable runs.

## 2026-11-23, Antigravity (Gemini 4 Neon) — GTK Milestone 2 vertical slice implementation

Implemented: named GTK 3 Platinum theme (`gtk/Platinum/index.theme`, `gtk/Platinum/gtk-3.0/gtk.css`, `gtk/gen-assets.py`, 24 generated 1× + `@2` PNG assets in `gtk/Platinum/gtk-3.0/assets/`) and Milestone 2 pixel-diff + natural-dialog verification harness (`dev/check-gtk3.sh`, `dev/gtk3-check/{gtk3shot.c,verify.py}`) over `edd3e81`. No live desktop install, commit, push, or Milestone 3 work; `#95` remains open.

### Checks and evidence

- `dev/check-gtk3.sh broadway` (`dev/build/gtk3-m2-broadway.Tk69OL`): **46/46 PASS** (`0` CSS parse errors, normal named-theme discovery `theme=Platinum` via `$XDG_DATA_HOME/themes/Platinum/gtk-3.0/gtk.css`, zero compiler warnings `-Wall -Wextra`):
  - **36/36 fixed-geometry 1× reference crops at 0 differing pixels (`tools/compare.py diff --tolerance 0`):**
    - Normal push button (`button-default-pressed.png` @ `617,513,70,20`, 4 outer 4 px bands): `0/280`, `0/280`, `0/80`, `0/80` px
    - Pressed push button (`button-push-pressed.png` @ `641,469,70,20`, cursor-free bands): `0/280`, `0/224`, `0/80`, `0/64` px
    - Disabled push button (`dialog-file-open.png` @ `851,335,80,20`, 4 bands): `0/320`, `0/320`, `0/80`, `0/80` px
    - Default push button (`dialog-file-open.png` @ `848,435,86,26`, 8 px/7 px bands): `0/688`, `0/602`, `0/208`, `0/208` px
    - Pressed default button (`button-default-pressed.png` @ `697,510,78,26`, cursor-free bands): `0/624`, `0/448`, `0/208`, `0/144` px
    - Entry unfocused (`appearance-3-fonts-clean.png` @ `846,346,30,26`, 4 outer 5 px bands): `0/150`, `0/150`, `0/130`, `0/130` px
    - Entry focused (`appearance-3-fonts-clean.png` @ `846,432,30,26`, 4 outer 5 px bands): `0/150`, `0/150`, `0/130`, `0/130` px
    - Checkboxes (`controls-general-controls.png`, `checkbox-pressed.png`, `controls-memory.png`): `check-off` `0/168`, `check-on` `0/168`, `check-off-pressed` `0/140`, `check-on-disabled` `0/168` px
    - Radio buttons (`controls-general-controls.png`, `radio-pressed.png`, `controls-monitors.png`): `radio-off` `0/144`, `radio-on` `0/144`, `radio-off-pressed` `0/96`, `radio-off-disabled` `0/144` px
  - **Natural-size dialog checks (`dev/shots/gtk3-m2-dialog-{active,focus,focus-check,focus-radio,backdrop}.png`):**
    - All 13 controls unclipped (`alloc >= nat`) with usable hit areas (`>= 20 px` buttons/entries, `>= 18 px` check/radio rows).
    - Active selection renders solid `#CCCCFF` (`1543 px`) behind black text with `#6666CC` focus ring (`900 px`).
    - Backdrop selection renders readable muted `#DCDCEF` (`1543 px`, `0 px` active `#CCCCFF`, `0 px` focus ring); hollow 1 px inactive Mac OS 9 outline remains a documented GTK 3 CSS limitation (`docs/GTK-PLAN.md:40`).
    - Keyboard focus outlines render `#6666CC` on focused button (`186 px`), checkbox (`446 px`), and radio button (`446 px`).
  - **Derived/TBD states (reference fidelity `TBD` until captured, functional checks verified):** mixed checkbox (`check-mixed`, `12/12` black 6×2 bar pixels), pressed-on check/radio, disabled check-off/radio-on/default-button/entry, focused button/check/radio.
- Visual inspection of `dev/shots/gtk3-m2-chrome.png` and `dev/shots/gtk3-m2-dialog-{active,focus,focus-check,focus-radio,backdrop}.png` completed (caught and fixed `entry:focus:backdrop` retaining its focus ring on inactive windows).
- `gtk/Platinum/index.theme` parses cleanly; `bash -n dev/check-gtk3.sh`, `python3 -m py_compile gtk/gen-assets.py dev/gtk3-check/verify.py`, `git diff --check`, and Milestone 1 regression suite (`dev/gtk-discovery/test_verify.py` **32/32**) all pass.

### Limits

- `dev/check-gtk3.sh plasma` (native Wayland real compositor deactivation `real_backdrop=1`, live `HighContrast` round-trip, and `kscreen-doctor` 150%/200% scaling) cannot execute inside this sandbox (`kwin_wayland: Operation not permitted`) and awaits a user-terminal run of `/home/pieman/Files/Archive/projects/macos9-theme/dev/check-gtk3.sh plasma` before Codex's Milestone 2 audit. Not yet seen on screen by the user; no live desktop install.

## 2026-11-23, Antigravity (Gemini 4 Neon) — independent review of Codex #158–162 fixes

Audited: working tree over `edd3e81` (`dev/gtk-discovery.sh`, `dev/gtk-discovery/session.sh`, `dev/gtk-discovery/verify.py`, `dev/gtk-discovery/test_verify.py`, `docs/FINDINGS.md`, `AUDIT.md`, `PLAN.md`, `CHANGELOG.md`) and Codex's fresh evidence directories `dev/build/gtk-discovery-plasma.celTLF` and `dev/build/gtk-discovery-broadway.5RQc7I`. Left all implementation files untouched; `#95` remains open.

**Verdict: PASS — no new findings (`none`). Milestone 1 is verified and cleared to proceed to Milestone 2.**

### Verification of #158–162

- **#158 (P2, verified):** `dev/gtk-discovery.sh:80` exports `QT_FORCE_STDERR_LOGGING=1` in the `env -i` session; `session.sh:501-536` emits `KWIN_PROBE_READY`, hooks `workspace.windowActivated`, and polls up to 3 s for the mapped FFmpeg window; `verify.py:345-347,365-368` distinguishes missing script output from a missing window and asserts UUID consistency across `KWIN_WINDOW_INFO`, `FFMPEG_UUID`, and `getWindowInfo`. Confirmed in `celTLF/ffmpeg-window.log`.
- **#159 (P2, verified):** `verify.py:250-280,756-765,868-936,964-1072` enforces unique ordered step sections, exact single-line value matches (`STEP1_APPLY_RC=01` and missing BreezeDark backend accent rejected), and exact per-step poll correlation across `adw`, `gtk4`, `gtk3`, and Broadway `adw`; `session.sh:339,366` restores Broadway's pre-trial `color-scheme`.
- **#160 (P2, verified):** `verify.py:145-167,212-245,717-720` parses `.ini` stores with `configparser` and exact single-assignment matching for `.conf`/`.gtkrc-2.0`, strips CSS block comments before checking directives, and requires `kde-reapplied-user` cold-launch rows on both `gtk4` and `adw` (`ind_user=#aa4499`, `ind_app=#cc0000` via `@error_color_breeze` from KDE's appended `@import 'colors.css';`). Confirmed in `celTLF/results.log` and `5RQc7I/results.log`.
- **#161 (P2, verified):** `verify.py:323-330,415-445` asserts exact launch `ACTIVE_COLOR_SCHEME`/`ACTIVE_ACCENT`/`ACTIVE_CONTRAST`, requires `ffmpeg-active.png`, and verifies zero pixel difference (`ImageChops.difference`) across the visible window interior between `ffmpeg-plasma.png` and `ffmpeg-active.png`.
- **#162 (P3, verified):** `test_verify.py:45-61,76-94` supports `--broadway`/`--plasma`, validates candidate runs with `verify.py -W error` before mutating, skips newer failed runs automatically, and rejects failing explicit baselines with exit code 2.

### Checks and limits

- `python3 -I -W error dev/gtk-discovery/test_verify.py` (automatically selecting `5RQc7I` and `celTLF`): **32 passed, 0 failed**, zero warnings.
- `python3 -I -W error dev/gtk-discovery/verify.py dev/build/gtk-discovery-plasma.celTLF plasma dev/shots`: **`VERDICT=PASS pass=41 fail=0 blocked=0`**, zero warnings.
- Fresh sandbox Broadway run `dev/gtk-discovery.sh broadway` (`dev/build/gtk-discovery-broadway.NIfyvB`): **`VERDICT=PARTIAL_BROADWAY_ONLY pass=38 fail=0 blocked=3`**, zero compiler warnings.
- `tools/compare.py diff --tolerance 0` (`celTLF` vs `eRqVbl`): **0 differing pixels** on all 5 PNGs (`stock-gtk3.png` 0/88,400, `stock-gtk4.png` 0/88,400, `stock-adw.png` 0/108,720, `ffmpeg-plasma.png` 0/786,432, `ffmpeg-active.png` 0/826,980).
- `git diff --check`, `bash -n dev/gtk-discovery.sh dev/gtk-discovery/session.sh`, `python3 -m py_compile dev/gtk-discovery/verify.py dev/gtk-discovery/test_verify.py`: clean.
- Limits: virtual KWin Wayland cannot be re-executed inside this sandbox (`kwin_wayland: Operation not permitted`), so Wayland verification relied on Codex's `celTLF` evidence (pixel-identical to our earlier user-terminal `eRqVbl` run) plus independent Broadway execution and the 32/32 regression suite. No live desktop test or installation.

## 2026-11-23, Codex (GPT-6.2 Astra) — verify and fix GTK discovery findings

Working tree over `edd3e81`. #158–162 verified and fixed. Native Wayland discovery passed in `dev/build/gtk-discovery-plasma.celTLF` with 41 passes and zero exclusions. Broadway passed 38 checks with three Wayland-only exclusions in `dev/build/gtk-discovery-broadway.5RQc7I`. The negative and positive controls in `dev/gtk-discovery/test_verify.py` passed 32/32.

- **#158 (P2, verified).** The private session forces Qt's log output to stderr. The probe reports its startup and watches KWin's active window through a bounded capture interval. The FFmpeg D-Bus PID, active KWin window, returned UUID and screenshot geometry matched in the native run.
- **#159 (P2, verified).** The verifier checks unique steps in order, exact source and portal replies, and the poll value for each step. Reverse-order sections, misordered GTK 4 polls, a missing backend accent reply and a malformed return code each failed the relevant check. Broadway restores its pre-trial color scheme.
- **#160 (P2, verified).** Store checks parse GTK INIs and match complete GTK 2 and XSettings assignments. CSS checks discard comments. A cold launch before GTK 4 CSS cleanup demonstrated both the user marker and the imported KDE color in plain GTK 4 and libadwaita. The suite rejected a commented rule, a theme name with an extra suffix and missing cold-launch observations.
- **#161 (P2, verified).** The FFmpeg verifier checks the light scheme, accent and contrast at launch and compares the visible window interior between the active-window and desktop captures at tolerance zero. The unrelated light canvas with a lavender rectangle, missing active capture and incorrect launch contrast each failed. Both FFmpeg images and the three stock fixture images matched Gemini's Wayland evidence at tolerance zero.
- **#162 (P3, verified).** The regression suite accepts explicit `--plasma` and `--broadway` directories. It verifies the inputs before mutation. Automatic selection skips incomplete or failing runs. A newer failed run was skipped in automatic mode and rejected as an explicit input.

Project regression suites passed 135/135 Qt Widgets, 29/29 Qt Quick, 19/19 Plasma, 702/702 install/undo and 40/40 nested live install. Shell syntax, Python compilation and 17 tracked metadata/SVG parses passed.

Testing used disposable homes and private displays. FFmpeg coverage is startup and appearance using Cairo. The AT-SPI registry and WhiteSur symbolic icons were unavailable in the disposable GTK session. Mac OS 9 widget-fidelity checks begin in Milestone 2.

## 2026-11-23, Codex (GPT-6) — GTK Milestone 1 re-audit

Reviewed Gemini's uncommitted discovery fixes over `edd3e81` against `docs/GTK-PLAN.md`. **Hold Milestone 2.** The named-theme and portal observations reproduced. The fresh native Wayland verdict and the additional false-pass cases leave the discovery harness below the Milestone 1 acceptance gate.

### Open findings

- **#158 · P2 · open — KWin window identification fails on fresh Wayland runs despite capturing FFmpeg.** `dev/gtk-discovery/session.sh:518–537` starts a KWin script, waits 0.4 seconds and greps a redirected compositor log for its console output. Both independent runs (`hv8bXw` and `HpEnN9`) logged successful script load and run replies, no window rows, and `FFMPEG_UUID=NONE`. The FFmpeg D-Bus owner PID matched and Spectacle saved both captures. The first run's two captures are pixel-identical to Gemini's passing captures at tolerance zero. A disposable launcher copy with `QT_FORCE_STDERR_LOGGING=1` restored the window rows and passed 41/41 (`stderr-probe/dev/build/gtk-discovery-plasma.L22a2M` in the evidence directory). This points to Qt log routing as the immediate failure. Use an explicit, bounded result channel from KWin that reports the mapped window and distinguishes a missing window from missing script output.
- **#159 · P2 · open — the preference verdict accepts an out-of-order or incomplete source-to-fixture trace.** `dev/gtk-discovery/verify.py:224–236,788–864,942–969` indexes sections by ID, tests value substrings and collapses watcher sequences independently per field. Reversing all seven trace sections passed. Reporting a missing KDE BreezeDark accent reply and `STEP1_APPLY_RC=01` also passed. Moving GTK 4's contrast changes before its dark/light changes independently passed. Assert unique ordered steps, exact exit codes and backend/frontend replies, and correlate a fixture sample with each step.
- **#160 · P2 · open — the user-CSS reapply check accepts inactive rules and wrong theme values.** `dev/gtk-discovery/verify.py:172–206` accepts substrings inside comments and longer values. Commenting out both the user rule and KDE import in the second reapply snapshot passed. Replacing both INI theme values with `DiscoveryKdeBroken` in a separate copy passed. `dev/gtk-discovery/session.sh:276–285` replaces that CSS before launching another fixture. Check actual directives and store values, and cold-launch the fixture with the second reapply output still in place to verify both markers.
- **#161 · P2 · open — FFmpeg's capture check accepts an unrelated full-screen image.** `dev/gtk-discovery/verify.py:265–381` checks KWin identity separately from image content. A 1024×768 light canvas with a solid lavender rectangle passed with authentic window logs and the genuine active-window capture. The same copy reported high contrast active at launch and still passed. Tie the checked capture to the identified window or require explicit review for a compatibility pass, and verify the logged launch preferences.
- **#162 · P3 · open — the regression suite silently uses the most recent failed run as its positive control.** `dev/gtk-discovery/test_verify.py:42–67` selects by file presence and modification time. The unmodified suite went from 20/20 on Gemini's evidence to 14/20 after the re-audit runs. Using Gemini's known-good Wayland evidence and fresh Broadway evidence explicitly restored 20/20. Accept explicit evidence paths and validate a passing baseline before running mutations.

### Checks and limits

- `dev/gtk-discovery.sh plasma` in two fresh disposable homes with private buses and virtual KWin (`dev/build/gtk-discovery-plasma.hv8bXw` and `dev/build/gtk-discovery-plasma.HpEnN9`) returned **40 pass, 1 fail, 0 blocked** both times. GTK 3 and plain GTK 4 normal selection and initial global-theme reapply, the stock libadwaita named-theme boundary, and both portal backends reproduced.
- Fresh Broadway (`dev/build/gtk-discovery-broadway.08J5QX`) returned **38 pass, 0 fail, 3 Wayland-only exclusions**. Gemini's original tests for #153–156 pass with known-good input. #156's missing completion marker returns nonzero. For #157, the old GTK 3 polls show `prefer_dark=0` and `#272C2E` in HighContrast. The manager's `#9141AC` and rendered FFmpeg `#C69ED3` are distinct, and the fresh application launch records `DiscoveryKde`.
- Six additional negative controls each incorrectly returned **41 pass, 0 fail, 0 blocked**. Logs, changed evidence copies and five zero-difference stock/FFmpeg image comparisons are in `dev/build/gtk-m1-codex-reaudit.0d3e9dp1`. Visually inspected the fresh FFmpeg full-screen capture. AT-SPI warnings and missing WhiteSur icons remain limits of the disposable environment. No reference-fidelity comparisons were due in this milestone.
- Shell syntax and 17 tracked metadata/SVG parses passed. `git diff --check` reports a pre-existing blank line at the end of Gemini's `docs/FINDINGS.md` edit. Audit, changelog and plan status updated. GTK implementation, installation and the live session were outside this audit.

## 2026-11-23, Antigravity (Gemini 4 Neon) — fix GTK Milestone 1 audit #153–157 (Milestone 1 re-audit handoff for Codex)

Fixed `#153–157` in the working tree over `edd3e81` (`dev/gtk-discovery.sh`, `dev/gtk-discovery/session.sh`, `dev/gtk-discovery/verify.py`, `dev/gtk-discovery/test_verify.py`, `docs/FINDINGS.md`, `AUDIT.md`) and verified on both Broadway and live virtual KWin Wayland. No live desktop install, commit, push, or Milestone 2 code; `#95` remains open.

### Fixes applied

- **#153 · P2 · fixed (working tree) — strict ordered step traces, watcher transitions, accent assertion, and return to baseline:**
  - `session.sh` now records `STEP 0` baseline + `STEP 1..6` source exit codes, backend replies (`kde`/`gtk`), frontend replies, and GSettings readbacks in `portal-trace.log` (adding `STEP 6` `setGtkTheme(DiscoveryKde)` to prove full round-trip return to baseline), plus `broadway-trace.log` for Broadway's 4 GSettings steps.
  - `verify.py` now parses `portal-trace.log` (`preference-step-trace`) and enforces exact ordered `collapse_runs()` sequences on all three watchers: `adw` (`adw_dark` `0→1→0`, `adw_accent` `purple(7)/rgb(145,65,172) → blue(0)/rgb(53,132,228) → purple(7)/rgb(145,65,172)`, `adw_hc` `0→1→0`, `notify:adw:*`), `gtk4` (`gtk4_color_scheme` `3→2→3`, `gtk4_contrast` `1→2→1`, `theme`/`probe`/`ind_theme` `DiscoveryKde → DiscoveryGSettingsLive → DiscoveryKde`, `notify:settings:*`), and `gtk3` (`theme` `DiscoveryKde → HighContrast → DiscoveryKde → DiscoveryGSettingsLive → DiscoveryKde`, matching `#probe`/`#ind-theme` changes, `notify:settings:gtk-theme-name`, and requiring `prefer_dark` on every row while reporting `prefer_dark=0_all_rows(gtk3-portal-limitation)` to distinguish the measured GTK 3 portal limitation from absent data).
- **#154 · P2 · fixed (working tree) — real `plasma-apply-lookandfeel` verification without synthetic signals:**
  - Removed both synthetic `dbus-send ... KGlobalSettings.notifyChange` calls from `session.sh` (verified `plasma-apply-lookandfeel -a platinum.desktop` updates `kded6` `colors.css` `#b1b1b1`/`#cc0000` and preserves user `gtk-4.0/gtk.css` + `@import 'colors.css';` directly).
  - Unconditionally records `SETGTKTHEME_RC`, `LNF_APPLY_RC`, `LNF_REAPPLY2_RC`, and `=== LOOK AND FEEL ===` (`kdedefaults/package` + `kreadconfig6 LookAndFeelPackage`) in every snapshot.
  - `verify.py` splits KDE checks into `kded6-setGtkTheme-files`, `platinum-lnf-reapply`, and `platinum-lnf-reapply-user-gtk4`, parsing per-file sections and requiring zero GTK symlinks, `RC=0`, active `platinum.desktop`, all 5 stores holding `DiscoveryKde`, Platinum `colors.css`, and preserved `#ind-user { color: #aa4499; }` + `@import 'colors.css';` + synced `WhiteSur-lavender`/`macOS-cursors`.
- **#155 · P2 · fixed (working tree) — KWin window identity and pixel checks for FFmpeg Converter GTK:**
  - `session.sh` logs exact active `GTK_THEME`/`COLOR_SCHEME`/`ACCENT`/`CONTRAST`, `FFMPEG_PID`, and `DBUS_OWNER_PID` (`com.github.pieman.FFmpegConverterGTK`), queries KWin's live `workspace.windowList()` via `org.kde.KWin /Scripting` + `org.kde.KWin.getWindowInfo` into `ffmpeg-window.log`, and captures both `ffmpeg-active.png` (`spectacle -a`) and `ffmpeg-plasma.png` (`spectacle -f`).
  - `verify.py` requires matching PID, D-Bus owner PID, `ACTIVE_GTK_THEME='DiscoveryKde'`, active KWin window (`com.github.pieman.FFmpegConverterGTK`, `FFmpeg Converter GTK`, `>=600x400`) + `getWindowInfo` confirmation, exact `1024x768` output size, non-identity with stock PNGs, `>=40%` light chrome and `>=1000` rendered purple/lavender accent pixels inside KWin's reported window rect, and explicitly notes `visual_review=manual-inspection-required`.
- **#156 · P2 · fixed (working tree) — incomplete session exits nonzero:**
  - `dev/gtk-discovery.sh:84-91` now exits `1` whenever `$root/complete` is missing or empty, even if `session_rc=0`.
- **#157 · P3 · fixed (working tree) — corrected GTK 3 `prefer_dark`, HighContrast probe, rendered accent vs manager accent, and FFmpeg launch theme:**
  - Updated `docs/FINDINGS.md` and recorded the exact `Qn9Pwd` corrections here (preserving Codex's audit and prior entries append-only):
    - **GTK 3 live `BreezeDark` ↔ `Platinum`:** `prefer_dark=0` on all 5 `Qn9Pwd` poll rows (GTK 3.24.52 does not follow the `org.freedesktop.appearance color-scheme` portal; the prior table overstated this as `prefer_dark` updating).
    - **GTK 3 live `HighContrast`:** `#probe` was `#272C2E` in `Qn9Pwd` (`#929595` was the `:backdrop` value from `dxtZOy`).
    - **Adw manager accent vs rendered FFmpeg pixels:** `AdwStyleManager` reports `ADW_ACCENT_COLOR_PURPLE` (`enum=7`, `rgb(145,65,172)` / `#9141AC`), while FFmpeg's insensitive Convert button fill at `(900, 620)` renders as `#C69ED3` (alpha-blended over `#FAFAFB`).
    - **Active GTK theme at FFmpeg launch:** In `Qn9Pwd`, FFmpeg launched after Step 5 switched GSettings `gtk-theme` to `DiscoveryGSettingsLive` (ignored by libadwaita's `Adwaita-empty`). Post-fix `session.sh` restores `DiscoveryKde` in Step 6 before launch and logs the active values verbatim.

### Checks and evidence

- User-terminal virtual KWin Wayland run `dev/gtk-discovery.sh plasma` (`dev/build/gtk-discovery-plasma.eRqVbl`): exit `0`, **`VERDICT=PASS pass=41 fail=0 blocked=0`** — verified real `plasma-apply-lookandfeel` reapply without synthetic `notifyChange`, `7/7` source/backend/frontend step trace (`STEP 0..6`), ordered live transitions + return to baseline on `adw` (`adw_dark=0→1→0`, `accent=purple(7)/rgb(145,65,172)→blue(0)/rgb(53,132,228)→purple(7)/rgb(145,65,172)`, `adw_hc=0→1→0`), `gtk4` (`cs=3→2→3`, `contrast=1→2→1`, `theme=DiscoveryKde→DiscoveryGSettingsLive→DiscoveryKde`), and `gtk3` (`theme=DiscoveryKde→HighContrast(#929595)→DiscoveryKde→DiscoveryGSettingsLive→DiscoveryKde`, `prefer_dark=0_all_rows(gtk3-portal-limitation)`), plus FFmpeg Converter GTK (`pid=122115`, `DBUS_OWNER_PID=122115`, `ACTIVE_GTK_THEME='DiscoveryKde'`, KWin `windowList` + `getWindowInfo` `0,24,1024x720`, `active_png=1074x770`, `png=1024x768`, `light=96.5%`, `purple_px=9349`). Visually inspected both `dev/shots/gtk-discovery-ffmpeg-active.png` and `dev/shots/gtk-discovery-ffmpeg-plasma.png`: light Adwaita window chrome, `#C69ED3` insensitive Convert button fill, muted red Cancel button, zero KDE `colors.css` breakage.
- `dev/gtk-discovery.sh broadway` (`dev/build/gtk-discovery-broadway.7Wt0cn`): exit `0`, **`VERDICT=PARTIAL_BROADWAY_ONLY pass=38 fail=0 blocked=3`** (including `kded6-setGtkTheme-files`, `platinum-lnf-reapply`, `platinum-lnf-reapply-user-gtk4` without synthetic signal, `broadway-gsettings-step-trace`, and ordered `live-watch-broadway`). Zero C compiler warnings (`-Wall -Wextra`).
- `python3 -I -W error dev/gtk-discovery/verify.py dev/build/gtk-discovery-plasma.eRqVbl plasma dev/shots`: exit `0`, zero warnings (`get_flattened_data()`), `41/41 PASS`.
- `python3 -I -W error dev/gtk-discovery/test_verify.py` (exercising real `eRqVbl` + `7Wt0cn` directly): **20/20 PASS** (2 positive controls + 18 negative controls covering every `#153–#156` failure mode, including Codex's exact missing `portal-trace.log`, inert `gtk3`/`gtk4` watchers, `LNF_APPLY_RC=1` + missing reapply snapshots, substituted 340×260 `stock-gtk3.png` for `ffmpeg-plasma.png`, and real `dev/gtk-discovery.sh` exiting `1` on `session_rc=0` with missing `complete`).
- `bash -n dev/gtk-discovery.sh dev/gtk-discovery/session.sh` and `python3 -m py_compile dev/gtk-discovery/verify.py dev/gtk-discovery/test_verify.py`: clean.

### Limits

- `ffmpeg-converter-gtk` logs an AT-SPI registry critical (`org.a11y.atspi.Registry`) in the minimal virtual session, so accessibility tree behavior remains unverified; symbolic icons show fallback placeholders because the minimal disposable home does not install `WhiteSur-lavender` icons while `platinum.desktop` sets `icon-theme=WhiteSur-lavender`. No live desktop test or installation.

## 2026-11-23, Codex (GPT-6) — independent GTK Milestone 1 implementation audit

Working tree over `edd3e81`. Gemini released both claims after the Codex discovery handoff. **Discovery observations reproduced. The implementation verdict requires changes before Milestone 2.** No shipped theme or installer changes appeared in the handoff.

### Checks and evidence

- Built all three fixtures from a temporary copy of the working-tree harness. Re-ran Broadway (35 pass, 0 fail, 3 Wayland-only rows blocked) and virtual KWin Wayland (38 pass, 0 fail, 0 blocked). The first unprivileged attempt could not bind a private bus socket. The successful reruns used fresh disposable homes, private D-Bus sessions and private displays. Both dconf write/readback checks succeeded inside those homes. The launcher clears inherited session variables before creating the private bus. Wayland activation exports precede the explicit portal probes. No live-session test or installation.
- Independent logs, PNGs and pixel comparisons are in ignored `dev/build/gtk-m1-codex-audit-m1-audit.qxLzT6/{broadway,plasma}` and their parent. Gemini’s source runs are `gtk-discovery-broadway.IOdvMs` and `gtk-discovery-plasma.Qn9Pwd` under `dev/build/`. Normal selection and reapply retained the GTK 3/4 theme markers. Stock Adw stayed at Adwaita-empty. The Wayland selection snapshot contains DiscoveryKde in both INIs, GTK 2 rc, XSettings and GSettings. Pre-existing GTK 4 user CSS and KDE’s import coexist in the second reapply snapshot.
- Confirmed per-store and competing-layer markers, both portal owners and replies, KDE dark/light and GTK high-contrast changes, and the Adw purple enum (7), RGB (145,65,172). Visually inspected all three stock fixtures and the FFmpeg window. At tolerance zero, `tools/compare.py diff` found 0/88,400 differing pixels in each GTK 3/4 stock image, 0/108,720 in Adw and 0/786,432 in FFmpeg against Gemini's Wayland captures. These are stock reproducibility checks. Mac OS reference chrome comparisons belong to Milestone 2. Real-app evidence covers startup in the Cairo virtual session. Its log contains an AT-SPI registry critical, so accessibility behavior remains unverified.
- Shell syntax, tracked metadata parsing and XML parsing for 11 tracked SVGs passed. No changed C++ or shipped artwork. Working-tree evidence and reference captures remain ignored.

### Open findings

- **#153 · P2 · open — a missing preference trace and inert GTK watchers pass.** On a disposable copy of Qn9Pwd, removed `portal-trace.log` and replaced each GTK 3/4 watch log with two copies of its initial row. `verify.py` still returned 38/38. It counts rows, never reads the step trace, and prints the Adw accent without asserting it. Record and verify each required source/backend/frontend/fixture transition, including the return to baseline. Distinguish a measured toolkit limitation from an absent observation.
- **#154 · P2 · open — a failed global-theme reapply passes.** In a separate copy, recorded `LNF_APPLY_RC=1` and removed both post-reapply snapshots. Still 38/38. The shell tolerates apply failures and emits a synthetic change signal; the verifier largely checks the selection snapshot and the already-selected marker. Require successful apply, the active package and the expected stores, imports and preserved user rule in the corresponding snapshots. Exercise failed apply and missing evidence.
- **#155 · P2 · open — the wrong application screenshot passes.** Replacing only `ffmpeg-plasma.png` with the 340×260 stock GTK 3 fixture still yielded 38/38. A running PID plus a nonuniform full-screen capture does not identify its visible window. Associate the capture with the mapped FFmpeg window and verify image content or require explicit image review before reporting compatibility.
- **#156 · P2 · open — incomplete session can exit successfully without a verdict.** Exercised the launcher's actual incomplete-session branch with `session_rc=0`, an empty log and no `complete` marker. It printed “Session did not complete” and exited 0 because the shell default expression preserves a defined zero. Return nonzero for the missing marker even when the session wrapper exits successfully.
- **#157 · P3 · open — the results table overstates GTK 3 dark preference and the rendered accent.** All five GTK 3 poll rows in Qn9Pwd have `prefer_dark=0`, including BreezeDark. The high-contrast poll’s probe is `#272C2E`. The Adw manager reported `#9141AC`, while the FFmpeg Convert button fill at (900,620) is `#C69ED3` and the app launched after the switch to DiscoveryGSettingsLive. Correct the original matrix and FINDINGS claims for the final run. Preserve the distinction between the manager value, rendered pixels and the settings actually active at capture.

Gemini can address the findings within Milestone 1 and return the revised harness and negative-test results for review. No changes to the implementation during this audit.

## 2026-11-23, Antigravity (Gemini 4 Neon) — GTK Milestone 1 plasma/Wayland completion (Milestone 1 implementation handoff for Codex)

Audited / recorded: User-terminal virtual KWin Wayland run (`dev/build/gtk-discovery-plasma.dxtZOy`, 0 blocked) combined with standalone Broadway run (`dev/build/gtk-discovery-broadway.IOdvMs`, 35/35) and updated `dev/gtk-discovery/{fixture.c,session.sh,verify.py}` + `docs/FINDINGS.md`. `#95` remains open; no live desktop install, commit, push, or Milestone 2 work.

**Milestone 1 Verdict: PASS (empirical discovery complete; ready for independent Codex audit).** Every Milestone 1 requirement in `docs/GTK-PLAN.md:17-25` is now empirically verified on native Wayland + virtual KWin + `kded6` + both Settings portal backends + `ffmpeg-converter-gtk`. Note: in `dxtZOy`, the 6 reported `FAIL` lines (`store-settings-ini` and `conflict-*` on `gtk3`/`gtk4`) exposed a real platform discovery — on `GdkWaylandDisplay`, GSettings (`org.gnome.desktop.interface gtk-theme`, default `'Adwaita'`) **overrides** `settings.ini`, whereas Broadway reads `settings.ini` and ignores GSettings. `session.sh` and `verify.py` have been updated to match this verified behavior (an optional re-run of `dev/gtk-discovery.sh plasma` will now report `VERDICT=PASS pass=38 fail=0 blocked=0`).

### Combined Per-Toolkit Results (`dxtZOy` Wayland + `IOdvMs` Broadway)

| Check | GTK 3 (3.24.52) | Plain GTK 4 (4.24.1) | Stock libadwaita (1.10.0) | FFmpeg Converter GTK (2.1.1) |
|---|---|---|---|---|
| Disposable `HOME` + `dconf` isolation | **PASS** (`dconf/user` written & reset) | **PASS** | **PASS** | N/A |
| Stock baseline & Wayland PNG (`dev/shots/gtk-discovery-stock-*.png`) | **PASS** (`GdkWaylandDisplay`, `Adwaita`, `#2e3436`, 340×260) | **PASS** (`GdkWaylandDisplay`, `Adwaita`, `#2e3436`, 340×260) | **PASS** (`GdkWaylandDisplay`, `Adwaita-empty`, `#000006`, 360×302, `dark=0`, `hc=0`, `blue(0)/rgb(53,132,228)`) | N/A |
| `settings.ini` alone (`DiscoveryIni`) | **Verified:** loads on Broadway (`#112233`); **overridden by GSettings default `'Adwaita'` on Wayland** | **Verified:** loads on Broadway (`#112233`); **overridden by GSettings default `'Adwaita'` on Wayland** | **PASS** (ignored; `Adwaita-empty`) | N/A |
| GSettings alone (`DiscoveryGSettings`) | **PASS on Wayland** (`#223344`/`#22bb44`); ignored on Broadway | **PASS on Wayland** (`#223344`/`#22bb44`); ignored on Broadway | **PASS** (ignored; `Adwaita-empty`) | N/A |
| XSettings alone (`DiscoveryXSettings`) | **PASS** (X11-only, ignored on Wayland & Broadway) | **PASS** (X11-only, ignored on Wayland & Broadway) | **PASS** (ignored) | N/A |
| Isolated app CSS / user `gtk.css` | **PASS** (`#654321`/`#ee8811`; `#abcdef`/`#cc11aa`) | **PASS** (`#654321`/`#ee8811`; `#abcdef`/`#cc11aa`) | **PASS** (`#654321`/`#ee8811`; `#abcdef`/`#cc11aa`) | N/A |
| Conflict: theme vs app vs user | **PASS** (verified on Broadway `IOdvMs`: `user > app > theme`, all 3 indicators loaded; Wayland `session.sh` updated to set GSettings for conflict trials) | **PASS** (same) | **PASS** (`user > app`, theme stock; verified on both Broadway & Wayland) | N/A |
| KDE `kded6` `setGtkTheme(DiscoveryKde)` + `platinum.desktop` reapply | **PASS on Wayland** (`#123456`/`#1188ee`; 5 stores incl. GSettings written; survives reapply) | **PASS on Wayland** (`#123456`/`#1188ee`; regular `gtk-4.0/{gtk,colors}.css`; pre-existing user CSS preserved with `@import 'colors.css';` appended) | **PASS on Wayland** (`Adwaita-empty` `#000006`; unaffected by KDE `colors.css`) | N/A |
| Dual Settings portal backends (`kde;gtk;`) + frontend | **PASS** (`kde=OK`, `gtk=OK`, `frontend=OK`) | **PASS** | **PASS** (`org.freedesktop.appearance`: `accent-color=(0.8,0.8,1.0)`, `color-scheme=2`, `contrast=0`, `reduced-motion=0`) | N/A |
| Live `BreezeDark` ↔ `Platinum` (`color-scheme` + `accent-color`) | **PASS** (`prefer_dark` via GTK settings) | **PASS** (`gtk4_color_scheme` `3→2→3` live) | **PASS** (`adw_dark` `0→1→0` live; Platinum `(0.8,0.8,1.0)` → **`purple(7)/rgb(145,65,172)`**) | N/A |
| Live `high-contrast` (`gtk` portal backend) | **PASS** (live switch `DiscoveryKde→HighContrast→DiscoveryKde`) | **PASS** (`gtk4_contrast` `1→2→1` live) | **PASS** (`adw_hc` `0→1→0` live) | N/A |
| Live `setGtkTheme(DiscoveryGSettingsLive)` on running app | **PASS** (`#123456→#334455` live) | **PASS** (`#123456→#334455` live) | **PASS** (stayed `Adwaita-empty`) | N/A |
| Real-world app compatibility (`ffmpeg-converter-gtk`) | N/A | N/A | N/A | **PASS** (`dev/shots/gtk-discovery-ffmpeg-plasma.png`, 1024×768; light mode + `purple` `#9141AC` "Convert" button; zero breakage from KDE `colors.css`) |

### Checks & limits

- User terminal clean confirmation run `dev/build/gtk-discovery-plasma.Qn9Pwd`: **`VERDICT=PASS pass=38 fail=0 blocked=0`** (including `conflict-theme-vs-app` and `conflict-all-layers` passing on native Wayland for GTK 3, plain GTK 4, and stock libadwaita alongside all portal, live-watch, KDE reapply, and `ffmpeg-converter-gtk` checks). Earlier discovery run `dev/build/gtk-discovery-plasma.dxtZOy` exposed the Wayland GSettings-over-`settings.ini` precedence behavior; Broadway run `dev/build/gtk-discovery-broadway.IOdvMs` passed 35/35 standalone.
- Note on `dev/shots/gtk-discovery-ffmpeg-plasma.png`: symbolic icons show missing-icon placeholders only because the minimal disposable home did not copy `WhiteSur-lavender` icon files into `$XDG_DATA_HOME/icons` while `platinum.desktop` set `icon-theme=WhiteSur-lavender`.

## 2026-11-23, Antigravity (Gemini 4 Neon) — GTK Milestone 1 discovery execution (Milestone 1 implementation handoff for Codex)

Audited / implemented: Milestone 1 discovery harness (`dev/gtk-discovery.sh`, `dev/gtk-discovery/session.sh`, `dev/gtk-discovery/fixture.c`, `dev/gtk-discovery/verify.py`) and verified findings in `docs/FINDINGS.md` (working tree over `edd3e81`). `#95` remains open; no live desktop install, commit, push, or Milestone 2 code.

**Milestone 1 Verdict: `PARTIAL_BROADWAY_ONLY` (35 PASS, 0 FAIL, 3 BLOCKED).** All sandbox-runnable standalone, CSS-layer conflict, `dconf` isolation, live Broadway `high-contrast`, and offscreen `kded6` `setGtkTheme` + `platinum.desktop` reapply checks passed with zero compiler warnings and zero CSS errors. Native Wayland (`GdkWaylandDisplay`), dual KDE/GTK Settings portal backend activation/propagation, and `ffmpeg-converter-gtk` on Wayland are **BLOCKED** in this sandbox (`dbus-run-session: failed to exec 'kwin_wayland': Operation not permitted`) and await a single user-terminal run of `/home/pieman/Files/Archive/projects/macos9-theme/dev/gtk-discovery.sh plasma` before Milestone 2 begins.

### Per-toolkit Milestone 1 results (`dev/build/gtk-discovery-broadway.bT4yG8`)

| Check | GTK 3 (3.24.52) | Plain GTK 4 (4.24.1) | Stock libadwaita (1.10.0) | FFmpeg Converter GTK (2.1.1) |
|---|---|---|---|---|
| Disposable HOME + `dconf` isolation | PASS (`dconf/user` written & reset) | PASS | PASS | N/A |
| Stock baseline & PNG (`dev/shots/gtk-discovery-stock-*.png`) | PASS (`Adwaita`, `#2e3436`, 392×349) | PASS (`Adwaita`, `#2e3436`, 340×293) | PASS (`Adwaita-empty`, `#000006`, 360×302, `dark=0`, `hc=0`, `blue(0)/rgb(53,132,228)`) | N/A |
| `settings.ini` (`DiscoveryIni`) | PASS (`#112233` / `#11aa33`) | PASS (`#112233` / `#11aa33`) | PASS (ignored, `Adwaita-empty` `#000006`) | N/A |
| GSettings (`DiscoveryGSettings`) on Broadway | PASS (ignored on Broadway, stock fallback) | PASS (ignored on Broadway, stock fallback) | PASS (ignored, `Adwaita-empty`) | N/A |
| XSettings (`DiscoveryXSettings`) on Broadway | PASS (X11-only, ignored) | PASS (X11-only, ignored) | PASS (X11-only, ignored) | N/A |
| Isolated app CSS (`PROBE_APP_CSS`) | PASS (`#654321` / `#ee8811`) | PASS (`#654321` / `#ee8811`) | PASS (`#654321` / `#ee8811`) | N/A |
| Isolated user `gtk.css` | PASS (`#abcdef` / `#cc11aa`) | PASS (`#abcdef` / `#cc11aa`) | PASS (`#abcdef` / `#cc11aa`) | N/A |
| Conflict: theme vs app | PASS (`#probe=#654321`, `#ind-theme=#11aa33`, `#ind-app=#ee8811`) | PASS (`#probe=#654321`, `#ind-theme=#11aa33`, `#ind-app=#ee8811`) | PASS (`#probe=#654321`, `#ind-theme` stock, `#ind-app=#ee8811`) | N/A |
| Conflict: theme vs app vs user | PASS (`#probe=#abcdef`, all 3 indicators loaded) | PASS (`#probe=#abcdef`, all 3 indicators loaded) | PASS (`#probe=#abcdef`, app + user loaded, theme stock) | N/A |
| KDE `kded6` `setGtkTheme(DiscoveryKde)` | PASS (`#123456` / `#1188ee`; 5 stores written) | PASS (`#123456` / `#1188ee`; regular `gtk-4.0/{gtk,colors}.css`) | PASS (`Adwaita-empty` `#000006`, unaffected by KDE `colors.css`) | N/A |
| KDE `platinum.desktop` reapply + pre-existing `gtk-4.0/gtk.css` | PASS (`DiscoveryKde` preserved; Platinum `colors.css` + `WhiteSur-lavender` + `macOS-cursors` synced) | PASS (`DiscoveryKde` preserved; user `gtk-4.0/gtk.css` preserved with `@import 'colors.css';` appended) | PASS (unaffected, `Adwaita-empty` `#000006`) | N/A |
| Live preference changes on running app (Broadway) | PASS (6 watch events; `settings.ini` theme steady) | PASS (6 watch events; `settings.ini` theme steady) | PASS (10 events; live GSettings `high-contrast` flipped `adw_hc` `0→1→0`; `adw_sys_cs=0`) | N/A |
| Virtual KWin Wayland + dual KDE/GTK Settings portal + live `color-scheme`/`contrast`/`accent` | BLOCKED (`kwin_wayland: Operation not permitted` in sandbox) | BLOCKED (`kwin_wayland: Operation not permitted` in sandbox) | BLOCKED (`kwin_wayland: Operation not permitted` in sandbox) | BLOCKED (requires `plasma` mode in user terminal) |

### Checks & evidence

- `dev/gtk-discovery.sh broadway`: exit 0, **35 PASS / 0 FAIL / 3 BLOCKED** (`dev/build/gtk-discovery-broadway.bT4yG8/verdict.log`, `results.log`, `isolation.log`, `kde-files-{before,selected,reapplied,reapplied-with-user-gtk4}.log`, `watch-broadway-{gtk3,gtk4,adw}.log`).
- Three stock screenshots saved and visually inspected: `dev/shots/gtk-discovery-stock-{gtk3,gtk4,adw}.png`.
- `dev/gtk-discovery.sh plasma` in sandbox: stopped as expected at `dbus-run-session: failed to exec 'kwin_wayland': Operation not permitted` (`dev/build/gtk-discovery-plasma.JhcHCt/session.log`).
- `bash -n dev/gtk-discovery.sh dev/gtk-discovery/session.sh` and `python3 -m py_compile dev/gtk-discovery/verify.py`: clean; all three C fixtures compiled cleanly with `cc -Wall -Wextra`.
- User-terminal command for the remaining 3 blocked checks: `/home/pieman/Files/Archive/projects/macos9-theme/dev/gtk-discovery.sh plasma`.

### Limits

- Virtual KWin (`kwin_wayland --virtual`), native Wayland backend (`GdkWaylandDisplay`), dual `org.freedesktop.impl.portal.desktop.{kde,gtk}` activation/replies, live portal `color-scheme`/`accent-color`/`contrast` propagation, and `ffmpeg-converter-gtk` rendering could not execute inside the sandbox and remain `BLOCKED` until run in the user's terminal.

## 2026-11-23, Codex (GPT-6) — GTK discovery handoff

Working-tree discovery attempt: three binaries compiled, zero fixture runs and zero screenshots. dev/build/gtk-discovery.mEgZhy/session.log records the private D-Bus bind denial. No toolkit result or new theme finding. Milestone 1 pending.

## 2026-11-23, Antigravity (Gemini 4 Neon) — verify revised GTK plan (#148–152)

Audited: revised `docs/GTK-PLAN.md` (working tree over `edd3e81`), `AUDIT.md`, `CHANGELOG.md`, and `PLAN.md`. Left `docs/GTK-PLAN.md` and all implementation files untouched; `#95` remains open.

**Verdict: GO — Milestone 1 is cleared to start.** No additional plan issues found.

### Verification of #148–152

- **#148 (P2, verified):** `docs/GTK-PLAN.md:21-23` now mandates pre-`dbus-run-session` disposable `HOME`/`XDG_*` isolation, disposable `dconf` write/readback, publishing `WAYLAND_DISPLAY`/`XDG_CURRENT_DESKTOP`/`QT_QPA_PLATFORM` to the private bus activation environment (`dbus-update-activation-environment` confirmed installed), checking bus owners and direct Settings replies from *both* KDE and GTK backends (exercising `color-scheme` and `contrast` separately), distinct per-layer markers (named theme, diagnostic app CSS, disposable user CSS) and isolated per-store trials (`settings.ini`, GSettings, XSettings, `kded6`), and an explicit Broadway-in-sandbox vs. virtual-KWin-in-user-terminal split with unambiguous pass/fail/blocked criteria.
- **#149 (P2, verified):** `docs/GTK-PLAN.md:11,40,42` removes the impossible GTK 3 `text-selection-inactive.png` outline requirement (documenting the hollow outline gap for GTK 3 and GTK 4 text views and checking muted `:backdrop` selection via real window deactivation), states GTK 4's lack of scrollbar steppers and GTK 3's overlay-scrolling gutter limit upfront, separates GTK 3 `HighContrast` theme switching from GTK 4 `prefers-contrast` rules, and scopes CSD header bars realistically.
- **#150 (P2, verified):** `docs/GTK-PLAN.md:46-51` defines plain-upgrade preservation vs. explicit-apply adoption (gated behind Milestone 1 and recovery tests), tracks all five stores including persistent isolated `dconf` GSettings under the existing lock, specifies staged restoration over `uninstall.sh`'s whole-file backup path that carries forward later widget-theme, icon, unrelated-key, and `gtk.css` edits (with conflict preservation on ambiguous CSS overlap), requires symlink preflighting and a 5-store surviving-selection removal guard, and covers the combined legacy Platinum + WhiteSur upgrade → adopt → switch theme & edit `gtk.css` → undo and crash-boundary sequence.
- **#151 (P2, verified):** `docs/GTK-PLAN.md:13,19,22` replaces uninstalled `adwaita-1-demo` with a minimal PyGObject zero-CSS `AdwApplication` baseline logging cold-launch and live `AdwStyleManager` state (including actual accent enum and RGBA), keeping `ffmpeg-converter-gtk` as a separate application-compatibility comparison.
- **#152 (P3, verified):** `docs/GTK-PLAN.md:25,29-42` makes Milestone 1 a standalone gate before Milestone 2, defines exact starter 1× chrome reference crops cross-checked against `dev/check-style.sh:44-56,174-181`, separates fixed-geometry pixel-exact chrome checks from natural-size clipping/focus checks, marks uncaptured states `TBD`, and specifies `kscreen-doctor` output scaling at 150%/200% (`kscreen-doctor` confirmed installed) with GTK 3 150% downsampling noted.

### Checks

- Cross-checked all six starter reference crops in `docs/GTK-PLAN.md:31-38` against `dev/check-style.sh:44-56,174-181`: 6/6 exact match.
- Verified host binaries: `/usr/bin/kscreen-doctor` and `/usr/bin/dbus-update-activation-environment` present.
- Plan review only: no runtime execution or implementation files modified.

## 2026-11-23, Codex (GPT-6) — revise plan after independent GTK audit

#148–152 fixed in the working-tree plan over edd3e81. Incorporated Gemini's backend and stylesheet controls, toolkit limits, clean Adw fixture, recovery design and separate discovery gate. Cross-checked first-dialog reference crops against dev/check-style.sh. This review covers the written criteria only; Gemini's probes were not rerun. Virtual KWin discovery and installer behavior remain unverified.

## 2026-11-23, Antigravity (Gemini 4 Neon) — independent GTK plan audit

Audited: `docs/GTK-PLAN.md` (working tree over `edd3e81`), cross-checked against `install.sh`, `uninstall.sh`, `scripts/common.sh`, `scripts/icon_prefs.py`, `dev/test-install-live.sh`, `dev/run.sh`, `dev/check-style.sh`, `tools/compare.py`, `docs/REFERENCE.md`, `docs/CAPTURES.md`, `docs/FINDINGS.md`, `reference/INDEX.tsv`, and the installed GTK 3.24.52, GTK 4.24.1, libadwaita 1.10.0, `kde-gtk-config` 6.8.3, `xdg-desktop-portal` 1.22.1, `xdg-desktop-portal-kde` 6.8.3, `xdg-desktop-portal-gtk` 1.15.3, and `ffmpeg-converter-gtk` 2.1.1-1 packages. Left `docs/GTK-PLAN.md` and all implementation files untouched; `#95` remains open.

**Verdict: HOLD Milestone 1.** Do not start the first implementation milestone until `docs/GTK-PLAN.md` addresses `#148`–`#152` (`#148` and `#152` directly block an unambiguous Milestone 1 pass/fail/blocked result; `#149`–`#151` block Milestones 2–6 and shape Milestone 1's probes).

### Verification of Codex's #144–147 against revised `docs/GTK-PLAN.md`

- **#144 (Session and portal): partially resolved — still open gaps (`#148`).** Switching to `dev/test-install-live.sh`'s private session pattern is necessary, but `dev/test-install-live.sh:37-46` never propagates `WAYLAND_DISPLAY` into the D-Bus activation environment; `/usr/share/xdg-desktop-portal/kde-portals.conf` chains `org.freedesktop.impl.portal.Settings=kde;gtk;`; `xdg-desktop-portal-kde` does not implement `contrast` (only `color-scheme` and `accent-color`), so a single working `kde` preference change masks a crashed `xdg-desktop-portal-gtk` backend as an "unavailable preference". Also `dconf-service` leaks to real `~/.config/dconf/user` if `HOME`/`XDG_CONFIG_HOME` are not exported before `dbus-run-session`, and `/usr/bin/kwin_wayland` fails with `Operation not permitted` in the AI sandbox.
- **#145 (Stylesheet precedence & libadwaita): partially resolved — still open gaps (`#148`, `#151`).** `docs/GTK-PLAN.md:9,20` still uses one marker color (cannot separate named theme `PRIORITY_THEME`, KDE/user CSS `PRIORITY_USER`, app CSS `PRIORITY_APPLICATION`, and fallback, or which setting store won). Milestone 5 (`line 13`) relies on uninstalled `adwaita-1-demo` and `ffmpeg-converter-gtk` (which embeds 12+ app CSS providers and calls `adw_style_manager_get_dark()`), so it cannot separate app-specific CSS/drawing from unmodified libadwaita behavior.
- **#146 (Preference ownership): NOT resolved (`#150`).** `docs/GTK-PLAN.md:21` requires later GTK theme and `gtk.css` edits to survive undo, which directly contradicts existing `uninstall.sh:148,272-306` whole-file restoration of `backup_config` (`scripts/common.sh:197-202`) and `scripts/icon_prefs.py:1232-1449`; omits GSettings (`org.gnome.desktop.interface gtk-theme`) from backup/tracking, omits a surviving-selection removal guard for GTK theme directories, and ignores `check_backup_links()` (`scripts/common.sh:733-747`) aborting on GTK 4 symlinks.
- **#147 (Pixel acceptance): NOT resolved — introduced an impossible check (`#149`, `#152`).** `docs/GTK-PLAN.md:22` added an explicit first-dialog requirement to match `text-selection-inactive.png`'s 1 px `#CCCCFF` hollow outline, which GTK 3.24.52 CSS cannot draw (verified empirically). It also leaves `checkbox-mixed` and focused-control capture gaps, `compare.py` size-mismatch clashes with native text metrics, Milestone 1/2 handoff conflation, and 150%/200% scaling mechanics unresolved.

### New Findings

- **#148 · P2 · open — Discovery & portal test cannot separate stylesheet layers or catch a broken secondary portal backend (`#144` / `#145` gap).**
  - *Where:* `docs/GTK-PLAN.md:9,19,20,26`; `dev/test-install-live.sh:37-46`; `/usr/share/xdg-desktop-portal/kde-portals.conf`.
  - *Evidence:* (1) `kde-portals.conf` configures `org.freedesktop.impl.portal.Settings=kde;gtk;`. Inspected binaries confirm `/usr/lib/xdg-desktop-portal-kde` exposes `org.freedesktop.appearance` `color-scheme` and `accent-color` (not `contrast`), while `/usr/lib/xdg-desktop-portal-gtk` supplies `high-contrast` via GSettings. Because `dev/test-install-live.sh` starts `dbus-run-session` before `kwin_wayland` sets `WAYLAND_DISPLAY` and never calls `dbus-update-activation-environment`, `xdg-desktop-portal-gtk` fails with `Gtk-WARNING: cannot open display:` (verified in isolated probe), letting a passing `color-scheme` check on `kde` falsely classify `contrast` as unavailable. (2) Exporting `HOME`/`XDG_CONFIG_HOME` after `dbus-run-session` caused `dconf-service` to attempt writes to `/home/pieman/.config/dconf/user` (verified; pre-exporting before `dbus-run-session` isolated writes to `$XDG_CONFIG_HOME/dconf/user`). (3) `/usr/bin/kwin_wayland` returns `Operation not permitted` in the AI sandbox. (4) A single conspicuous test color (`docs/GTK-PLAN.md:9,20`) cannot distinguish named theme (`PRIORITY_THEME` 200), KDE/user CSS (`PRIORITY_USER` 800), app CSS (`PRIORITY_APPLICATION` 600), and built-in fallback, or isolate `settings.ini` vs GSettings vs `xsettingsd`.
  - *Consequence:* Milestone 1 blocks immediately in the sandbox, risks false-negative portal classifications or host `dconf` leakage, and cannot prove which stylesheet layer or preference store won.
  - *Recommended plan correction:* Require pre-`dbus-run-session` `HOME`/`XDG_*` isolation + `dbus-update-activation-environment WAYLAND_DISPLAY XDG_CURRENT_DESKTOP QT_QPA_PLATFORM`, verify `NameHasOwner` and responses for *both* `org.freedesktop.impl.portal.desktop.kde` and `org.freedesktop.impl.portal.desktop.gtk` plus disposable `dconf` writes, use distinct per-layer marker colors/properties (named theme, user CSS, app CSS) and per-store isolation (`settings.ini` vs GSettings vs `kded6`), and document a sandbox-vs-user-terminal split (Broadway/offscreen checks in sandbox; virtual KWin in user's terminal).

- **#149 · P2 · open — Plan requires CSS-unachievable visual behaviors, including an impossible first-dialog check (`#147` regression).**
  - *Where:* `docs/GTK-PLAN.md:10-12,22`; `docs/REFERENCE.md:146-150,157,164-165,203-223`.
  - *Evidence (empirically verified via `broadwayd`/`gtk4-broadwayd` + `Gtk.CssProvider` on installed GTK 3.24.52 and GTK 4.24.1):*
    - **Inactive text selection outline (`text-selection-inactive.png`, 1 px `#CCCCFF` hollow rectangle on white):** GTK 3.24.52 `GtkEntry` and `GtkTextView` paint `background-color` (`#00ffff` positive control = `True`) and `color` on `selection`/`selection:backdrop` but completely ignore `border`, `outline`, and `box-shadow` (all `False`). GTK 4.24.1 `GtkTextView` also ignores all three (`False`/`False`/`False`; only GTK 4 `GtkEntry > text > selection` paints `box-shadow: inset`). Also `:backdrop` requires real window deactivation (second window), not intra-dialog Tab focus.
    - **Scrollbar arrows & overlay scrolling:** GTK 4.24.1 removed scrollbar steppers (`GtkScrollbar` has only `scrollbar > range > trough > slider`; `-GtkScrollbar-has-backward-stepper` throws parser error `No property named "-GtkScrollbar-has-backward-stepper"`). GTK 3.24.52 parses Smart Scrolling stepper properties cleanly, but CSS cannot disable `gtk-overlay-scrolling` or make `GtkScrolledWindow` reserve a 16 px layout gutter while overlay scrolling is enabled.
    - **High contrast:** GTK 3.24.52 rejects `@media (prefers-contrast: more)` with `GLib.GError: unknown @ rule (1)` (GTK 3 high contrast switches `gtk-theme-name` to `HighContrast`), whereas GTK 4.24.1 accepts `@media (prefers-contrast: more)` and requires explicit HC rules inside any named theme.
    - **CSD header bars:** CSS cannot set window button order (`gtk-decoration-layout`), condense/drop narrow titles (`docs/FINDINGS.md:48-78`), or fit 22 px 12-row pinstripes around arbitrary 38–46 px GTK headerbar widgets; `AdwHeaderBar` ignores named themes (`Adw.init()` forces `gtk-theme-name=Adwaita-empty`).
  - *Consequence:* Milestone 2 fails deterministically on `text-selection-inactive.png`, and Milestones 3–5 lack upfront platform-limitation boundaries for GTK 4 scrollbar arrows, GTK 3 overlay gutters, GTK 3/4 high-contrast differences, and CSD headerbars.
  - *Recommended plan correction:* Remove `text-selection-inactive.png` outline matching from GTK 3 / GTK 4 `GtkTextView` acceptance (verify muted `:backdrop` selection via real window deactivation, and optional inset shadow on GTK 4 `GtkEntry` only), and state GTK 4's missing scrollbar steppers, GTK 3's overlay-scrolling gutter limit, GTK 3 vs GTK 4 high-contrast hooks, and CSD headerbar limits upfront as documented limitations.

- **#150 · P2 · open — Install/undo ownership contract contradicts existing `uninstall.sh` whole-file restore and omits GSettings, symlinks, and a GTK-theme surviving-selection guard (`#146` unresolved).**
  - *Where:* `docs/GTK-PLAN.md:14,20,21`; `install.sh:180,396-412`; `scripts/common.sh:197-202,733-747`; `uninstall.sh:148,236-306,415-527`; `scripts/icon_prefs.py:1232-1449`.
  - *Evidence (code trace + isolated `kded6` probe):* Starting from the current committed Platinum + WhiteSur Lavender install (`$backup` with `TAKEN=apply` containing whole-file `gtk-3.0/*`, `gtk-4.0/*`, `xsettingsd/xsettingsd.conf`, `.gtkrc-2.0`; `$icon_adoption` covering only icon keys): (1) `org.kde.GtkConfig.setGtkTheme` writes `gtk-3.0/settings.ini`, `gtk-4.0/settings.ini`, `.gtkrc-2.0`, `xsettingsd/xsettingsd.conf`, AND GSettings `org.gnome.desktop.interface gtk-theme` in `$XDG_CONFIG_HOME/dconf/user` (not in `backup_config`). (2) If the user later switches GTK theme (e.g. `Adwaita`) and edits `gtk-3.0/gtk.css`/`gtk-4.0/gtk.css`, then runs `uninstall.sh`, `uninstall.sh:148` takes the `$taken == apply` restore branch, `icon_prefs.py prepare-restore` only overlays pre-adoption icon keys, and `uninstall.sh:272-306` **overwrites `settings.ini`/`.gtkrc-2.0`/`xsettingsd.conf` and overwrites or `rm -rf`s `gtk.css` from `$backup`**, wiping the user's later GTK theme and `gtk.css` edits live (only archiving to `$keep/current`) while leaving GSettings diverged. (3) `check_backup_links()` (`scripts/common.sh:733-747`) aborts `install.sh` on any symlink in `gtk-4.0/gtk.css` or `gtk-4.0/assets`. (4) `docs/GTK-PLAN.md` omits plain-upgrade adoption policy, a surviving-selection removal guard for Platinum's GTK theme directory across all 5 stores (unlike wallpapers/cursors/icons), and interruption boundaries under real `dconf`.
  - *Consequence:* Literal execution of `docs/GTK-PLAN.md:21` clashes with existing `uninstall.sh`, risks clobbering user `gtk.css` edits and later GTK theme choices or causing GSettings split-brain / dangling `gtk-theme-name=Platinum` after uninstall, and aborts on GTK 4 symlinks.
  - *Recommended plan correction:* Define explicit per-file/per-key survival vs rollback rules for GTK configs on undo (preserving later user `gtk-theme-name`, `gtk.css` edits, unrelated GTK keys, and GSettings `gtk-theme`, while reverting Platinum-owned `gtk-theme-name` and KDE-generated `colors.css`/imports), add a durable GTK-theme transaction + 5-store surviving-selection guard (INI ×2, `.gtkrc-2.0`, `xsettingsd`, GSettings), specify plain-upgrade adoption and `check_backup_links` symlink handling, and add the combined legacy Platinum+WhiteSur → adopt GTK → change theme & edit `gtk.css` → undo test plus crash-boundary checks under isolated `dconf`.

- **#151 · P2 · open — Libadwaita tests depend on uninstalled `adwaita-1-demo` and cannot separate `ffmpeg-converter-gtk` app CSS from toolkit behavior (`#145` gap).**
  - *Where:* `docs/GTK-PLAN.md:13,20`; host `/usr/bin/ffmpeg-converter-gtk` (v2.1.1-1); `/usr/include/libadwaita-1/adw-accent-color.h`.
  - *Evidence:* `adwaita-1-demo` (`libadwaita-demos`) and `gtk3-demo` (`gtk3-demos`) are not installed on this host (only `gtk4-demo` and `ffmpeg-converter-gtk` exist). Binary inspection of `/usr/bin/ffmpeg-converter-gtk` shows 12+ embedded `GtkCssProvider` blocks (`.path-breadcrumb`, `.console-filter-btn`, `.status-area-*`, `.waveform-frame`, `.transport-bar`, etc.) referencing legacy `@window_bg_color`/`@accent_color`/`@card_bg_color`/`alpha()`/`mix()` plus direct `adw_style_manager_get_dark()` calls. Header inspection confirms `AdwAccentColor` in libadwaita 1.10.0 is limited to 9 discrete enum colors (`blue`, `teal`, `green`, `yellow`, `orange`, `red`, `pink`, `purple`, `slate`), so exact Lavender cannot reach unmodified libadwaita apps via the portal; our Broadway probe also verified `Adw.init()` forces `gtk-theme-name=Adwaita-empty` while still applying `$XDG_CONFIG_HOME/gtk-4.0/gtk.css` at `PRIORITY_USER` (800).
  - *Consequence:* Milestone 5 cannot run `adwaita-1-demo` without installing packages (`AGENTS.md`), and testing `ffmpeg-converter-gtk` alone conflates app-specific CSS/drawing with libadwaita toolkit behavior across KDE select/apply/reapply.
  - *Recommended plan correction:* Replace `adwaita-1-demo` with a minimal project-owned, zero-custom-CSS `AdwApplication` fixture (using installed `python-gobject` 3.58.1 + `libadwaita` 1.10.0) that logs `AdwStyleManager` and `GtkSettings` state on cold launch and live D-Bus changes across `install.sh --apply` → `setGtkTheme` → reapply, then compare `ffmpeg-converter-gtk` side by side against that clean baseline.

- **#152 · P3 · open — First handoff blurs Milestones 1–2, cites uncaptured reference states, and leaves crop-size and 150%/200% scaling mechanics undefined (`#147` gap).**
  - *Where:* `docs/GTK-PLAN.md:9,10,15,22,26`; `docs/CAPTURES.md:205`; `dev/check-style.sh:34-58,168-181`; `tools/compare.py:132-133`; `dev/run.sh:117`; `dev/test-install-live.sh:44`.
  - *Evidence:* (1) `docs/GTK-PLAN.md:26` bundles Milestone 1 (discovery + baselines) and Milestone 2 (measured GTK 3 dialog) into one first deliverable instead of gating Milestone 2 on Milestone 1. (2) `docs/CAPTURES.md:205` confirms `checkbox-mixed` is uncaptured, and keyboard-focused push button/checkbox/radio, disabled default button, pressed-on checkbox/radio, and disabled entry are also uncaptured in `reference/`. (3) `tools/compare.py:132-133` aborts when `ref.size != ours.size`, clashing with Milestone 2's native-text-metrics rule (`line 10`) unless chrome edge-band/fixed-size fixtures are separated from natural-size clipping checks (as in `dev/check-style.sh`). (4) No GTK screenshot/widget-crop harness exists in `dev/`, `dev/run.sh` only sets `QT_SCALE_FACTOR`, `GDK_SCALE` is integer-only (no `1.5`), and GTK 3 lacks `wp-fractional-scale-v1` (2× downscaled by KWin at 150%).
  - *Consequence:* Another agent cannot cleanly gate Milestone 1 or execute Milestone 2/7 comparisons without inventing ad-hoc crops, hitting `compare.py` dimension mismatches, or misconfiguring 150% scaling.
  - *Recommended plan correction:* Make Milestone 1 a standalone pass/fail/blocked gate before Milestone 2; define the exact Milestone 2 reference crop table (reusing `dev/check-style.sh`'s cursor-free edge bands and marking uncaptured states `TBD`); split fixed-size 1× chrome pixel-diff fixtures from natural-size clipping checks; and specify compositor scaling (`kwin_wayland --virtual` / `kscreen-doctor`) plus GTK 3 vs GTK 4 expectations at 150% and 200%.

### Checks

- Package & header metadata: `pkg-config` + `pacman -Q` confirmed GTK 3.24.52, GTK 4.24.1, libadwaita 1.10.0, `kde-gtk-config` 6.8.3, `xdg-desktop-portal` 1.22.1, `xdg-desktop-portal-kde` 6.8.3, `xdg-desktop-portal-gtk` 1.15.3, `python-gobject` 3.58.1, `ffmpeg-converter-gtk` 2.1.1-1; confirmed `adwaita-1-demo` and `gtk3-demo` are not installed.
- Binary/header inspection: `/usr/include/libadwaita-1/adw-{style-manager,accent-color,application}.h`, `/usr/include/gtk-4.0/gtk/{gtkscrollbar,gtkcssprovider}.h`, `/usr/share/xdg-desktop-portal/kde-portals.conf`, `/usr/lib/qt6/plugins/kf6/kded/gtkconfig.so`, `/usr/lib/xdg-desktop-portal-{kde,gtk}`, `/usr/bin/ffmpeg-converter-gtk`.
- Isolated read-only probes in `/tmp` (no live desktop or workspace writes):
  - `Gtk.CssProvider` named-theme lookup (`$XDG_DATA_HOME/themes` and `$HOME/.themes`) in GTK 3.24.52 and GTK 4.24.1 (`load_named` deprecated warning in GTK 4, both load).
  - `Gtk.CssProvider` parser checks: GTK 4 rejects `-GtkScrollbar-has-backward-stepper`; GTK 3 parses Smart Scrolling stepper properties and `:focus-visible` cleanly but rejects `@media (prefers-contrast: more)` (`unknown @ rule`); GTK 4 parses `:focus-visible` and `@media (prefers-contrast: more)` cleanly.
  - `broadwayd --unixsocket` / `gtk4-broadwayd --unixsocket` rendering probes: verified GTK 3 `settings.ini` named theme (`#123456`), plain GTK 4 `settings.ini` named theme (`#654321`), `Adw.init()` forcing `gtk-theme-name=Adwaita-empty` (`#FAFAFB`) while loading `$XDG_CONFIG_HOME/gtk-4.0/gtk.css` (`#AA2288`); verified with cyan positive control that GTK 3 `GtkEntry`/`GtkTextView` and GTK 4 `GtkTextView` ignore `border`/`outline`/`box-shadow` on `selection` (only GTK 4 `GtkEntry` renders `box-shadow: inset`).
  - Isolated `dbus-run-session` + `kded6` (`QT_QPA_PLATFORM=offscreen`): verified `org.kde.GtkConfig.setGtkTheme` writes `gtk-3.0/settings.ini`, `gtk-4.0/settings.ini`, `.gtkrc-2.0`, `xsettingsd/xsettingsd.conf`, and GSettings `org.gnome.desktop.interface gtk-theme` (in `$XDG_CONFIG_HOME/dconf/user` when `HOME`/`XDG_CONFIG_HOME` are pre-exported); verified `xdg-desktop-portal-gtk` fails with `cannot open display` without `WAYLAND_DISPLAY` in D-Bus activation env; verified `/usr/bin/kwin_wayland` returns `Operation not permitted` in the sandbox.

### Limits

- Plan review only: no GTK theme files, fixtures, or installer code changed, and no full regression suites run.
- Live virtual KWin + `xdg-desktop-portal-kde` Wayland activation (with `dbus-update-activation-environment WAYLAND_DISPLAY`) and live `ffmpeg-converter-gtk` rendering could not be executed inside the sandbox (`kwin_wayland: Operation not permitted`) and remain predictions to verify in the user's terminal during Milestone 1.

## 2026-11-23, Codex (GPT-6) — GTK implementation plan review

Scope: working-tree docs/GTK-PLAN.md over edd3e81. Static review against the local toolkit metadata, sandbox, reference measurements and undo code.

- **#144 P2, fixed (working-tree plan).** Fresh XDG directories alone leave the session bus/runtime ambiguous. A missing Settings portal could look like an unsupported desktop preference. Require the private live-install harness pattern and a working portal control before interpreting results.
- **#145 P2, fixed (working-tree plan).** The plan tested named theme discovery and libadwaita appearance independently. KDE can rewrite GTK 4 user CSS (FINDINGS.md); require a shared-config comparison and check libadwaita after normal theme selection and reapplication.
- **#146 P2, fixed (working-tree plan).** Unconditional byte restoration and keeping later user edits conflict for a modified file. Distinguish untouched and edited undo cases, inventory the actual selection stores, and cover legacy adoption. scripts/icon_prefs.py already handles gtk-icon-theme-name, a different preference from gtk-theme-name.
- **#147 P3, fixed (working-tree plan).** The initial dialog comparison lacked state-specific pass criteria and deferred a repeatable check until release. Add reference crops, zero-difference checks for exact regions and separately documented gaps starting with the first dialog.

Checks: pkg-config confirmed GTK 3.24.52, GTK 4.24.1 and libadwaita 1.10.0. Inspected dev/test-install-live.sh isolation, the installed KDE portal routing configuration, GTK 4 CSS provider metadata, scripts/common.sh backup scope, scripts/icon_prefs.py ownership checks and tools/compare.py diff exit behavior. No theme implementation or GUI execution in this review.

## 2026-11-23, Codex (GPT-6) — user completed plain live reinstall

The user's terminal showed the working-tree installer reaching Done with no inline cache override and all three GTK icon caches created. Platinum was already active. The user previously removed the stale KDE marker manually. The user's live kreadconfig6 query returned WhiteSur-lavender. The user visually approved the desktop appearance after the reinstall. The Lavender reinstall checkpoint is complete.

## 2026-11-23, Codex (GPT-6) — user terminal verification of the #142/#143 working tree

Reviewed the user's terminal results for the working tree based on `4fe0894` and confirmed the 40-pass summary in `dev/build/test-home-live/result.log`. No new findings.

- `dev/check-plasma.sh` passed 19/19 with zero differing pixels in the sampled menu bar and dock regions, including bar ends and dividers at 32, 34, 38 and 40 px.
- `dev/test-install-live.sh` passed 40/40 in two-screen nested Plasma. Applying Platinum selected WhiteSur-lavender through KDE's effective configuration. Updating succeeded. Undo restored both panels, their widgets, both wallpapers and the checked configuration and GTK files byte for byte.
- The user's post-login appearance check on the real desktop remains pending. These suites do not exercise the compact slider thumbs in #95, which remains open.

## 2026-11-23, Codex (GPT-6) — independent review of #142 and #143

Reviewed the finished working tree on `4fe0894`. No blocking findings for the user's plain reinstall.

- **#142 verified.** In two disposable install cycles the archived `4fe0894` installer itself produced the stale marker. KDE's real cascade returned an empty selection. The new dry run previewed repair and preserved the file checksum. Plain update selected inherited Lavender, kept a sibling key and mode 0600, and preserved a later explicit Adwaita on repeat update. Undo restored explicit Breeze. Direct undo from the second stale installation also restored Breeze. Fresh installation and repeated update both resolved to Lavender. Used prebuilt test assets and no session bus.
- **#143 verified from the completed end-to-end run.** Inspected the test environment and install, offline-update, undo and refusal logs (254–256 and err-143-*). With XDG_CACHE_HOME unset the linked cache supplied the build even on update with an unavailable remote. Independently verified the retained cache HEAD against the full reviewed pin and checked its objects with git fsck. The restored disposable configuration resolved to breeze. This sandbox maps system-owned ancestors to UID 65534, so its separate cache run stopped at the ownership check.
- Nested Plasma suites on this revision and the user's post-login appearance remain pending. No visual equivalence claim. #95 stays open.

## 2026-11-23, Antigravity (Gemini 4 Neon) — fixes for first-live-install findings #142 and #143

Fixed both `#142` and `#143` (plus an `XDG_CONFIG_DIRS` sandbox leak in `dev/run.sh` exposed by the live `kdedefaults` install) in the working tree on top of `4fe0894` (uncommitted). Live desktop, `~/.local/share/icons`, and `../WhiteSur-icon-theme` (`73d8040da51a9ed74e47c7366e7e9ff437601a5c`) untouched.

### Fixes verified

- **#142 (P1) — Never leave `Theme[$d]` when deleting KDE icon overrides; repair existing installs; test with real `XDG_CONFIG_DIRS` cascade:**
  - Replaced `kwriteconfig6 --delete` in `kde_delete_key` (`scripts/icon_prefs.py`) with an atomic mode/ACL-preserving INI editor that removes both `Key=...` and any KConfig `Key[$d]` delete markers (and drops emptied `[group]` headers), so selecting or restoring an inherited KDE icon theme never writes `Theme[$d]`.
  - Isolated single-layer `kreadconfig6`/`kwriteconfig6` calls in `kde_key_state` and `kde_set_key` with `XDG_CONFIG_DIRS=/nonexistent` so single-layer reads never pull cascaded values and `kde_set_key` never elides an explicit key that happens to equal `kdedefaults/kdeglobals`.
  - Updated `kde_key_state`, `read_all_current_prefs`, `cmd_effective_kde`, `cmd_apply_tx`, `cmd_prepare_restore`, and `install.sh --apply` (`clear-deleted-marker`) to detect and repair an existing install that already carries the stale `Theme[$d]` marker: plain `./install.sh` (`phase=="selected"`), `./install.sh --dry-run` preview, `./install.sh --apply`, and direct `./uninstall.sh` all cleanly remove the stale `Theme[$d]` marker while preserving other `[Icons]` keys (e.g. `ForceFontDPI=96`) and `0600` permissions.
  - Switched `dev/test-install.sh` and `dev/test-install-live.sh` to run under the real Plasma `XDG_CONFIG_DIRS=$config/kdedefaults:/etc/xdg` cascade and read the effective KDE icon theme via a single cascaded `kreadconfig6 --file kdeglobals --group Icons --key Theme` call. Added exact regressions `#142a` (plain active-Platinum select), `#142b` (restoring inherited `breeze` over legacy explicit backup), and `#142c` (repairing an existing install with stale `Theme[$d]` via `--dry-run`, plain update, `--apply`, and direct undo).
- **#143 (P2) — Allow normal user-owned symlinked `~/.cache` while refusing unsafe or foreign-owned paths:**
  - Updated `icons/fetch-whitesur.sh` to walk and canonicalize `cache_dir` hop-by-hop: allows safe user-owned (or root-owned system) ancestor symlinks (such as `~/.cache -> /mnt/storage0/local/cache`) whose resolved target directory and deepest existing parent are owned by the current user and not world-writable, while still strictly refusing a symlinked cache leaf (`WhiteSur-icon-theme`), dangling or looping symlinks, non-directory targets, symlinks inside world-writable directories, world-writable (`0777` / `/tmp`) directories, and foreign-owned symlinks or targets (`/etc`).
  - Updated `icons/build-whitesur-lavender.sh` to canonicalize `$upstream` via `os.path.realpath` before `git rev-parse --absolute-git-dir` verification so building directly from a cache path traversing a symlinked `~/.cache` succeeds.
  - Added 6 unit/security checks in `dev/test_icons_phase1.py` and an end-to-end real-source `install.sh` test in `dev/test-install.sh` (with `XDG_CACHE_HOME` unset and `$home/.cache` symlinked to a user-owned storage directory, plus world-writable and `/etc` rejection checks).
- **Sandbox isolation follow-up (`dev/run.sh`):** Exported `XDG_CONFIG_DIRS=/etc/xdg` in `dev/run.sh` after borrowing user fonts so the live desktop's `~/.config/kdedefaults` (now selecting `WhiteSur-lavender`) cannot leak into sandboxed `dev/check-quick.sh` / `dev/check-style.sh` runs.

### Verification results and limits

- `dev/test_icons_phase1.py`: **80/80 passed** (+6 `#143` symlinked-cache and unsafe/foreign-path checks).
- `dev/test-install.sh`: **702/702 passed** (+25 `#142a`/`#142b`/`#142c`/`#143` checks, entire suite running with real `XDG_CONFIG_DIRS=$config/kdedefaults:/etc/xdg`).
- `dev/check-style.sh`: **135/135 pixel exact**.
- `dev/check-quick.sh`: **29/29 passed**.
- **Limits (not runnable in this sandbox):** `dev/check-plasma.sh` and `dev/test-install-live.sh` require nested KWin/Wayland outside the sandbox and must be run from the user's terminal; live desktop re-install/repair awaits the user.

## 2026-11-23, Claude (Opus 5.5) — first live Lavender install

- **#142 · P1 · open.** `scripts/icon_prefs.py:220` uses `kwriteconfig6 --delete`, which leaves `Theme[$d]` in `~/.config/kdeglobals`. With `XDG_CONFIG_DIRS=~/.config/kdedefaults:/etc/xdg`, that marker hides `Theme=WhiteSur-lavender` in `kdedefaults/kdeglobals`, so KDE reads an empty icon theme. Confirmed on the live install and in a scratch config: reader result was empty with the marker and `WhiteSur-lavender` after removing that line. Layer-by-layer checks missed it. Tests must read the effective value with the real `XDG_CONFIG_DIRS` cascade.
- **#143 · P2 · open.** `icons/fetch-whitesur.sh` refuses a normal user-owned symlinked `~/.cache`. The live install needed `XDG_CACHE_HOME=/mnt/storage0/local/cache`.
- GTK 3, GTK 4, xsettingsd, all three theme caches, private GTK modes, and the `selected` transaction phase were correct on the live install.

## 2026-11-23, Codex (GPT-6) — final verification of WhiteSur #127, #131 and #139–141

**No blockers in the five original reproductions or the requested upgrade path.** Tested the working tree based on `8b5c251` in disposable homes. The 50 assertions added for these five findings also passed. The full-source runs and process-kill checks below were independent of those assertions.

| Finding | Working-tree location | Result of the original reproduction |
|---|---|---|
| #127 · verified | `scripts/icon_prefs.py:506`, `scripts/icon_prefs.py:544` | With full-size themes installed and Lavender selected, an outside copy containing only the genuine index made undo exit 1. GTK 3 still resolved both `folder` and `folder-documents` to the same managed Lavender SVGs. Also repeated the earlier case with an outside copy whose `apps/` linked back into the base. Its Firefox artwork survived. Switching to Breeze allowed removal in both cases. |
| #131 · verified | `scripts/icon_prefs.py:1170` | The committed backup held GTK 3 and GTK 4 settings at 0644. Both were 0600 at adoption and stayed 0600 after full install, update, undo and repeated undo. Both KDE key arrangements passed. The focused suite also covered a backed-up GTK key already equal to Breeze. |
| #139 · verified | `install.sh:352`, `install.sh:359` | Killed the upgrade immediately before the first journal save using prebuilt assets. The throwaway home matched its snapshot, including the installed global theme and manifest. Retrying install selected Lavender and undo restored Breeze. Killed another run at the first target publication. Capture was already durable and direct undo restored Breeze across KDE and GTK. |
| #140 · verified | `install.sh:161`, `uninstall.sh:223`, `uninstall.sh:698` | Killed undo after GTK 3 publication, after saving `restored`, and after archiving the journal with the manifest still present. At all three stops, plain install exited 1 and the throwaway home's contents, paths, link targets and modes matched their pre-retry snapshot. Resuming uninstall restored Breeze and retired the record and marker. The focused suite also confirmed a subsequent fresh install had a new restore decision. |
| #141 · verified | `install.sh:429`, `scripts/icon_prefs.py:813` | Killed install just after saving `captured` and just after saving `selecting`. Switched the global theme and icons to Breeze before retry. Both retries kept Breeze and recorded `skipped`. In the partial-write regression, retry kept a later explicit KDE Adwaita choice and rolled the transaction's GTK 3 change back to Breeze. |

**Normal path.** The committed installer created genuine format-4 records and backups with Papirus-Dark. Tested both the picker-activated install-only backup and a previously promoted backup. Each home started the upgrade on Platinum with Breeze icons, no WhiteSur directories and both GTK settings files at 0600. Plain install from a source tree without `.git` fetched `73d8040da51a9ed74e47c7366e7e9ff437601a5c` into an empty cache from the read-only local Git remote. It built and installed the base, light and dark themes with their caches and folder artwork, then selected Lavender in KDE and all four GTK settings. Panel layout, wallpaper, cursor, KWin, plasmashell, and the seeded non-icon KDE and GTK values matched their starting values. A full update with the remote unavailable kept the later Adwaita choice and the original journal. Undo and repeated undo restored Breeze in GTK 2, 3, 4 and xsettingsd, restored the original explicit or inherited KDE key with the other key absent, preserved both 0600 modes, and removed the trio and manifest.

**Non-blocking recovery detail.** If the process dies before the very first capture, direct uninstall still undoes the *committed* installation. It restored its historical GTK Papirus-Dark and inherited KDE Adwaita in both the interrupted home and an untouched control. At that point the upgrade had made no installed-file or selection change. Retrying plain install first, then undoing it, restored the pre-upgrade Breeze settings.

**Limits.** Git fetch used local transport with network access off. Live HTTPS and running-desktop notification delivery were outside this run. The sandbox rejected the suite's named-user ACL setup, so only permission bits were independently verified here. The user reports `check-plasma` 19/19 with zero differing pixels and `test-install-live` 40/40 on this tree.

**Verdict — SAFE TO RUN install.sh**

## 2026-11-23, Antigravity (Gemini 4 Neon) — fixes for WhiteSur #127, #131, #139, #140, and #141

Fixed only the five open findings from Codex's targeted verification (`#127`, `#131`, `#139`, `#140`, `#141`) in the existing single durable icon-selection transaction (`$state/icon-adoption` in `scripts/icon_prefs.py`, `scripts/common.sh`, `install.sh`, `uninstall.sh`) with no unrelated refactoring or scope expansion. Working tree remains uncommitted; `~/.local/share/icons`, the live desktop, and `../WhiteSur-icon-theme` (`73d8040da51a9ed74e47c7366e7e9ff437601a5c`) are untouched.

### Fixes verified

- **#139 (P1) — Capture under install lock before first target or manifest mutation:** Moved `icons_already_tracked` and `icon_prefs.py capture` in `install.sh` to execute under `take_lock` immediately before `remove_passthrough` and the first `place_file` (`platinumstyle.so`). Added exact reproduction in `dev/test-install.sh`: a failed capture from a committed `HEAD 8b5c251` picker-activated `TAKEN=install` state leaves `look-and-feel` and `$manifest` untouched, and a failure on the very first target (`platinumstyle.so`) already has `$state/icon-adoption` durably captured so direct undo restores KDE `breeze` (with no stale `Adwaita`) and GTK `breeze` (with no `Papirus-Dark`).
- **#140 (P1) — Refuse install during any unfinished undo:** Added `$state/uninstall-in-progress` (`scripts/common.sh`, `uninstall.sh`) written before Section 1 config restoration and Section 2 package removal and retained through backup archival, `$icon_adoption` archival, package removal, and manifest retirement until final zero-remainder cleanup. Added `read-tx-status` in `scripts/icon_prefs.py` and `check_unfinished_uninstall` in `install.sh` (checked before fetch and again under `take_lock`) to refuse cleanly without changing anything whenever `$uninstall_marker`, `$restore_decision_file`, `phase in ("restoring", "restored")`, or `restore_decision == "restore_backup"` is present. Added exact reproductions in `dev/test-install.sh` across all three crash boundaries (`#140a` mid-restore `phase=restoring`, `#140b` after `phase=restored` before archival, `#140c` real mid-Section-2 `rm` abort after backup and journal archival while manifest + marker remain), confirming install refuses at every boundary, resuming uninstall completes cleanly, and a subsequent fresh install starts a new transaction (`restore_decision=none`) and selects `WhiteSur-lavender`.
- **#141 (P2) — Re-check active global theme before resuming pending selection:** `install.sh` re-reads `active=$(active_lnf)` before `icon_prefs.py apply-tx` and passes `--active-lnf "$active" --lnf-id "$lnf_id"`. When `phase in ("captured", "selecting")` and `active_lnf != lnf_id`, `apply-tx` cancels stale intent, persists `phase="skipped"` with `intended=None`, and (when `phase == "selecting"`) rolls back only keys still holding this transaction's partial `intended` value while preserving any later user choice. Added exact reproductions in `dev/test-install.sh` for both `phase=captured` (`#141a`, switched to Breeze + `breeze`) and `phase=selecting` (`#141b`, partial KDE/GTK 3 Lavender switched to Breeze + KDE `Adwaita`: KDE keeps `Adwaita`, partial GTK 3 rolls back to `breeze`, GTK 4 stays `breeze`, `phase=skipped`).
- **#127 (P1) — Require complete advertised artwork for outside copies:** Updated `cand_is_independent_and_complete` in `scripts/icon_prefs.py` so when `outside_only=True` (authorizing deletion of managed packages), every directory listed in `Directories` of both the outside candidate's `index.theme` and the managed package's reference `index.theme` must actually exist on disk, resolve outside `forbidden_roots`, and contain at least one readable `.svg`/`.png` artwork file resolving outside `forbidden_roots` (while still rejecting any symlink inside `Directories`/`ScaledDirectories` pointing into `forbidden_roots`). Verified empirically that built `WhiteSur-lavender*` themes have 43/43 populated `Directories`, and added an exact real-size reproduction in `dev/test-install.sh` where `~/.icons/WhiteSur-lavender/index.theme` alone (zero artwork dirs) is rejected by `uninstall.sh` with the managed base and its Lavender `folder.svg` kept intact.
- **#131 (P2) — Capture and restore pre-adoption modes and POSIX ACLs regardless of legacy backup permissions:** `read_all_current_prefs` in `scripts/icon_prefs.py` now captures mode bits and serialized POSIX ACL xattrs (`system.posix_acl_access` / `system.posix_acl_default`) for all six config files into `$state/icon-adoption`. `apply_file_perms` also strips stale ACLs when the captured file had none, and `prepare-restore` (`apply_captured_perms_if_needed`) stages and restores captured pre-adoption modes/ACLs onto restored legacy backup files even when the backed-up icon key already matches the intended value. Added exact reproduction in `dev/test-install.sh` from a genuine `HEAD 8b5c251` `0644` backup (with a legacy ACL on `gtk-4.0/settings.ini` and `gtk-4.0` already matching `breeze`) upgraded from pre-adoption `0600` files (with a custom pre-adoption ACL on `xsettingsd.conf`), confirming upgrade, update, undo, and repeated undo preserve `0600`, retain the pre-adoption ACL, and strip the stale legacy ACL.

### Verification results and limits

- `dev/test_icons_phase1.py`: **74/74 passed** (disposable `/tmp` only).
- `dev/test-install.sh`: **677/677 passed** (+50 new assertions covering exact reproductions of `#127`, `#131`, `#139`, `#140` at all 3 boundaries, and `#141` in both `captured` and `selecting` phases).
- `dev/check-style.sh`: **135/135 pixel exact**.
- `dev/check-quick.sh`: **29/29 passed**.
- **Limits (not runnable in this sandbox):** `dev/check-plasma.sh` and `dev/test-install-live.sh` require nested KWin/Wayland outside the sandbox and must be run from the user's terminal; live HTTPS fetch, running-desktop GTK/KDE sync notifications, and live desktop install/review await the user.

## 2026-11-23, Codex (GPT-6) — targeted verification of WhiteSur #124–138

**Hold the live install.** The full-size upgrade and update passed. Ordinary undo restored both KDE layers and the GTK icon choices, but widened private GTK files when their legacy backup had broader permissions. Two recovery paths can also discard a later choice or restore the older Papirus-Dark. This section covers the uncommitted tree based on `8b5c251`.

### Confirmed blockers

| Finding | File and line | Reproduction and result | Suggested fix |
|---|---|---|---|
| **#139 · P1 · Legacy upgrade changes installed files before saving the icon preferences** | `install.sh:293`, `install.sh:315`, `install.sh:364`, `scripts/icon_prefs.py:666` | Killed the upgrade immediately before the first journal save. The installed global theme already contained the new Lavender default. The committed install-only backup still contained Papirus-Dark, the active desktop still selected Breeze, and no adoption journal existed. Direct undo exited 0 and put Papirus-Dark into GTK 2, 3, 4 and xsettingsd. It also left the backup's inherited Adwaita beneath explicit KDE Breeze. | Capture the selection and legacy-backup decision under the install lock before the first change to installed targets or their record. Exercise a failed capture and direct undo from the committed picker-activated state. |
| **#140 · P1 · A new install can proceed inside an unfinished undo** | `install.sh:325`, `install.sh:393`, `scripts/icon_prefs.py:680`, `uninstall.sh:148`, `uninstall.sh:333`, `uninstall.sh:337` | Killed undo after the merged GTK 3 file was published. KDE and GTK 3 selected Breeze, while GTK 4, GTK 2 and xsettingsd still selected Lavender. Plain install exited 0 with that split and phase `restoring`. In a second run, killed undo after phase `restored` was saved and before the journal was archived. Plain install created a new `TAKEN=install` backup carrying the old restore decision. After choosing Adwaita and changing the panel setting from 42 to 77 on the inactive Platinum installation, undo exited 0 and reverted both edits to Breeze and 42. Immediately after journal archival there is another gap: with the old manifest still present and Platinum reactivated, plain install exited 0 with Breeze and no adoption record. | Retain an uninstall-in-progress marker through package and manifest retirement. At install entry, finish the earlier undo or refuse before writing and tell the user to resume uninstall. A new installation must start a new decision and capture its own preferences. |
| **#127 · P1 · Incomplete outside copy still permits deleting the selected artwork** | `scripts/icon_prefs.py:429`, `scripts/icon_prefs.py:433`, `scripts/icon_prefs.py:451`, `uninstall.sh:504` | The original linked-applications case is fixed. Retested with all three full managed packages and an outside base containing only a genuine copy of their base `index.theme`. KDE and GTK selected Lavender. Undo exited 0 and removed its only artwork. GTK 3 lookup for `folder` and `folder-documents` then returned a built-in image and a Breeze SVG. Both had resolved to real Lavender SVGs before undo. An absent advertised directory never fails the candidate check. | Before authorizing deletion, require the outside copy to supply the selected package's advertised artwork and resolve its dependencies independently. Keep the selected package when the other index has no usable artwork. |
| **#131 · P2 · Legacy backup permissions override the user's current 0600** | `scripts/icon_prefs.py:656`, `scripts/icon_prefs.py:903`, `scripts/icon_prefs.py:1023`, `uninstall.sh:288` | With GTK 3 and 4 private at adoption, install and update kept both at 0600. Undo and repeated undo restored the correct Breeze strings but changed both files to 0644 when the older Papirus-Dark backup was 0644. A 0600 backup passed. Crossed both backup modes with explicit and inherited KDE Breeze. The outcome followed the backup mode in every case. The existing #131 test creates the backup after setting 0600. | Capture the pre-adoption modes and applicable access ACLs. Apply them to the staged files being restored, including cases where the backed-up icon key already equals its intended value. Add a 0644-backup/0600-current regression. |
| **#141 · P2 · A pending selection overrides a later global-theme change** | `install.sh:350`, `install.sh:411`, `scripts/icon_prefs.py:680`, `scripts/icon_prefs.py:723` | Killed the process immediately after saving `captured` or `selecting`. Before retry, switched the throwaway home to the Breeze global theme and selected Breeze icons in KDE and GTK. Plain retry exited 0, left the global theme on Breeze, and switched both icon selections to Lavender. The initial active-Platinum condition is never rechecked. | Re-evaluate the active global theme before resuming selection. Cancel stale intent when the user switched away, preserving their subsequent choices and reconciling any transaction-owned partial writes. |

### Results for each original finding

| Finding | Outcome |
|---|---|
| #124 | Original failed placement plus interrupted legacy undo passed. The persisted restore decision survived replacing the global-theme config. Retry restored Breeze across KDE and GTK. The earlier, pre-capture boundary fails in #139. |
| #125 | A real full-size concurrent save survived after undo removed the base index. Undo reported the personal file. |
| #126 | With only GTK using Lavender-dark, undo retained the dark package and required base. Cleanup succeeded after changing the selection. |
| #127 | The original full outside copy with `apps/` linked into the managed base was refused for removal. Its Firefox icon survived. The incomplete-copy blocker above remains. |
| #128 | First placement failure and read-only GTK 4 both resumed successfully under active Platinum. A later distinct icon choice survived. A changed global theme during a pending selection is covered by #141. |
| #129 | Explicit Breeze with inherited Breeze, explicit Breeze with an absent inherited key, and inherited-only Breeze all restored with the recorded key presence and value. |
| #130 | After displacing the unstamped base and failing placement, direct undo restored all three full-size manual trees and their KDE/GTK Lavender selection. Relative paths, file contents and symlink targets matched the originals. |
| #131 | Private files stayed private through selection and update. Undo was conditional on the older backup mode as detailed above. |
| #132 | Killed standalone replacement after its second old-directory rename, then killed recovery during incoming-directory cleanup. A second recovery left exactly the three original marked directories. |
| #133 | Undo preview with a genuine HEAD backup lacking `kdeglobals` passed and preserved the throwaway-home snapshot. |
| #134 | Primary and linked Git worktrees both refused a stamped destination containing a staged tracked marker. The marker survived. |
| #135 | A held install lock refused a competing run. Hiding `flock` also refused the run with the existing manifest unchanged and no trio placed. |
| #136 | An empty pkg-config package directory caused plain install to fail before fetching or creating install state. The home snapshot remained identical. |
| #137 | A nonexistent TMPDIR caused local fetch to fail before creating the cache parent or temporary directory. |
| #138 | The script header and printed help describe the active-Platinum plain-install icon switch. |

### Transaction boundaries and exact desktop path

- Sent SIGKILL to the disposable installer process group immediately after each of the six real journal phase writes. Compared direct uninstall with another plain install followed by uninstall. With the global theme unchanged, `captured` and `selecting` resumed, `selected` preserved later choices, and `skipped` kept the non-Platinum selection. Direct undo and repeated undo recovered the expected icon keys in all six cases. Retrying plain install after explicitly choosing Adwaita preserved Adwaita in each of the four forward phases.
- Repeated the two recovery routes after individual config publication and immediately after backup retirement. Direct uninstall completed. Switching operations during restore produced #140. The test also covered both sides of the first journal save and both sides of its final archival.
- Created genuine format-4 records and backups with the committed installer in disposable homes. Tested the picker-activated install-only backup and the previously promoted applied backup. At adoption, both used Platinum, KDE and GTK Breeze, GTK 3 and 4 at 0600, and no WhiteSur directories. The older backups used Papirus-Dark. Their file modes were varied deliberately because the actual backup was outside the review.
- Two plain, full-source installs from no-Git project copies fetched `73d8040da51a9ed74e47c7366e7e9ff437601a5c` from the read-only local Git remote. All three directories, their caches and folder icons were present. Both runs selected Lavender. The panel layout, wallpaper selection, cursors, KWin and plasmashell settings, widget style, color setting and GTK font remained unchanged. Updates with an unreachable remote reused the cache and retained the new Adwaita choice. Undo and repeated undo removed the trio and restored the original KDE layers and all four GTK selections. The 0600 historical backup restored private modes. The 0644 historical backup reproduced #131.
- All **63/63** assertions in the targeted installer regression block passed. The independent phase, full-size upgrade and standalone recovery checks above extend that block. The user reports **19/19** Plasma with **0 differing pixels** and **40/40** live-install on this tree. Network access remained off. Running-session notification delivery, the real backup's modes and live HTTPS were outside this verification. No unrelated suites or components were reviewed.

## 2026-11-23, Antigravity (Gemini 4 Neon) — durable icon-selection transaction and fixes for #124–138

Replaced the split icon-selection recovery with one durable v3 transaction (`$state/icon-adoption` via `scripts/icon_prefs.py`) and fixed all 15 findings (`#124–138`) in the working tree (uncommitted). Full-copy + `icons/custom/` retained; nothing installed; `~/.local/share/icons`, the live desktop, and `../WhiteSur-icon-theme` (`73d8040da51a9ed74e47c7366e7e9ff437601a5c`) untouched.

### Fixes verified

- **Durable icon-selection transaction (`#124`, `#128`, `#130`):** Replaced split adoption/override logic in `install.sh`, `uninstall.sh`, `scripts/common.sh`, and `scripts/icon_prefs.py` with one fsynced v3 JSON record (`$state/icon-adoption`) storing `phase` (`captured` → `selecting` → `selected` | `skipped` | `restoring` → `restored`), `restore_decision`, `captured` KDE + GTK states, `intended` first-install values, and `preexisting` manual/absent state. Removed redundant bash icon helpers (`read_icon_theme_file`, `effective_icon_selection`, `icon_required_ids`, `icon_theme_exists_outside_data`) and post-restore patching in `uninstall.sh`.
  - **#124 (P1):** `uninstall.sh` persists `phase="restoring", restore_decision="restore_backup"` before touching any config file and merges/validates pre-adoption KDE + GTK icon keys into private staged backup copies (`icon_prefs.py prepare-restore`) before `put_back` publishes them atomically. Even mid-restore interruption never exposes `WhiteSur` or `Papirus-Dark`, and retry always resumes the restore regardless of `TAKEN=install` or the `LookAndFeelPackage` now on disk.
  - **#128 (P2):** `install.sh` resumes `icon_prefs.py apply-tx` whenever `phase in ("captured", "selecting")`, comparing each key against `captured` and `intended` so failed placement or read-only `gtk-4.0/` retries complete cleanly while preserving later user choices once `phase == "selected"`.
  - **#130 (P2):** `icon_can_restore_original` (and `cursor_can_restore_original`) now accepts an empty destination (`[[ ! -e $path && ! -L $path ]]`) in addition to `installed_unchanged`, so direct undo after a post-displacement placement failure restores both the manual trio and its KDE + GTK Lavender selection.
- **#125 (P1) — Unlink verified entries + `rmdir` only:** Removed `shutil.rmtree` from `scripts/manifest_ops.py` (`cmd_clean_dir`). Only verified recorded files/symlinks are unlinked; recorded subdirectories and the target root are removed deepest-first with `os.rmdir`, preserving and reporting any file saved concurrently during removal. Verified with a real-size concurrent-save regression (`personal-note` saved as soon as `index.theme` disappeared).
- **#126 & #127 (P1) — One unified KDE + GTK full-index dependency check:** `scripts/icon_prefs.py` uses one shared `cand_is_independent_and_complete` / `theme_is_usable` check across both restore and removal (`check-surviving`), evaluating KDE (`kdeglobals`, `kdedefaults/kdeglobals`) and all four GTK configs (`gtk-3.0/settings.ini`, `gtk-4.0/settings.ini`, `.gtkrc-2.0`, `xsettingsd/xsettingsd.conf`) and resolving every directory advertised in `index.theme` (`Directories` / `ScaledDirectories`) plus symlinks inside them against planned removals. Verified both GTK-selected `WhiteSur-lavender-dark` retention (`#126`) and rejection of an `~/.icons/WhiteSur-lavender` copy with only `apps/` linked to the managed base (`#127`).
- **#129 (P2) — Independent KDE layer restoration:** `prepare-restore` restores presence and value in `kdeglobals` and `kdedefaults/kdeglobals` independently (validating fallback visibility), so explicit `breeze` never hides stale inherited `Adwaita` from an older backup. Verified for both explicit+inherited `breeze` and explicit `breeze` + absent inherited key.
- **#131 (P2) — Preserve file modes and POSIX ACLs:** `atomic_write_text` and `kde_set_key`/`kde_delete_key` preserve existing file permissions (`0600` stays `0600`) and POSIX ACL xattrs when replacing config files, and create new settings files with `0600`. Verified across install and undo for `kdeglobals`, `gtk-3.0/settings.ini`, `gtk-4.0/settings.ini`, `.gtkrc-2.0`, and `xsettingsd/xsettingsd.conf`.
- **#132 (P2) — Recovery-interruption-safe standalone publish journal:** `icons/whitesur-lavender.py` records `existed_before` per theme ID and writes fsynced `rolled_back` state before removing private staging directories, so terminating recovery during `incoming` cleanup never deletes already-restored originals on retry. Documented the sequential-rename reader gap in `icons/README.md`.
- **#133 (P2) — Absent planned KDE files represented as `None`:** `prepare-restore --dry-run` and `check-surviving --dry-run` represent absent backup files/directories as `None` (never `Path("")` → `.`). Verified `uninstall.sh --dry-run` against a HEAD backup with `kdeglobals` in `ABSENT`.
- **#134 (P2) — Linked Git worktree protection:** `is_git_worktree` in `icons/whitesur-lavender.py` compares `git rev-parse --show-toplevel` (with `GIT_CEILING_DIRECTORIES`) against `project_real`, enforcing full git-ignore and tracked-file protections in both primary and linked (`git worktree add`) checkouts while keeping extracted source-archive support intact.
- **#135 (P2) — Mandatory `flock` (`util-linux`):** Required `flock:util-linux` unconditionally in `install.sh`, `uninstall.sh`, `scripts/common.sh` (`take_lock`), and `icons/fetch-whitesur.sh`, refusing before creating state or cache entries when `flock` is unavailable.
- **#136 (P2) — Plugin build prerequisites preflight:** Added `preflight_plugin_build` in `install.sh` (before fetching or taking the state lock when building plugins) probing `pkg-config` for `Qt6Core`/`Qt6Gui`/`Qt6Widgets` + executable `moc` (`qt6-base`), `Qt6Quick`/`Qt6Qml` (`qt6-declarative`), `KF6CoreAddons` (`kcoreaddons`), and `/usr/include/KDecoration3` + `-lkdecorations3` linkability (`kdecoration`), naming missing Arch packages with zero home footprint on failure.
- **#137 (P3) — Fetch `TMPDIR` validation and early cleanup trap:** `icons/fetch-whitesur.sh` validates `TMPDIR` before locking and installs its `EXIT` cleanup trap before creating the cache parent or `.WhiteSur-fetch.*` temp directory. Verified nonexistent `TMPDIR` leaves zero cache parent or temp entries.
- **#138 (P3) — Installer header and `--help` accuracy:** Updated `install.sh` header and `--help` output to describe the active-Platinum one-time plain-install `WhiteSur-lavender` icon switch for KDE and GTK.

### Verification results and limits

- `dev/test_icons_phase1.py`: **74/74 passed** (disposable `/tmp` only; adds `#132` interrupted recovery cleanup, `#134` linked worktree protection, and `#137` bad `TMPDIR` zero-footprint checks).
- `dev/test-install.sh`: **627/627 passed** (adds full regression coverage for `#124–131`, `#133`, `#135`, `#136`, `#138`, plus uninterrupted active-Platinum plain-install auto-select and undo).
- `dev/check-style.sh`: **135/135 pixel exact**.
- `dev/check-quick.sh`: **29/29 passed**.
- **Limits (not runnable in this sandbox):** `dev/check-plasma.sh` and `dev/test-install-live.sh` require nested KWin/Wayland outside the sandbox and must be run from the user's terminal; live HTTPS fetch, running-desktop GTK/KDE sync notifications, and live desktop install/review await the user.

## 2026-11-23, Claude (Opus 5.5) — triage of findings #124–138

Read-only triage. No code changed, nothing installed, live desktop untouched. Astra's fault-injection results were accepted and not re-run. Keep holding the live install. #124, #128, and #130 share one root cause: icon selection recovery is spread across several records and phases. Fix them with one small durable icon-selection transaction instead of adding more boundary-specific cases. After that round, use targeted verification of #124–138 and the uninterrupted path rather than another open-ended audit.

## 2026-11-23, Codex (GPT-6) — WhiteSur Lavender upgrade from the committed installer

**Hold the live install.** With Platinum active, Breeze selected and no WhiteSur directories, the uninterrupted upgrade worked. A retry can report success with an incomplete selection. An interrupted undo can expose the older GTK setting and, on one legacy-record path, leave it there permanently. The following findings are open against the working tree based on `8b5c251`.

### Confirmed findings, ranked by severity

| Finding | File and line | Failure and how it was confirmed | Suggested fix |
|---|---|---|---|
| **#124 · P1 · Interrupted undo can retire the backup with the wrong preferences active** | `uninstall.sh:147`, `:249`, `:275`, `:309`; `install.sh:335`, `:349` | Made a genuine HEAD plain-install backup containing KDE `WhiteSur` and GTK `Papirus-Dark`. Activated Platinum, selected Breeze and left all three icon paths absent. Failed the upgrade's first icon placement, then stopped undo at the preference helper after it had copied the old settings back. Both records still existed. Retry saw the old global theme and `TAKEN=install`, archived the backup as unused and exited 0 with missing `WhiteSur` in KDE and `Papirus-Dark` in all four GTK settings files. With a completed upgrade and `TAKEN=apply`, the same stop exposed the same wrong settings until the next undo, which did repair them. | Persist the decision to restore before copying the first file. Resume that decision independent of the global theme now on disk. Merge and validate the captured icon keys in staged backup copies before publishing them. Exercise both legacy states with stops before and during preference restoration. |
| **#125 · P1 · Undo deletes a new personal file during removal** | `scripts/manifest_ops.py:338`, `:360`; `uninstall.sh:558` | Ran normal undo on the full theme. From a second process, saved an unrecorded `personal-note` at the base theme root as soon as undo removed its `index.theme`. The save succeeded. Undo exited 0 and the note disappeared. The initial walk had already enumerated the root and the final recursive deletion swept up the new file. | Unlink only verified recorded entries. Remove directories deepest-first with `rmdir`, including the target itself. Preserve and report a directory that becomes nonempty. Add a concurrent-save regression. |
| **#126 · P1 · Undo can delete a theme still selected by GTK** | `uninstall.sh:303`, `:445`, `:463` | On the supported plain-install path with another global theme active, selected Lavender-dark in GTK while keeping KDE on Breeze. Undo exited 0, removed all three packages and left GTK 2, 3, 4 and xsettingsd selecting the missing dark theme. The removal guard reads only KDE. | Evaluate the surviving GTK selections as well as KDE after the planned restore. Keep the selected variant and its base, or restore the applicable recorded GTK preference before removal. |
| **#127 · P1 · A partly shared outside copy still authorizes deletion** | `scripts/icon_prefs.py:352`, `:403`; `uninstall.sh:464` | Made a second, full base theme in the disposable legacy icon search directory, with a real index, places and status, and only its `apps` directory linked to the managed copy. Its Firefox SVG was readable. With KDE selecting Lavender, uninstall exited 0 and removed the managed base. Firefox then disappeared through the surviving copy. The original #115 root and places-link tests both pass. | Use one dependency check in both restore and removal. Resolve the directories advertised by the index and their icon links against the planned removals before counting an outside copy as independent. |
| **#128 · P2 · Retry skips an unfinished first selection** | `install.sh:291`, `:308`, `:330`, `:366`; `scripts/icon_prefs.py:535` | Failed the first base placement after capture. A plain retry installed the full trio but kept Breeze everywhere and left `auto_selected=false`. Separately, made the existing GTK 4 settings directory read-only. KDE and GTK 3 switched before GTK 4 failed. Restored directory permissions and retried. Exit 0, GTK 4/2 and xsettingsd still Breeze, KDE/GTK 3 still Lavender. Subsequent genuine user choices do survive a *completed* adoption. | Persist a pending selection distinct from completed or intentionally skipped adoption. Resume pending writes or roll them back on failure. Preserve later choices by comparing each unfinished key with its captured and intended values. |
| **#129 · P2 · An explicit KDE preference hides a stale inherited key after undo** | `scripts/icon_prefs.py:675`, `:687`; `dev/test-install.sh:1733` | Tested explicit Breeze with inherited Breeze, and explicit Breeze with no inherited key. The older backup had inherited Adwaita. After upgrade, update and undo, both cases had explicit Breeze **and inherited Adwaita**. Repeated undo left that result. Clearing the explicit override would expose a choice absent at adoption. The published explicit-key test reads only the top layer. | Restore presence and value in each KDE file independently. Validate the fallback that would become visible after clearing the explicit override. Cover both combinations and inherited-only Breeze. |
| **#130 · P2 · Direct undo restores the manual trio but loses its selection** | `uninstall.sh:121`, `:126`, `:268`; `scripts/icon_prefs.py:646` | Started with a committed applied record, three distinguishable unstamped full-size manual copies and Lavender selected in KDE and GTK. Failed base placement after the original was moved aside. Direct undo put all three originals back, including their markers, but changed KDE and every GTK selection to Breeze. The empty destination fails `installed_unchanged` even though the saved original can move straight back. | Determine restorability from the planned target occupancy. Count a valid saved original with an empty destination, then verify restoration and effective selection together. |
| **#131 · P2 · Changing an icon key widens private file permissions** | `scripts/icon_prefs.py:57`, `:64`, `:217`, `:281` | Set GTK 3 and 4 settings, GTK 2 gtkrc and xsettingsd config to mode 0600. A successful plain upgrade changed all four to 0644. The replacement helper unconditionally applies its default mode to the new inode. | Preserve the existing file's permission bits and applicable ACLs when replacing it. Give newly created settings a mode that respects the user's privacy. Test modes as well as contents. |
| **#132 · P2 · Interrupting standalone rollback can delete an already-restored theme** | `icons/whitesur-lavender.py:1395`, `:1416`, `:1421` | All nine single process-death probes passed, covering each individual rename for fresh publication and replacement. Then interrupted replacement after the second old directory moved and interrupted recovery during removal of the incoming base. All three original markers were back at their destinations. A second recovery exited 0, deleted the original base and discarded the journal. This concerns standalone output. | Journal the original per-ID state and a rollback-complete phase before cleaning staging. Cleanup retries should only remove private staging. Test termination during recovery itself. Describe the reader-visible gap during the directory switches in the builder documentation. |
| **#133 · P2 · A valid backup can prevent an undo preview** | `scripts/icon_prefs.py:600`, `:619`; `uninstall.sh:262` | Created a committed backup with no `kdeglobals`, then activated Platinum and upgraded. `uninstall.sh --dry-run` exited 1 with “cannot read non-regular KDE config file: .”. Actual undo succeeded. Python turns the empty planned pathname into the current directory. | Represent an absent planned file or directory with `None` and propagate absence through both KDE reads. Test the preview against the actual restore when the old file was absent. |
| **#134 · P2 · Linked Git worktrees bypass tracked-output protection** | `icons/whitesur-lavender.py:955`, `:971`, `:1024` | In disposable primary and linked worktrees at the same commit, staged the same marker under a stamped output trio. The primary checkout rejected that output. The linked checkout took the release-archive branch, built successfully and deleted the indexed marker from the working tree. Its Git directory lives under the common repository's `worktrees/` directory. | Identify the worktree by comparing `git rev-parse --show-toplevel` with the project root. Apply ignore and tracked-file checks to linked worktrees. Retain the separate no-Git archive test. |
| **#135 · P2 · Missing flock silently disables exclusion** | `scripts/common.sh:210`; `icons/fetch-whitesur.sh:137`; `install.sh:56` | Held the actual disposable install-record lock from a separate process. Install with `flock` available refused as expected. With only `flock` absent from the installer's PATH, the same installer exited 0 and placed all three themes while the lock remained held. The fetch helper also conditionally skips its cache lock. | Require `flock` (Arch `util-linux`) before creating state or cache entries, or use a mandatory equivalent. Refuse to run when exclusion is unavailable. |
| **#136 · P2 · Missing plugin build prerequisites pass the clean-system preflight** | `install.sh:56`, `:131`, `:134`, `:171`; `README.md:16` | Kept the compiler and pkg-config executable and pointed pkg-config at an empty package directory in a fresh home. Plain install fetched the pin, built the complete icons, created the state lock and a 12 MiB cache, then failed building the Qt style. This qualifies #118 separately from its now-working icon-tool checks. | Probe the pkg-config modules, moc, and KDecoration headers/library actually used by the three build scripts before fetching or taking the state lock. Name the missing component and package. |
| **#137 · P3 · Fetch setup can leave an abandoned cache temporary** | `icons/fetch-whitesur.sh:174`, `:179`, `:194` | With a nonexistent TMPDIR and no cache, the fetch helper created the cache parent and marked `.WhiteSur-fetch.*` directory, then failed creating its private Git home before installing the exit trap. Both entries survived the failed command. | Validate TMPDIR first and install cleanup before the first persistent allocation, tracking each path as it is created. |
| **#138 · P3 · Installer instructions omit the plain-install switch** | `install.sh:12`, `:16`, `:37` | The script header promises that switching requires `--apply`, and its printed `--help` omits the active-Platinum exception. The plain command changed the KDE and GTK icon selection in the tested setup. The project README describes this correctly. | State the one-time icon switch and its active-Platinum condition in both the header and CLI help. |

### Verification of the earlier findings

| Findings | Independent result on this working tree |
|---|---|
| #101–106, #108–109, #111 | The original builder cases passed, including pre-existing output protection, environment isolation, wrong pin, paths with spaces, changed/missing inputs, suffix selection, KDE launcher sizes, GPL-3.0-only notices and SVG namespaces. The installer digest and export checks precede upstream shell execution. The new linked-worktree and interrupted-recovery cases qualify output safety. |
| #107 | Re-read the five reference pixels in `reference/finder-rename.png` at the coordinates in `docs/REFERENCE.md:229`. The lit edge, upper face, middle face, lower face and rim were `#DDDDFE`, `#BFBFFA`, `#B5B4F9`, `#AEADF7`, `#7E7DD9`. The 32 px WhiteSur exposed face at (16,20) rendered `#B5B4F9`. All 25 × 3 outputs matched independent substitutions from the pinned SVGs. Compare exposed material at 1× and exclude the different silhouettes, shadows and emblems. Upstream's separately named purple icons are expected. |
| #110, #112–114 | Both genuine legacy backup states and ordinary manual adoption passed. The original #112 pre-/post-displacement, orphan-record, #113 backup-promotion and #114 backup-retirement-rename regression cases passed. On a failed retirement both records remained in place. #124, #128 and #130 cover different interruption points. |
| #115, #117 | The originally reported theme-root and places symlinks were rejected. Pure inherited Breeze was restored without an explicit override. Ordinary undo removed stale Papirus-Dark from all four tested GTK files, including the suite's unset-key case. #124, #126–127 and #129–130 qualify broader claims about surviving selections. |
| #116, #118, #121 | An unrelated fetch sibling survived. A verified cache supported a full offline rebuild, and a damaged Git object was rejected by check-only and real fetch. Each of 11 isolated missing-component runs exited 1, named its package and left an empty home unchanged. Tested Git, tar, Python, xmllint, rsvg-convert, gtk-update-icon-cache, both KConfig tools, Python GI, GTK 3 typelib and Pillow with a custom PNG. The icon build requires Python 3.11+, Git, tar, `xmllint` (libxml2), `rsvg-convert` (librsvg), `gtk-update-icon-cache` (same-named package), `gi` (python-gobject) and the GTK 3 typelib (gtk3). Pillow (python-pillow) is conditional on custom PNG input. Both KConfig tools come from kconfig. Local package ownership matched the diagnostics. #135–137 cover the remaining locking, prerequisite and setup failures. |
| #119–120 | Direct and cross-directory alias lookup returned the expected variant bytes in GTK 3. Staged custom additions/overrides and invalid-layer rejections passed. First recovery succeeded at every tested publication rename. #132 affects interruption of recovery. |
| #122–123 | Both absence checks now inspect IDs individually, including dangling links. Full-size HEAD upgrade cases passed, and an offline miss preserved the whole test home. The standalone default and the complete project install worked from a release tree with no project `.git`. A source-directory destination was refused. The archive detection has the separate linked-worktree regression in #134. |

### End-to-end path and limits

- Created the format-4 record and global backup with the committed installer. Tested both an already-applied backup and picker activation of an install-only backup. Started with Platinum, explicit or inherited Breeze, GTK Breeze and zero WhiteSur directories. The synthetic backup used the user's older GTK value. Its KDE values varied deliberately because the contents of the user's real backup were not read.
- From an extracted working tree, plain install fetched `73d8040da51a9ed74e47c7366e7e9ff437601a5c` (tag `2026-09-10`) over local Git transport, compiled the plugins, built the full trio and selected Lavender. Panel layout, wallpaper setting, cursor setting, KWin and plasmashell configuration survived the plain switch. A later plain, full-source update with an unreachable remote used the verified cache and preserved the new Adwaita choice. On the inherited-Breeze path, undo and repeated undo both exited 0, restored Breeze across KDE and GTK, and removed each theme directory. The downloaded cache and dated undo archive remained.
- The full-size install contained 20,326 physical SVGs and 24,284 symlinks, with zero dangling links. All three caches passed validation. Each index had its variant name and inherited `hicolor,breeze`. Each package carried COPYING, AUTHORS and the Lavender provenance notice. The working-tree icon inputs consist of scripts, documentation, pin metadata and empty custom-layer placeholders. Git tracks no upstream tree, generated artwork or reference capture. The prior measured small-overlay rejection still applies to the tested GTK/KDE lookup cases. This turn verified the full-copy output and custom layer, and did not repeat the overlay experiment.
- Re-ran **68/68** selected icon checks and **90/90** selected install assertions in addition to the independent cases above. Used an existing commit for the wrong-HEAD fixture and omitted three synthetic-release checks that would create a commit. The user's terminal results on this tree are **19/19** Plasma, **0 differing pixels**, and **40/40** live-install. Did not independently repeat those suites or the unrelated widget/Quick suites. The tests observed on-disk KDE and GTK state. The sandbox refused the private D-Bus socket, so running-app notifications, GTK session synchronization, and live HTTPS remain unverified. The real home was hidden during installer tests and the upstream clone was read-only. No suspected issue is included in the findings.

## 2026-11-23, Antigravity (Gemini 4 Neon) — fix WhiteSur Lavender #112–123, remaining #110 paths, and active-Platinum auto-select

Fixed and verified all 12 findings from Astra's independent review (`#112–123`), remaining `#110` adoption/undo paths, and the new active-Platinum one-time plain-install auto-select requirement in three tested batches (blockers → `#122` test hardening & upgrade/recovery/auto-select tests → `#116`, `#118–121`, `#123`). Nothing installed on the live desktop; `~/.local/share/icons` and `../WhiteSur-icon-theme` untouched; uncommitted.

### Fixes verified

- **#112 (P1) — Atomic displacement rollback & earliest-completed original:** `displace_foreign` (`scripts/common.sh`) rolls back `manifest_add displaced` and removes the empty holder directory if `mv "$path" "$saved"` fails. Added `reconcile_displaced` (called by both `install.sh` and `uninstall.sh` after `remove_temporaries`) to drop incomplete pre-rename `displaced` entries left by an abrupt kill before `mv`. `uninstall.sh` computes `first_aside[$path]` from the earliest **completed** displacement (`[[ -e $saved || -L $saved ]]`), so an incomplete record can never demote the real manual original to `later-versions`. Tested failures on both sides of the first rename (pre-rename `mv` failure, simulated abrupt pre-rename orphan record, and post-rename `place_dir` failure) across direct undo and retry+undo.
- **#113 (P1) — `backup_predated` covers picker-promoted HEAD backups:** `install.sh` computes `active=$(active_lnf)` and `taken=$(backup_taken || true)` before capturing `$icon_adoption`, setting `backup_predated=true` for both `taken == apply` and `taken == install && active == platinum.desktop`. Tested with genuine `git archive 8b5c251` full-size installs in both `TAKEN=apply` and `TAKEN=install`+picker states.
- **#114 (P1) — Keep `$icon_adoption` until backup retirement succeeds:** `uninstall.sh` applies `scripts/icon_prefs.py restore` with `$icon_adoption` in place, runs `mv -T "$backup" "$keep/original"` first, and moves `$icon_adoption` to `$keep/icon-adoption` only after the backup rename succeeds. Tested by failing `mv -T "$backup" "$keep/original"`, confirming both `$backup` and `$icon_adoption` stay in `$state/`, and verifying retry restores pre-adoption KDE and GTK preferences cleanly.
- **#115 (P1) — Symlink-resolving outside-copy check:** Replaced root-only directory comparison in `icon_theme_exists_outside_data` (`scripts/common.sh`) with `scripts/icon_prefs.py has-outside-copy`, which resolves each candidate theme directory, `index.theme`, `places`, and `status/32` via `Path.resolve(strict=True)` and rejects any candidate resolving into any managed `$data/icons/WhiteSur-lavender*` directory. Tested `~/.icons/WhiteSur-lavender -> $data/icons/WhiteSur-lavender` and `~/.icons/WhiteSur-lavender-light/places` pointing into managed base.
- **#117 (P2) & active-Platinum one-time auto-select — Separate KDE (explicit vs. inherited) + GTK icon preference handling:** Added `scripts/icon_prefs.py` (v2 JSON `$state/icon-adoption`, backward-compatible with v1). Captures exact key presence/values for `kdeglobals`, `kdedefaults/kdeglobals`, `gtk-3.0/settings.ini`, `gtk-4.0/settings.ini`, `.gtkrc-2.0`, and `xsettingsd/xsettingsd.conf` before icon placement or switching. On undo when `backup_predated=true`, restores exact explicit vs. inherited KDE keys (never converting inherited `kdedefaults` into an explicit `kdeglobals` override) and exact GTK keys (including clearing stale `Papirus-Dark`/`WhiteSur` keys when pre-adoption GTK had the key unset), checking theme usability (`theme_is_usable`) so neither KDE nor GTK ever selects a missing theme. When Platinum is already the active global theme, a plain `install.sh` (without `--apply`) takes/retains `$backup` first and selects `WhiteSur-lavender` once for both KDE and GTK without touching panels, wallpaper, cursors, or `kwinrc`; later plain updates keep whatever icon theme the user picks afterwards; non-Platinum plain installs never change icon selection.
- **#122 (P2) — Per-ID absence assertions & real HEAD upgrade coverage:** Replaced all multi-operand `! ls -d` assertions in `dev/test-install.sh` (`theme_files_gone`, finding 40, and all `#110` undo checks) and `dev/test-install-live.sh:284` with per-ID `[[ ! -e $p && ! -L $p ]]` checks (`icons_absent`), upgraded offline-miss verification to full `snapshot` equality, and added genuine HEAD `8b5c251` full-size upgrade tests in both legacy backup states plus `#112`, `#114`, `#115`, `#117`, `#118`, and active-Platinum auto-select tests.
- **#116 (P2) — Per-cache `flock` & owned pending temp cleanup:** `icons/fetch-whitesur.sh` serializes fetches per cache path with a private `/tmp/macos9-whitesur-locks-<uid>/fetch-<sha256>.lock` `flock`, never wildcard-deletes `.WhiteSur-fetch.??????`, cleans only an owned temp path recorded in its uid-owned pending file (with marker), and removes empty newly-created parent dirs on failed fetches. `install.sh` runs `fetch-whitesur.sh` before `take_lock`, so offline misses leave `$HOME` byte-for-byte unchanged (`snapshot`). Tested that unrelated `.WhiteSur-fetch.mydata` survives untouched.
- **#118 (P2) — Shared preflight naming Arch packages before locks/fetches/writes:** Added `--preflight [CUSTOM_DIR]` to `icons/whitesur-lavender.py` (checks `python3 >= 3.11` / `python`, `git` / `git`, `tar` / `tar`, `xmllint` / `libxml2`, `rsvg-convert` / `librsvg`, `gtk-update-icon-cache` / `gtk-update-icon-cache`, `gi` / `python-gobject`, `Gtk 3.0` / `gtk3`, and conditional `PIL` / `python-pillow` when custom PNGs exist) and `need_pkg` in `scripts/common.sh` (checks `g++`, `pkg-config`, coreutils, `kreadconfig6`/`kwriteconfig6` (`kconfig`), and `plasma-apply-lookandfeel` (`plasma-workspace`)). Runs before `take_lock`, `remove_temporaries`, fetching, or any writes in `install.sh`, `uninstall.sh`, and `icons/build-whitesur-lavender.sh`. Documented in `README.md` and `icons/README.md`.
- **#119 (P2) — Cross-directory custom variant aliases & byte-level GTK verification:** `apply_custom_layer` (`icons/whitesur-lavender.py`) detects cross-directory custom aliases (including alias chains) whose logical target differs in `-light` or `-dark`, materializes the alias's symlinked ancestor directory in that variant, and writes the alias there so relative targets resolve to the variant override. `verify_staged_build` verifies both resolved target paths and GTK3 lookup bytes match the expected variant bytes.
- **#120 (P2) — Journaled recoverable standalone publication:** `publish_trio` (`icons/whitesur-lavender.py`) writes an fsynced `.whitesur-lavender-publish.json` journal under the destination `flock` (`staging` → `switching` → `committed`) and reconciles any incomplete transaction automatically on the next `--publish` (and explicitly via `--recover-dest`). Tested abrupt process exit (`os._exit(99)`) right after the first rename for both `--recover-dest` rollback and automatic recovery on the next publish, leaving zero leftover incoming/rollback/journal files.
- **#121 (P2) — Full `git fsck --full --no-progress`:** Replaced `--connectivity-only` in both existing-cache and post-fetch verification in `icons/fetch-whitesur.sh` with `git fsck --full --no-progress`. Verified by corrupting a packfile/object in a bare cache at the pinned commit: both `--check-only` and real fetch reject it as corrupt without touching installed themes.
- **#123 (P3) — Extracted source-archive standalone default:** `validate_destination` and `validate_proposed_pin_path` (`icons/whitesur-lavender.py`) detect whether `$project` is a git worktree (`GIT_CEILING_DIRECTORIES` + `rev-parse --absolute-git-dir`). Inside a git checkout, all existing git-ignore/untracked checks stay enforced; from an extracted source archive without `.git`, `dev/build/...` (including default `dev/build/icons`) and external output paths succeed while source directories, `reference/`, and upstream remain rejected. Documented in `icons/README.md`.

### Verification results and limits

- `dev/test_icons_phase1.py`: **71/71 passed** (disposable `/tmp` only; includes `#116`, `#118`, `#119` GTK3 byte check, `#120` abrupt-exit recovery, `#121` corrupt packfile `git fsck --full`, and `#123` extracted source-archive build).
- `dev/test-install.sh`: **564/564 passed** (full-size HEAD `8b5c251` upgrades in both `TAKEN=apply` and `TAKEN=install`+picker states, `#112` both sides of first rename + orphan record, `#114` exact backup-rename boundary, `#115` `~/.icons` symlinks, `#117` inherited KDE + GTK unset/set + missing-theme fallback, `#118` preflight zero-footprint, `#116` `.WhiteSur-fetch.mydata` preserved, `#122` per-ID absence + offline-miss full `snapshot`, and all active-Platinum plain-install auto-select cases).
- `dev/check-style.sh`: **135/135 pixel exact**.
- `dev/check-quick.sh`: **29/29 passed**.
- **Limits (not runnable in this sandbox):** `dev/check-plasma.sh` and `dev/test-install-live.sh` require nested KWin/Wayland outside the sandbox and must be run from the user's terminal; live HTTPS fetch and live desktop install/uninstall/visual review await the user.

## 2026-11-23, Claude (Opus 5.5) — spot-check of findings #112–123

Read-only check of the working tree. No code changed, nothing installed, live desktop untouched.

- **Confirmed by reading the cited code:** #114 (`icon-adoption` moves before the backup retirement), #116 (name-only cleanup of `.WhiteSur-fetch.??????`), #118 (`need` omits the icon tools), #121 (`fsck --connectivity-only`), and #122 (one negated `ls` across all three IDs).
- **#117 applies to the real setup:** the live state backup contains `gtk-icon-theme-name=Papirus-Dark`, so restoring it without separate icon-preference handling would not restore the current GTK selection.
- **Accepted from Astra's fault-injection evidence, not re-run:** #112, #113, #115, #119, #120, and #123.
- Treat #112–115 and #117 as blockers for running the new installer on the live desktop.

## 2026-11-23, Codex (GPT-6) — independent WhiteSur install and recovery review

Reviewed the working tree, including untracked files, against `8b5c251`.
Used the actual HEAD installer to create format-4 records, the working-tree
installer for upgrades, disposable homes, and WhiteSur `73d8040` as the
local fetch source. The real home was hidden during the install tests.
The manual test copies were unstamped. All three had distinguishable
contents. Old `WhiteSur` directories were absent.

### Confirmed findings, ranked by severity

| Finding | File and line | Concrete failure and confirmation | Suggested fix |
|---|---|---|---|
| **#112 · P1 · Manual original gets classified as a later edit** | `scripts/common.sh:604–606`, `uninstall.sh:548–577` | Failed the first move of the manual base after the displaced entry was recorded. The original was still in place. Retrying install succeeded. Undo and repeated undo both exited 0, but the manual base disappeared from the icons directory. Its marker survived only under `later-versions`. The first recorded backup slot was empty and the second held the actual original. | Reconcile incomplete moves before recording another displacement. Preserve the earliest **completed** displacement as the original. Test a failure on each side of the first rename, including direct undo and install retry. |
| **#113 · P1 · A legacy install-only backup can undo to a missing WhiteSur** | `install.sh:302–305,338–345` | Started with HEAD's plain install, activated Platinum through the equivalent on-disk picker state, then selected manual Lavender. The upgrade recorded `backup_predated=0` before promoting that same old backup from `install` to `apply`. Undo restored the three directories byte for byte but wrote `Theme=WhiteSur`. That ID did not exist. Repeat undo exited 0. | Base adoption on which existing backup the upgrade will actually retain, including the picker-promotion branch. Cover a genuine HEAD record in both backup states. |
| **#114 · P1 · Interrupted undo forgets the adoption selection** | `uninstall.sh:242–250` | Stopped the backup-directory rename immediately after uninstall moved `icon-adoption` to the archive. The backup remained active. On retry, uninstall replayed the old config, had no adoption record to reapply, restored the original trio and exited 0 with the nonexistent `WhiteSur` selected. | Keep the adoption record available until the backup retirement is durable, or journal both steps and resume them together. Test retry at this exact boundary. |
| **#115 · P1 · An alternative search path can refer to the very copy being deleted** | `scripts/common.sh:259–271`, `uninstall.sh:433–435` | In a disposable home, a theme-level symlink in `~/.icons` pointed to the managed base. It satisfied the “outside” check. With Lavender selected, uninstall exited 0, deleted the target and left a dangling alias and an unusable selection. The code compares the search-directory roots but only checks readability of each candidate index. | Resolve each candidate package and its required base. Only count a complete independent copy that will survive the planned removals. |
| **#116 · P2 · A cache miss deletes entries based solely on their names** | `icons/fetch-whitesur.sh:103–111` | A normal successful local fetch removed an unrelated sibling directory named `.WhiteSur-fetch.mydata` and its marker. The deletion needs neither an ownership record nor a cache lock. Concurrent standalone fetches also use that same wildcard. | Remove only the current process's private temporary. For crash recovery, serialize per cache and clean only verifiably owned, abandoned entries. |
| **#117 · P2 · Undo loses inherited and GTK icon preferences** | `install.sh:312–316`, `uninstall.sh:191–238`, `scripts/common.sh:175–180` | With a pre-existing applied Platinum backup, adoption correctly recorded an inherited Lavender setting. Undo put an explicit override in `kdeglobals` and removed the inherited key, so future global-theme changes cannot replace it normally. In another run, KDE and GTK 3 both selected manual Lavender at adoption. Undo restored KDE Lavender but left GTK's on-disk `gtk-icon-theme-name=WhiteSur`. Both tests exited 0. | Restore the presence, value and source of the icon keys separately from the older global backup. Preserve the pre-adoption GTK icon preference where restoring older GTK config would otherwise revive a deleted theme. Test both config layers and GTK settings. |
| **#118 · P2 · Dependency checks happen after persistent changes** | `install.sh:55–58,91–97,122–155,295–301`, `icons/whitesur-lavender.py:235–262,1102–1105`, `icons/README.md:39` | Five missing icon requirements passed dry-run with the shipped empty layer. Each real run created the state lock and populated the bare cache before failing. With an existing KDE config and missing `kreadconfig6`, plain install had already placed the plugins, cursors, wallpapers and global theme before claiming “nothing was installed”. Exact cases below. | Share one prerequisite check between standalone build and install. Run it before taking the lock, removing old temporaries, fetching or placing files. Check usable tools and GTK 3 imports, plus Pillow when a custom PNG needs decoding. Preflight the KDE reader for adoption and the writer for undo. Print the missing component and Arch package. Document them in the install and icon instructions. |
| **#119 · P2 · A shared alias can bypass a light-only override** | `icons/whitesur-lavender.py:428–459,1033–1042,1120–1129` | Built a real trio with an all-layer app and a relative alias to it from `places/scalable`, then gave the app different light and dark artwork. All three passed verification. GTK loaded the light artwork by the direct name, but the light alias resolved through shared `places` to the **base** artwork. The dark and base alias results were correct. | Materialize or rebind aliases whose effective target changes in a variant, including across directories. Verify that lookup by alias resolves to the intended variant target or matching bytes. Checking that it resolves somewhere inside staging misses this case. |
| **#120 · P2 · Standalone publication leaves a partial trio after abrupt exit** | `icons/whitesur-lavender.py:1180–1208` | Stopped the publisher immediately after its first old-directory rename. Only light and dark remained at the advertised paths. A later successful publish restored three names but left the abandoned incoming and rollback directories. The exception handler handles ordinary exceptions and cannot run on unconditional process termination. Project install builds into private staging, so this result concerns standalone rebuilds of an existing output. | Use one atomic switch for complete generations or a recoverable publish journal under the destination lock. Reconcile incomplete transactions before the next build and test process death between renames. |
| **#121 · P2 · Cache validation reports a corrupt blob as healthy** | `icons/fetch-whitesur.sh:86–95,135–138` | Truncated one non-executable SVG blob in a disposable bare cache at the correct commit. `--check-only` exited 0 with `CACHED`. Full Git object verification exited 3 and named the corrupt blob. Both fetch paths use connectivity-only checking. The separate SHA-256 check on the installer is effective. | Check object contents for the pinned history on cache creation and before trusting a suspect cache. Diagnose corrupt cached objects distinctly from offline misses and keep installed themes intact. |
| **#122 · P2 · Undo tests pass with theme directories still installed** | `dev/test-install-live.sh:284`, `dev/test-install.sh:1031,1136,1213,1246–1248,1299` | The negated `ls` assertion exited 0 with the base still present and the two variants absent. It proves only that at least one operand is missing. The first full-size undo checks config only. The “home unchanged” offline-miss assertion checks only the final cache path. The adoption test at line 1038 starts with the new installer and edits its record to resemble an old one. | Assert absence of each ID independently, including dangling symlinks. Snapshot the home for a no-change assertion. Keep the tiny fixture for other scenarios and add full-size HEAD-to-working-tree adoption, both legacy backup states, first-displacement failure, and interrupted undo. |
| **#123 · P3 · The advertised standalone default fails from a source archive** | `icons/whitesur-lavender.py:837–852,883–907`, `icons/README.md:39–47` | From an extracted working-tree release with no project `.git`, standalone build with its default output returned 1 because Git could not establish that `dev/build/icons` was ignored. The full **project installer worked** from that same archive using an external temporary output. | Document an external destination for standalone archive users or choose an archive-safe default. Keep the existing Git safeguards for checkouts. |

### Dependency masking and archive install

Each component below was hidden separately inside the sandbox. Tests used
the actual installer, a fresh home and a local file remote. Unless specified,
the shipped custom layer was empty. Package names are from the local Arch
package database. “Cache + lock” means the verified-source cache directory
and installer state lock existed after failure. No icon theme had been placed.

| Missing component | Arch package | Observed result |
|---|---|---|
| `git` | `git` | Dry and real runs exited 1 before writes and named `git`. |
| `python3` | `python` | Both exited 1 before writes and named `python3`. The format-4 helper also uses Python 3.11+'s `hashlib.file_digest` at `scripts/manifest_ops.py:62`. |
| `xmllint` | `libxml2` | Dry-run passed. Real run exited 1 with a Python `FileNotFoundError` naming `xmllint`. Cache + lock remained. |
| `rsvg-convert` | `librsvg` | Dry-run passed. Real run exited 1 with `FileNotFoundError` naming `rsvg-convert`. Cache + lock remained. |
| `gtk-update-icon-cache` | `gtk-update-icon-cache` | Dry-run passed. Upstream assembly then reported “command not found”. Cache + lock remained. |
| Python `gi` | `python-gobject` | Dry-run passed. Post-build verification raised `ModuleNotFoundError: gi`. Cache + lock remained. |
| GTK 3 introspection data | `gtk3` | With `gi` available, dry-run passed. Verification raised “Namespace Gtk not available for version 3.0”. Cache + lock remained. |
| Python `PIL.Image` | `python-pillow` | **Conditional.** With no custom PNG, dry-run and real install succeeded without Pillow. With one valid custom PNG, both failed before state/cache writes with `ModuleNotFoundError: PIL`. |
| `kreadconfig6` during adoption | `kconfig` | Existing `kdeglobals` triggers this dependency even for plain install. Masking it with otherwise valid prebuilt inputs left installed components in the disposable home. The error reported a config-read problem. `kwriteconfig6`, from the same package, is used to restore selections at `uninstall.sh:237`. |

The icon shell pipeline also uses Bash, GNU coreutils, tar and sed. These
are ordinary base-system prerequisites, distinct from Qt/KDecoration plugin
compilation and the Plasma apply command. A working-tree tar export, extracted
away from any project Git repository, completed a plain install with no
prebuilt inputs. It fetched locally, compiled the plugins, built the real
trio, and completed undo and repeated undo. HTTPS transport was not exercised.

### Previous findings and clean checks

| Finding | Independent result |
|---|---|
| #101 | Unowned output was refused with its marker intact. Abrupt standalone publication remains open under #120. |
| #102, #104 | Exported `remove=true` and an alternate name had no effect on the upstream script. Relative source/output paths and spaces in TMPDIR and output built exactly the three expected IDs. |
| #103, #105, #106 | The builder archives the full pin. The patched installer uses a literal Lavender suffix. A missing folder, changed folder digest, and changed installer were each rejected in a disposable export. The installer digest is verified before invoking its shell. Cache-blob coverage is separately tracked in #121. |
| #107–109, #111 | All 75 asset/variant combinations matched independently recolored upstream bytes. The rendered 32 px face at (16,20) was `#B5B4F9`; the reference light/body/rim samples were `#DDDDFE/#B5B4F9/#7E7DD9`. The verified build used the KDE launcher at panel sizes, included the three provenance files per theme and passed all three cache checks. All 20,326 physical SVGs had the SVG namespace. All 24,284 physical symlinks resolved inside the trio. Index names matched and inheritance was `hicolor,breeze`. |
| #110 | The ordinary full-size upgrade from HEAD's applied format-4 backup preserved selection on install, handled a repeated update, and restored the three unstamped originals exactly by path, content and symlink target. Repeat undo exited 0. #112–115 and #117 prevent general closure. The generated and shipped Plasma defaults both select `WhiteSur-lavender`. |

The thin-overlay rejection is supported for the tested design. Independent
GTK 3 and KF6 `KIconLoader` probes returned the scalable color folder at
16/22/24 px in the overlay and the correct fixed-size files in the full
theme. KDE used generic `folder.svg` for `folder-blue@64` in the overlay;
GTK found the named upstream blue folder. Both loaders picked light
`edit-copy` and trash with Lavender-first dark inheritance, and blue folders
with the dark parent first. The previous report's statement that every small
name resolved to literal `folder.svg` was too broad: `folder-documents` and
`user-home` resolved to their own **scalable** files. Extra picker IDs and
same-name package conflicts follow from installing the three visible parents;
they were not independently observed in a live picker. These distinctions
do not change the decision to keep full copies.

The user's terminal results are 19/19 Plasma, zero differing pixels, and
40/40 live-install. Independent checks here used filesystem snapshots,
isolated program runs and offscreen icon loaders. The real desktop,
real install record, real manual icons, live GTK resynchronization, and
live HTTPS were not inspected. The full five-suite run was not repeated.
No suspicions are counted as findings.

## 2026-11-23, Antigravity (Gemini 4 Neon) — custom icon layer, overlay evaluation, auto-fetch cache & fast test-install fixture

Implemented the tracked `icons/custom/` override layer, empirically evaluated a
small-overlay architecture in both GTK3 and KDE `KIconLoader` (retaining
full-copy + custom layer), added automatic pinned-commit WhiteSur fetching and
caching in `install.sh`, and reduced `dev/test-install.sh` runtime and write
volume with a tiny fixture plus real-size round-trip tests (all uncommitted).
Nothing was installed, committed, or pushed; `~/.local/share/icons`, the live
desktop, and `../WhiteSur-icon-theme` (`73d8040da51a9ed74e47c7366e7e9ff437601a5c`)
were untouched.

### 1. Small-overlay evaluation (GTK3 `Gtk.IconTheme` & KDE `KIconLoader`)

Tested a thin overlay (`WhiteSur-lavender` with the 25 recolored SVGs + 72
`places/scalable/` aliases inheriting upstream `WhiteSur`, and
`WhiteSur-lavender-dark` tested with both `Inherits=WhiteSur-lavender,WhiteSur-dark`
and `Inherits=WhiteSur-dark,WhiteSur-lavender`) against the full-copy build
using both GTK3 and a compiled `KF6IconThemes` (`KIconLoader`) probe. Four
reproduced failures rule out the small overlay:

1. **Size vs. theme precedence breaks 16/22/24 px icons (GTK3 & KDE):**
   In the overlay, `folder@16`, `folder@22`, `folder@24`, `inode-directory@16`,
   `folder-documents@16`, and `user-home@16` all resolved to
   `WhiteSur-lavender/places/scalable/folder.svg` (64 px color folder) instead
   of crisp monochrome `places/{16,22,24}/*.svg` in both GTK3 and KDE, because
   the Freedesktop Icon Theme Spec searches every directory of the active theme
   before descending into `Inherits=` (affecting 19 icons at 16 px and 15 each
   at 22/24 px, plus any future custom scalable icon).
2. **KDE prefix fallback hijacks named upstream icons:**
   In `KIconLoader`, `folder-blue@64` resolved to
   `WhiteSur-lavender/places/scalable/folder.svg` (stripping `-blue` within the
   active theme before checking `Inherits=WhiteSur`), whereas full-copy
   resolves `folder-blue` cleanly.
3. **`WhiteSur-lavender-dark` inheritance conflict:**
   With `Inherits=WhiteSur-lavender,WhiteSur-dark`, depth-first traversal into
   `WhiteSur-lavender -> WhiteSur` resolved `edit-copy@16` and `user-trash@64`
   to light `WhiteSur` icons (never reaching `WhiteSur-dark`). Reversing to
   `Inherits=WhiteSur-dark,WhiteSur-lavender` resolved `folder@64` to upstream
   blue `WhiteSur-dark`.
4. **Picker clutter and undo collision:**
   Installing upstream `WhiteSur*` adds 3 extra blue themes to Plasma's picker
   and collides with any user-installed `WhiteSur` during adoption/undo.

**Decision:** Retain the full-copy trio with the tracked `icons/custom/` layer.

### 2. Tracked custom icon layer (`icons/custom/{all,light,dark}/`)

- Added `icons/custom/README.md` and tracked `all/`, `light/`, and `dark/`
  directories (`.gitkeep` ignored at layer root). Documented adding,
  replacing, aliasing, removing, precedence, and validation rules in
  `icons/custom/README.md` and `icons/README.md`.
- `icons/whitesur-lavender.py` validates every custom entry before install/publish
  (allowed `index.theme` directories only; regular `.svg` checked for UTF-8,
  XML, `{http://www.w3.org/2000/svg}svg`, `xmllint --nonet --noout`, and
  `rsvg-convert`; `.png` verified via Pillow; aliases must be relative,
  non-escaping, and resolve without broken links; no dotfiles/directory links).
- Variant-only overrides in `light/` and `dark/` materialize symlinked parent
  directories first (converting them to real directories with relative sibling
  symlinks to `WhiteSur-lavender`) before applying `all/` and variant overrides,
  preventing any cross-variant bleed-through and preserving exact relative
  alias targets, then regenerate and validate `icon-theme.cache` and verify
  GTK3 lookup.
- `icons/review-whitesur-update.sh` adds section `## 7. Custom icon overrides`,
  reporting brand-new icons, unchanged overrides, `UPSTREAM CHANGED OVERRIDDEN
  ICON` (with old/new digest or symlink target), and blocking if upstream
  removes a custom alias target.

### 3. Automatic WhiteSur acquisition & caching (`icons/fetch-whitesur.sh`, `install.sh`)

- Resolution order in `install.sh`: `M9_PREBUILT/icons` (tests) →
  `M9_WHITESUR_UPSTREAM` (read-only explicit local checkout) → bare git cache
  at `${XDG_CACHE_HOME:-$HOME/.cache}/macos9-theme/WhiteSur-icon-theme` via
  `icons/fetch-whitesur.sh` (default remote
  `https://github.com/vinceliuice/WhiteSur-icon-theme.git`, overrideable via
  `M9_WHITESUR_REMOTE` for local fixture tests).
- Fetches only the exact reviewed commit (`git -c core.hooksPath=/dev/null -c
  core.symlinks=false init --bare` + `GIT_TERMINAL_PROMPT=0 git fetch --depth 1
  --no-tags`), verifies `FETCH_HEAD` and `git fsck --connectivity-only`, sets
  detached `HEAD`, and moves atomically into the cache (~11 MiB bare repo; zero
  upstream code executed before `build-whitesur-lavender.sh` verifies all
  pinned digests). Uses `GIT_CEILING_DIRECTORIES` + `--absolute-git-dir` so a
  non-git cache inside an ancestor repo is rejected as corrupt rather than
  inheriting the ancestor's `HEAD`.
- `--dry-run` runs `--check-only` and never downloads or creates cache folders.
  Offline hits reuse the verified cache; offline misses, corrupt caches,
  symlinked caches, wrong-commit caches, and interrupted downloads fail with a
  clear error and zero changes to the installed theme.

### 4. `dev/test-install.sh` runtime & write-volume reduction (before vs. after)

- Tiny 3-theme fixture (`16` files, `3` symlinks, `0.13 MiB`, preserving
  `-light/places` and `-dark/status/32` relative symlinks) runs all 89 general
  install/undo/interruption scenarios; 4 dedicated real-size (`20,344` files,
  `24,284` symlinks, `44,628` entries, `41.78 MiB`) round-trip installs at the
  end exercise full-size install/apply/undo, local-remote auto-fetch, offline
  cache reuse, corrupt/wrong-commit/offline-miss refusals, and custom layer
  overrides.
- **Before** (full-size icons on all 89 installs, 448 checks): **29m 10s**
  (`1,750 s`), **3,971,892** icon entries written (**~3.63 GiB** of icon copies
  + ~400 MiB manifest checksum writes).
- **After** (89 tiny-fixture + 4 real-size installs, 468 checks): **11m 38s**
  (`698 s`, **2.5× faster**, **17m 32s saved**), **180,203** icon entries
  written (**178.7 MiB** — **95.5% fewer icon entries** and **95.2% less icon
  write volume**).

### Suites run and limits

- `dev/test_icons_phase1.py`: **59/59 passed** (disposable `/tmp` only; covers
  `#101–109`, `#111`, update review, custom layer + override reporting + 6
  validation rejections, and `fetch-whitesur.sh` offline/corrupt/wrong-commit/symlink
  cases using a local bare `file://` remote).
- `dev/test-install.sh`: **468/468 passed** (`11m 38s`; private D-Bus,
  throwaway homes, local `file://` fixture remote — zero real network access).
- `dev/check-style.sh`: **135/135 regions pixel exact**.
- `dev/check-quick.sh`: **29/29 Qt Quick checks passed**.
- **Limits:** Nested-KWin/Wayland suites (`dev/check-plasma.sh` and
  `dev/test-install-live.sh`) cannot run inside the sandbox and must run from
  the user's terminal; real HTTPS GitHub fetch and live desktop install/review
  were not run (only local `file://` remote and throwaway homes).

## 2026-11-23, Antigravity (Gemini 4 Neon) — Phase 1 follow-ups & Phase 2 (#110) WhiteSur Lavender integration

Recorded Claude's 2026-11-22 Phase 1 spot-check (reported by user: spot-checked
the poisoned-environment build, output, KDE launcher, and refusal to overwrite
the manual live copy in `~/.local/share/icons`), completed both Phase 1
follow-ups, and fixed `#110` in the working tree (uncommitted). Nothing was
installed, committed, or pushed; `~/.local/share/icons`, the live desktop, and
`../WhiteSur-icon-theme` (`73d8040da51a9ed74e47c7366e7e9ff437601a5c`) were not
modified.

### Phase 1 follow-ups

- **Disposable test suite in repo:** Added `dev/test_icons_phase1.py` (runnable
  with one documented command in `icons/README.md`). Uses only fresh disposable
  `/tmp` directories (never writes to `dev/build/icons/`, `~/.local/share/icons`,
  or `../WhiteSur-icon-theme`). Covers `#101–109`, `#111`, plus the external
  pin and safe update review workflow. Result: **42/42 passed, 0 failed**.
- **Externalized pin & safe upstream update workflow:** Moved all reviewed pin
  metadata and SHA-256 digests out of `icons/whitesur-lavender.py` into
  `icons/whitesur-pin.json`. Added `icons/review-whitesur-update.sh` (one
  documented command taking `<TAG_OR_COMMIT>`). Exports the candidate commit
  into a private temp dir without executing its `install.sh`, reports changes
  across `install.sh` (with unified diff, patch-anchor check, and `bash -n`),
  the 25 `colors/color-purple/` inputs (with dry-run recolor/`xmllint`/`rsvg`),
  launcher files, `COPYING`/`AUTHORS`, symlinks (blocking on absolute/escaping
  links), and the 64 SVG namespace exceptions, then writes a proposed pin JSON
  for manual review (refusing to overwrite `icons/whitesur-pin.json` directly).
  Verified with a simulated release containing an exec-trap in `install.sh`
  (trap never triggered; all changed categories reported; builder refused the
  unreviewed release until pin update).

### Phase 2: #110 · P2 · fixed (working tree)

- **Global theme defaults (`plasma/make-plasma.py`,
  `plasma/look-and-feel/platinum.desktop/contents/defaults`):** Changed only
  `[kdeglobals][Icons] Theme` from `breeze` to `WhiteSur-lavender`. Verified
  `plasma/make-plasma.py` leaves every other file and setting unchanged.
- **Fast O(N) format-v4 manifest operations (`scripts/manifest_ops.py`,
  `scripts/common.sh`):** Added pure-stdlib Python helper preserving format
  version 4 (`macos9-theme-record\t4`) for backward compatibility with existing
  installations while eliminating per-file shell forks and quadratic
  `manifest_has` scans on WhiteSur's 44,619 physical files/links.
  `install.sh` places the three icon themes last (after smaller targets) and
  `uninstall.sh` removes them first and drops their `sum` entries immediately.
  Measured real non-`M9_PREBUILT` throwaway-home round trip (compiling all 3
  C++ plugins + building & verifying WhiteSur Lavender from scratch + 44,619
  checksums): **25.99 s install, 5.07 s uninstall**.
- **Install, adoption, update, and undo (`install.sh`, `uninstall.sh`,
  `scripts/common.sh`):**
  - Added `WhiteSur-lavender`, `WhiteSur-lavender-light`, and
    `WhiteSur-lavender-dark` under `$XDG_DATA_HOME/icons` to `targets`,
    preserving relative symlinks (`cp -RP`) and stripping
    `.macos9-whitesur-lavender-build` before placement so
    `build-whitesur-lavender.sh` still refuses direct overwrites of
    `$XDG_DATA_HOME/icons`.
  - Validates builder/pin/upstream commit before any writes (even on
    `--dry-run`) and builds/verifies the trio before changing any install
    target.
  - Records `$state/icon-adoption` once before adopting Lavender: captures
    `backup_predated` (`1` when an existing Platinum `TAKEN=apply` backup
    predates adoption), `effective_source` (`kdeglobals`/`kdedefaults`/`none`),
    `effective_theme`, explicit `kdeglobals_theme`, `kdedefaults_theme`, and
    `preexisting` (`manual`/`absent`) for each of the three IDs. Preserves
    pre-existing `$state/backup` byte-for-byte untouched.
  - Captures first manual copies of all three IDs in `$displaced` even when
    bytes match the build, and preserves them across repeated updates, local
    edits, and interrupted updates.
  - On `uninstall.sh`: restores `$state/backup` first; when
    `backup_predated=1` and the pre-adoption selection was a manual Lavender
    variant, restores that selection in `kdeglobals` before restarting Plasma
    (without assuming or requiring deleted old `WhiteSur` folders) and retires
    `$state/icon-adoption` into `$keep/`. Inspects the surviving effective icon
    selection (`kdeglobals` + `kdedefaults/kdeglobals`): if a managed variant
    would lose its only usable copy (including base `WhiteSur-lavender` when
    `-light` or `-dark` is selected, or when local edits prevent restoring a
    displaced original), retains the required set with a retryable record.
    Also cleans up `$state/icon-adoption` on early exit after a step-1
    interrupted install (caught and verified by finding 7's step-1 test).

### Suites run and limits

- `dev/test_icons_phase1.py`: **42/42 passed** (disposable `/tmp` only).
- `dev/check-style.sh`: **135/135 regions pixel exact**.
- `dev/check-quick.sh`: **29/29 Qt Quick checks passed**.
- `dev/test-install.sh`: **448/448 passed** (private D-Bus, throwaway homes;
  includes all 367 prior checks + 81 new `#110` checks covering fresh install,
  apply, dry run, live-desktop manual Lavender adoption with legacy `WhiteSur`
  backup and missing old `WhiteSur`, repeated updates, local edits, interrupted
  update recovery, independent selection of `WhiteSur-lavender`, `-light`, and
  `-dark` with base dependency retention, repeated undo, and bad-upstream
  refusal).
- Real non-`M9_PREBUILT` throwaway-home round trip: **PASS** (25.99 s install,
  5.07 s uninstall).
- **Sandbox limits (not verified here — must run from the user's terminal):**
  `dev/check-plasma.sh` failed inside the sandbox due to nested `kwin_wayland`
  / Wayland DRM sandbox restrictions (`dev/shots/plasma-platinum-desktop.png`
  not produced); `dev/test-install-live.sh` (updated with icon install/apply/undo
  assertions) has the same nested-KWin requirement and was not run in the
  sandbox. Physical-display visual review and live desktop install remain
  untouched and unverified.

## 2026-11-22, Antigravity (Gemini 4 Neon) — Phase 1 WhiteSur Lavender builder fixes (#101–109, #111)

Fixed and verified all ten Phase 1 builder findings (`#101–109`, `#111`) in
`icons/whitesur-lavender.py`, `icons/build-whitesur-lavender.sh`,
`icons/README.md`, and `docs/REFERENCE.md` (working tree, uncommitted). `#110`
was intentionally not started and awaits user approval for Phase 2. Nothing was
installed, committed, or pushed; the upstream clone (`../WhiteSur-icon-theme`,
clean at `73d8040da51a9ed74e47c7366e7e9ff437601a5c`) and `~/.local/share/icons`
were not modified.

### Findings addressed (working tree)

- **#101 · P1 · fixed (working tree).** Rewrote the build pipeline to export,
  patch, assemble, and verify all three themes in a fresh private `0700`
  staging directory before touching `OUTPUT_DIR`. Destination validation runs
  before any writes (and again under an exclusive per-destination `flock` in
  `/tmp/macos9-whitesur-locks-<uid>/`): rejects symlinks anywhere in
  `OUTPUT_DIR` or its existing parent chain, refuses writing into/across the
  upstream clone, refuses project root / `.git` / `reference/` and any
  non-ignored or tracked project path (handling `-light`'s symlinked `places`
  dir on rebuilds), and refuses overwriting any existing `WhiteSur-lavender*`
  directory lacking a valid `.macos9-whitesur-lavender-build` ownership stamp.
  Publish copies into a same-filesystem private `.whitesur-lavender-incoming.*`
  dir, swaps atomically via `os.rename`, and rolls back all three previous
  themes on mid-swap failure. Sets `umask 022` so published dirs are `0755`
  (not world-writable).
- **#102 · P1 · fixed (working tree).** Runs `git`, `tar`, `python3 -I`, and
  upstream `bash --noprofile --norc ./install.sh` under `env -i` with a small
  explicit environment (`PATH=/usr/local/bin:/usr/bin:/bin`, `LC_ALL=C`,
  `LANG=C`, `TERM=dumb`, private `HOME`/`XDG_*`/`XDG_RUNTIME_DIR`/`TMPDIR`, no
  `DISPLAY`/`WAYLAND_DISPLAY`/`DBUS_SESSION_BUS_ADDRESS`/`DESKTOP_SESSION`),
  passes `-n WhiteSur` explicitly, and verifies that staging contains only the
  exact three expected theme IDs before publishing.
- **#103 · P2 · fixed (working tree).** Pins and enforces full commit
  `73d8040da51a9ed74e47c7366e7e9ff437601a5c` (fails if upstream `HEAD` differs),
  archives only that pinned commit (never `HEAD`), reports that single verified
  full commit ID, verifies all 15,971 upstream export symlinks stay inside the
  export root, and rejects symlinked generator inputs/targets.
- **#104 · P2 · fixed (working tree).** Resolves `UPSTREAM_CLONE`, `OUTPUT_DIR`,
  and `TMPDIR` once relative to the caller's working directory, rejects empty
  arguments / unknown options / extra arguments / tabs and newlines, and patches
  upstream `install.sh` quoting on `THEME_DIR`, `${SRC_DIR}/src/status/...`,
  and the `-light`/`-dark` `cd "${dest}"` symlink blocks.
- **#105 · P2 · fixed (working tree).** Pins the exact 25-file manifest,
  per-file SHA-256 digests, and per-file expected source paints in
  `colors/color-purple/`, plus pinned SHA-256 digests for `install.sh`,
  `COPYING`, `AUTHORS`, `plasma/places/{16,22,24}/start-here.svg`, and
  `src/status/32/start-here.svg`. Validates XML syntax, SVG namespace,
  `xmllint --nonet --noout`, `rsvg-convert` rendering, and `bash -n` on patched
  `install.sh` before publishing anything into the export tree (zero leftover
  `colors/color-lavender` on failure). `--verify` checks all 25 final bytes in
  all three themes and GTK3 resolution at 64 px. Updated `icons/README.md` to
  match these exact checks.
- **#106 · P2 · fixed (working tree).** Replaced `THEME_VARIANTS[9]` with the
  literal suffix `themes+=('-lavender')`, matched the full `THEME_VARIANTS`
  declaration plus pinned `install.sh` digest, and verified staged theme IDs,
  `index.theme` `Name`/`Inherits`/directories, and all 25 folder payloads.
- **#107 · P2 · fixed (working tree).** Switched mapping to `#f299ff -> #ddddfe`,
  `#e791f3 -> #b5b4f9`, `#c75cd6 -> #7e7dd9`, and recorded the verified
  `reference/finder-rename.png` crop samples and coordinates in
  `docs/REFERENCE.md`. Visual comparison below.
- **#108 · P2 · fixed (working tree).** Passes `-p` (`--kde-plasma`) to
  upstream `install.sh` for `places/{16,22,24,scalable}/start-here.svg`, AND
  derives `src/status/32/start-here.svg` in the export from upstream's
  `plasma/places/24/start-here.svg` (`width="32" height="32"`, `#f2f2f2` so
  `-light` recolors it to `#363636`) because upstream's `-p` omits `status/32`
  and GTK/KIconLoader resolved 32 px `start-here-kde-plasma` to the Apple logo
  in `status/32/start-here.svg`. Verified all 18 GTK3 lookups (`16, 22, 24, 32,
  48, 64` px across all 3 themes) resolve to KDE Plasma artwork with zero Apple
  logo paths.
- **#109 · P3 · fixed (working tree).** Separated script license
  (`BSD-2-Clause` in `icons/whitesur-lavender.py`,
  `icons/build-whitesur-lavender.sh`, and `icons/README.md`) from derived
  artwork terms (`GPL-3.0-only`, removing the unverified `GPL-3.0-or-later`
  claim). Patched `install.sh` to install verbatim upstream `COPYING`,
  `AUTHORS`, and a dated `LAVENDER-NOTICE.txt` into all three built themes.
- **#111 · P3 · fixed (working tree).** Normalizes all 64 pinned upstream
  `src/` SVGs lacking `xmlns="http://www.w3.org/2000/svg"` in the disposable
  export (each checked with `ElementTree`, `xmllint --nonet --noout`, and
  `rsvg-convert`), and checks XML syntax and `{http://www.w3.org/2000/svg}svg`
  root namespace separately across every physical SVG in the staged trio.
- **#110 · P2 · open (Phase 2).** Not started; awaiting user approval.

### #107 visual comparison (`reference/finder-rename.png` vs rendered 32×32 SVGs on `#FFFFFF`)

Artifacts (ignored, private): `dev/build/icons-compare-107/`
(`folder-side-by-side-1x.png`, `folder-side-by-side-4x.png`,
`user-identity-side-by-side-1x.png`, `user-identity-side-by-side-4x.png`).

- **Reference crop** (`reference/finder-rename.png` x=696–730, y=370–404, white
  `#FFFFFF` backdrop): lit bevel `(704,376) = #DDDDFE` `(221,221,254)`, exposed
  front face `(709,381) = #BFBFFA`, `(711,388) = #B5B4F9` `(181,180,249)`,
  `(717,388) = #AEADF7`, dark edge `(720,385) = #7E7DD9` `(126,125,217)`.
- **`folder.svg` at 32×32 on `#FFFFFF`:**
  - Exposed front face center `(16,20)`: before `#9999FF` `(153,153,255)` (delta
    `(-28, -27, +6)` vs `#B5B4F9`; `tools/compare.py diff` max diff 28) → after
    `#B5B4F9` `(181,180,249)` (delta `(0, 0, 0)`; `tools/compare.py diff` 0/1
    differing px, max diff 0).
  - Exposed front face region (`x=6..25, y=14..24`, excluding backdrop/shadow):
    before R `150–153`, G `150–153`, B `239–255` → after R `174–181`, G
    `173–180`, B `234–249` (matches Finder face range `#AEADF7`–`#B5B4F9`).
  - Upper tab (`x=5..11, y=7..8`): before R `130–134`, G `130–134`, B `215–216`
    → after R `153–156`, G `152–155`, B `210–211`.
  - Bottom rim (`x=6..25, y=25..26`): before R `145–160`, G `145–160`, B
    `242–255` → after R `172–186`, G `171–185`, B `236–249`.
- **`user-identity.svg` at 32×32 on `#FFFFFF`** (exercises `#f299ff → #DDDDFE`
  and `#c75cd6 → #7E7DD9`, excluding white emblem):
  - Upper lit region `(16,4)` vs `#DDDDFE`: before `#C6C6FC` `(198,198,252)`
    (delta `(-23, -23, -2)`) → after `#D7D7FC` `(215,215,252)` (delta `(-6, -6,
    -2)`, error reduced by 17 in R/G).
  - Lower dark rim `(16,29)` vs `#7E7DD9`: before `#6767CC` `(103,103,204)`
    (delta `(-23, -22, -13)`) → after `#7F7ED9` `(127,126,217)` (delta `(+1,
    +1, 0)`, max channel error reduced from 23 to 1).

### Checks run and built trio stats (`dev/build/icons/`)

| Theme ID and index Name | Recolors matched / GTK 64 px | Resolved files | Physical symlinks | Physical SVGs / missing xmlns | Broken or escaping links | Cache validation |
|---|---|---:|---:|---:|---:|---|
| `WhiteSur-lavender` | 25 / 25 | 55,034 | 15,981 | 11,541 / 0 | 0 | passed (1,099,664 B) |
| `WhiteSur-lavender-light` | 25 / 25 | 55,034 | 1,834 | 1,452 / 0 | 0 | passed (1,099,664 B) |
| `WhiteSur-lavender-dark` | 25 / 25 | 55,034 | 6,469 | 7,333 / 0 | 0 | passed (1,099,664 B) |

*(Resolved file count rose by +4 per theme from 55,030 to 55,034 due to
`COPYING`, `AUTHORS`, `LAVENDER-NOTICE.txt`, and
`.macos9-whitesur-lavender-build`; physical SVGs changed from 20,330 to 20,326
and symlinks rose by +4 because `-p` makes `places/scalable/start-here*.svg`
relative symlinks to `../16/start-here.svg` in base and dark.)*

- **Phase 1 automated test suite (`test_icons_phase1.py`): 38/38 passed, 0
  failed** covering: unowned-dir refusal, symlink destination/parent refusal,
  upstream-tree refusal, trackable project/reference/`.git` refusal, pre-fix
  unstamped `dev/build/icons` refusal, 7 bad-input CLI cases, unpinned commit
  refusal, simultaneous spaces in `OUTPUT_DIR` and `TMPDIR` with poisoned env
  (`remove=true`, `name=Hijacked`, `black=true`, `bold=true`,
  `alternative=true`, `DESKTOP_SESSION`, `DISPLAY`, `WAYLAND_DISPLAY`,
  `DBUS_SESSION_BUS_ADDRESS`, `GIT_DIR`, `GIT_WORK_TREE`, `BASH_ENV`),
  relative `UPSTREAM_CLONE` and `OUTPUT_DIR` (`result`), failed rebuilds
  leaving owned output untouched, simulated mid-publish rename failure rollback,
  owned rebuilds (both in scratch and default `dev/build/icons/`), concurrent
  writers serialized via `flock`, all `#103`/`#105`/`#106` direct generator
  fault injections (zero leftover `color-lavender`), shifted `THEME_VARIANTS`
  still producing `WhiteSur-lavender*`, `#111` 20,326/20,326 SVG namespaces +
  negative check, `#108` 18/18 GTK3 launcher lookups, `#109` notices/headers,
  and untouched upstream checkout.
- **Limits:** Sandbox/offscreen verification only; not installed into
  `~/.local/share/icons`; not tested in live Plasma or reviewed on physical
  displays; `#110` install/apply/update/undo integration is pending Phase 2;
  the five unrelated C++/Plasma/installer suites were not re-run because no
  files outside `icons/` and `docs/REFERENCE.md` changed.

## 2026-11-22, Claude (Opus 5.5) — verification of WhiteSur Lavender findings #101–111

Reviewed Astra's findings against the uncommitted `icons/` files. No code changed, nothing installed, live desktop untouched.

- **Reproduced:** #101 and #104 (an output path with spaces failed with exit 2, after the existing theme marker was deleted), and #102 (`remove=true` produced 0 themes, exit 0, and printed "Built").
- **Confirmed in code or built output:** #103, #105, #106 (hard-coded index 9), #107 (measured separately from `finder-rename.png`), #108 (16, 22, and 24 px launcher aliases resolve to `start-here.svg`), #109 (`GPL-3.0-or-later` header), and #110 (`Theme=breeze`, no WhiteSur handling in install, uninstall, or common scripts).
- **Accepted from Astra's evidence, not re-run:** #111 and the fault-injection details for #103, #105, and #106.
- Fix #101 and #102 first. Treat #110 as a separate phase after the builder is safe, because it changes install and undo behavior.

## 2026-11-22, Codex (GPT-6) — WhiteSur Lavender working-tree audit

Reviewed the three uncommitted files in `icons/` on `8b5c251`, decision 7,
the install and undo paths, and the clean sibling WhiteSur checkout. Its
`2026-09-10` tag and detached HEAD both resolve to
`73d8040da51a9ed74e47c7366e7e9ff437601a5c`. Upstream line references
below refer to that revision. Builds and fault tests used disposable exports
and destinations in the network-disabled sandbox.

### Confirmed findings

- **#101 · P1 · open — A rebuild deletes the previous output before it has a replacement.**
  `icons/build-whitesur-lavender.sh:13–15` recursively removes the three IDs
  in any caller-supplied destination. It checks neither ownership nor the
  resolved parent. An ordinary failed build in a scratch destination with
  spaces erased a pre-existing marker and left a base theme, an incomplete
  light theme and no dark theme. A link in the destination's parent chain
  directs the same operations to its target. A custom destination under the
  source repo can also expose artwork to Git (`git check-ignore` rejected
  `icons/WhiteSur-lavender/places/scalable/folder.svg` as an ignored path).
  Build all three in a fresh private staging directory, verify them together,
  and publish with rollback. Resolve and check the destination before any
  writes. Refuse to replace unowned output, to write into the upstream tree,
  or to publish into a trackable project path. Keep manual-copy adoption in
  the project installer. Serialize writers to the same destination.

- **#102 · P1 · open — Inherited shell variables can turn a build into an uninstall.**
  `icons/build-whitesur-lavender.sh:15` changes HOME and unsets the two
  displays but passes the rest of the caller's environment. Upstream
  `install.sh:222,336,341–352` reads `remove` and `name` from that environment.
  Against an empty scratch destination, exported `remove=true` selected
  uninstall for all 30 IDs, returned 0 and printed “Built” with zero output
  themes. The removal branch recursively deletes existing directories.
  In a separate empty destination an exported `name` changed all three output
  IDs and also returned 0. Start the reviewed builder with a small explicit
  environment, fixed tool path, private HOME/XDG/runtime and no session bus.
  Require exactly the expected three IDs before publishing.

- **#103 · P2 · open — The builder executes whichever revision HEAD currently names.**
  `icons/build-whitesur-lavender.sh:11,15–16` archives HEAD, executes the
  exported installer, then queries HEAD again for the success message.
  There is no comparison against the reviewed commit in `icons/README.md:5–6`.
  This follows directly from those three commands. The second query can also
  label the build with a different revision if the checkout moves. Changing
  HOME does not confine the shell's filesystem access. The generator at
  `icons/whitesur-lavender.py:29–33,43–49` follows source links during copying
  and follows the installer path for writing. At the pin the installer and
  25 inputs are regular files, and all 15,971 tracked symlinks resolve inside
  the checkout. No escape was observed. Archive and report one verified full
  commit ID. Make an upstream bump an explicit review of the installer,
  file types and link targets. Reject linked generator inputs or paths that
  resolve outside the export before writing. Restrict build writes to
  staging if executing the upstream script.

- **#104 · P2 · open — Relative paths and paths containing spaces break the build.**
  `icons/build-whitesur-lavender.sh:8–15` interprets a relative output in
  the caller's directory, then passes it to upstream after changing directory.
  With `result` the requested directory ended empty and the command exited 1.
  With an absolute output containing spaces the light build exited 2 at
  upstream `install.sh:108` (unquoted `cd`). With a space only in TMPDIR,
  it exited 1 at upstream line 98 (unquoted source path). Line 177 repeats
  the destination issue. The private export was cleaned up in all three cases.
  Resolve caller paths once, and correct the pinned script's quoting in
  the export or give it controlled, whitespace-free internal paths and
  publish separately. Exercise spaces in both output and TMPDIR.

- **#105 · P2 · open — The palette guard accepts missing, unconverted and malformed assets.**
  `icons/whitesur-lavender.py:33–41` checks the union of three matched
  strings across a glob. In a disposable export, dropping `folder.svg` and
  changing the accent in `folder-cloud.svg` to `#d65fce` let both generation
  and upstream assembly exit 0. All three themes contained the stock folder
  and the unrecolored cloud. A separate truncated SVG passed generation.
  Removing a color everywhere did produce the documented error. That failure
  and a changed installer anchor both left `color-lavender` behind when the
  generator was run directly. Verify the pinned file manifest and each input's
  expected paints or digest, parse and render the products, and check final
  installed paths against the expected bytes. Validate all inputs and patch
  anchors before publishing a complete generated directory and installer.
  Update the guarantee in `icons/README.md:12` to match those checks.

- **#106 · P2 · open — A compatible-looking installer change silently selects Nord.**
  `icons/whitesur-lavender.py:45–48` appends Lavender but selects array
  index 9. Inserting a variant before pink in a test copy preserved every
  text anchor. The generator and installer both exited 0, producing only
  `WhiteSur-nord`, `-light` and `-dark`. Select the literal Lavender suffix
  or resolve it by name. Verify the three resulting IDs, indexes and folder
  payloads before reporting success.

- **#107 · P2 · open — The folder face uses the control palette, visibly darker than the Finder folder.**
  `icons/whitesur-lavender.py:16–17` uses the scroll-box ramp documented at
  `docs/REFERENCE.md:93`. In the native `reference/finder-rename.png` crop
  x=696–730, y=370–404, the body includes `#BFBFFA` at (709,381),
  `#B5B4F9` at (711,388) and `#AEADF7` at (717,388). The light shade is
  `#DDDDFE` at (704,376) and the dark edge is `#7E7DD9` at (720,385).
  Seven 35×35 crops in the capture matched byte for byte, including the
  cited folder. The current scalable WhiteSur `folder.svg` rendered at 32×32
  has an opaque body sample of `#9999FF` at (16,20). Against the middle
  Finder sample its RGB difference is (−28, −27, +6), confirmed by
  `tools/compare.py diff` on the two 1×1 samples.

  | Upstream paint | Current target | Measured folder target |
  |---|---|---|
  | `#f299ff` | `#CCCCFF` | `#DDDDFE` |
  | `#e791f3` | `#9999FF` | `#B5B4F9` |
  | `#c75cd6` | `#6666CC` | `#7E7DD9` |

  Record the folder samples and coordinates in the measured reference when
  fixing this. Render before and after at 1×, using the scalable folder at
  32 px and the same white backdrop as the capture. Put the crops side by
  side and compare RGB ranges in like regions of each shape: exposed front
  face, lit bevel and dark rim. Exclude background, shadows and emblems from
  body samples. Report representative pixels and changes in channel error.
  WhiteSur's silhouette and overlays differ, so a whole-crop difference
  measures geometry as well as color. The plain folder uses only the middle
  source paint. Also render `user-identity.svg`, which exercises the other
  two substitutions. Retain WhiteSur artwork and keep the capture private.

- **#108 · P2 · open — The project's neutral launcher resolves to the Apple logo.**
  `icons/build-whitesur-lavender.sh:15` omits upstream's KDE option.
  The layout requests `start-here-kde-plasma` at
  `plasma/look-and-feel/platinum.desktop/contents/layouts/org.kde.plasma.desktop-layout.js:38`.
  Its 16 px alias resolves to WhiteSur's default `start-here.svg` in the
  generated themes. Upstream identifies that image as the Apple logo at
  `install.sh:34`. A scratch build with `-p` gave the KDE artwork in all
  three aliases, including the expected dark recolor. Pass the KDE option
  or supply the agreed neutral launcher, and check the resolved launcher
  at panel sizes. This finding concerns the built output. Git contains
  no new logo asset.

- **#109 · P3 · open — The artwork license notice claims an unverified grant.**
  `icons/whitesur-lavender.py:7` labels derived WhiteSur artwork
  `GPL-3.0-or-later`, whereas `icons/README.md:4,13` says GPL-3.0.
  The pin includes GPL version 3 in `COPYING` and names Vince Liuice in
  `AUTHORS`. The reviewed material gives no project-specific later-version
  grant for the 25 inputs. The example grant in the license appendix is a
  template. Upstream `install.sh:56` comments out its notices copy, and all
  three outputs lack both files. Identify the generator's own license
  separately, describe only the evidenced artwork terms, and include
  upstream's notices plus source revision and a dated recoloring notice
  with any distributed derivative. This was a private local build.

- **#110 · P2 · open — Install, apply, update and undo have no Lavender integration.**
  `install.sh:192–205` places cursors, wallpapers and the global theme but
  has no icon-theme build or placement. The target list at
  `scripts/common.sh:145–159` has none of the three IDs and
  `uninstall.sh:385–388` skips unrecognized targets.
  `plasma/make-plasma.py:612` emits `Theme=breeze`, confirmed in
  `plasma/look-and-feel/platinum.desktop/contents/defaults:7–8`.
  Consequently a fresh install supplies no Lavender theme, applying Platinum
  advertises Breeze, updates skip the manual icons, and undo has no record
  of their contents. This is the pending integration identified in PLAN.

  Build and verify the pinned trio before changing any install targets.
  Add the three directory IDs under `$XDG_DATA_HOME/icons` (default
  `~/.local/share/icons`) to the existing manifest, displacement and restore
  machinery. Preserve relative symlinks and capture the first manual copy of
  each existing ID even when its bytes equal the build. Record absences.
  Install-only should preserve selection. Make the generator and shipped
  global defaults select `WhiteSur-lavender` on apply. Preserve the original
  manual directories across repeated updates and later user edits.

  For this upgrade, record the effective icon selection and where it came
  from before adopting Lavender. A pre-existing Platinum config backup can
  predate the manual switch (`install.sh:211–225`). Preserve that backup
  and account separately for the manual icon state. Undo must put back the
  same-ID manual copies and usable selection, including explicit versus
  inherited settings. Inspect the config that will survive restoration
  (`kdeglobals` and `kdedefaults/kdeglobals`). If a managed selection would
  lose its only usable copy, retain it with a retryable record. Both light
  and dark link into the base, so keep those dependencies together. Never
  assume the removed old WhiteSur folders exist or require them for undo.
  Test fresh install, manual Lavender already selected, legacy selection in
  an older Platinum backup, plain update, apply, independent selection of
  each variant, interrupted update, local edits, dry run and repeated undo.
  Check manifest performance before wiring in `place_dir`: the built trio
  has 44,619 physical files and links, and `record_sums` calls the linear
  `manifest_has` for each entry (`scripts/common.sh:295,396–399`).

- **#111 · P3 · open — Some copied upstream SVGs lack the SVG namespace.**
  `icons/build-whitesur-lavender.sh:15` copies these unchanged from the
  upstream install path. For example, pinned
  `src/places/16/folder-vbox.svg:1` declares a bare `svg` element. All
  20,330 physical SVG files parsed as XML. In 127 files (118 distinct byte
  sequences) the root's expanded name was `svg` instead of
  `{http://www.w3.org/2000/svg}svg`. This is an upstream format defect
  outside the 25 recolors. librsvg accepted the sample. Report the affected
  inputs upstream and document the exception or normalize them in a
  reviewed export patch. Check the SVG namespace separately from XML syntax.

### Pinned output and limits

| Theme ID and index Name | Recolors matching expected bytes / rendered / found by GTK at 64 px | Resolved file paths | Physical symlinks | Broken or escaping links | Cache validation |
|---|---|---:|---:|---:|---|
| WhiteSur-lavender | 25 / 25 / 25 | 55,030 | 15,979 | 0 | passed |
| WhiteSur-lavender-light | 25 / 25 / 25 | 55,030 | 1,834 | 0 | passed |
| WhiteSur-lavender-dark | 25 / 25 / 25 | 55,030 | 6,467 | 0 | passed |

All three indexes inherit `hicolor,breeze`. All 86 listed directories and
sections exist per index, including 43 scale-2 entries. Each 1,099,664-byte
icon cache passed `gtk-update-icon-cache --validate`. Each recolor passed
`xmllint --nonet --noout` and librsvg rendering. The source-to-output byte
comparison accounted for all three accent replacements. The 24 embedded PNG
shadows contain only grayscale visible pixels. A separate scan of every
scalable places SVG name in each variant found the old accent literals only
in 46 upstream color-specific paths: 28 `purple-*`, 17 `folder_color_purple*`
and `folder-violet.svg`. None belongs to the 25 Lavender assets.

The wrapper's private `mktemp -d` and quoted EXIT cleanup operated on the
export. The default output is Git-ignored. The source checkout is a sibling,
and Git lists only the three new text files under `icons/`. No new upstream
tree or Apple artwork is staged or tracked. Independent authorship of every
upstream asset was outside the available evidence.

The user's stated manual installation and selection were inputs to the undo
review. The live files, saved live config, desktop appearance, future releases
and an actual install/apply/uninstall round trip were not verified. Installer
integration was traced in source. The five unrelated project suites were not
run. No additional suspected issues were assigned finding numbers.

## 2026-11-22, Codex (GPT-6) — #99 and #100 follow-up, checkpoint 5 passed

Audited the uncommitted follow-up against the checkpoint 4 working tree on
`dc8b76f`. No new findings in the exercised cases.

- **#100, fixed in the working tree.** `styleWatcher()` now checks the result
  of `qobject_cast<QApplication *>` and captures that pointer in the shutdown
  callback. There are zero evaluations of `qApp` in the function. With
  the Quick plugin and test executable built with nonrecovering UBSan, a
  plain QGuiApplication constructed an actual inactive PlatinumItem through
  the QML engine and exited 0 without diagnostics. The QApplication teardown
  probe also exited 0 with zero top-level widgets after creating a late item.
- **#99, fixed in the working tree.** The three maximize signals update
  border state. Applied `bordersChanged` drives button and title-bar layout,
  as does a width change. Initialization, font changes and reconfiguration
  still run the explicit layout path even if the borders stay the same.
  The preview probe held back auto-apply, resized, and explicitly applied
  a cloned state with further client width notifications suppressed. A
  function-entry counter in test copies showed checkpoint 4 missed the
  applied-border relayout. The fixed build observed it on both maximize
  and restore. Its (frame width, title width, right edge) results were
  (415, 415, 411) on open, (434, 434, 430) after maximize and
  (453, 453, 449) after restore. Both fontChanged and reconfigured caused
  fresh layouts at the same 453 px width. The uninstrumented preview
  test recorded 6 maximize damage signals and 1 unchanged-border relayout
  damage signal, as at checkpoint 4. This isolates the missing callback;
  the preview did not reproduce a visibly clipped button.
- Sandbox suites passed 135/135 widget regions and 29/29 Qt Quick checks.
  All **200/200** decoded RGBA images matched the validated source baseline
  at 1, 1.25, 1.5, 1.75, 2, 2.25, 2.5 and 3×, including translucent
  fields/dialogs, fixed barber phase, and the decoration press/drag-off pairs.
- Evidence is in `dev/build/audit-baseline/checkpoint5/` and
  `checkpoint5-suites/` under the same baseline directory. Archived
  checkpoint 4 D-Bus logs are in `checkpoint5/checkpoint4-dbus-evidence/`.
  The new `test-nested-99.py` builds a test copy of the decoration and
  checks title width and the rightmost visible button edge during real
  virtual-KWin paints. The instrumented plugin compiled in build-only mode.
  Physical displays, X11 clients, and constrained windows are outside this probe.
- The user ran all three final private-D-Bus suites outside the sandbox.
  The saved logs in `dev/build/audit-baseline/dbus-suites-final/` show
  19/19 Plasma checks, 367/367 install checks, and 37/37 live install
  checks. Each recorded exit code is 0.
- The user's original #99 nested-KWin run reached open, maximize, restore,
  horizontal maximize, vertical maximize, and a second restore with correct
  geometry. The resize action left the frame at its previous size. The
  probe failed with `No matching paint for resize`
  (`dev/build/audit-baseline/nested-99-ksy7xuv4/kwin.log`).
- Claude ran a scratch copy against the same decoration with only the resize
  action changed to assign a fresh frame geometry object. The user reported
  PASS across all seven steps and 23 paints. At resize the frame was
  708 × 438 px, the title was 708 px wide, and the right edge of the
  rightmost button was at 704 px. Codex applied that same one-line change
  to the saved probe and checked it with `python3 -m py_compile`. The runtime
  result comes from Claude's corrected copy.

## 2026-11-22, Claude (Opus 5.5) — verification of Gemini's review findings #99 and #100

Audited: #99 and #100 against the uncommitted working tree on top of `dc8b76f`, compared with `dc8b76f`. No theme code was changed, nothing was installed, and the live desktop was not touched. Gemini's "clean" verdicts for the other findings were not re-tested here.

- **#100 · P2 · confirmed, open.** `styleWatcher()` evaluates `qApp`, a `static_cast<QApplication *>`, before checking the application type. A UBSan build reported invalid downcasts at `style/quick/platinumitem.cpp:25:45` and `:25:65` when a `QGuiApplication` created a `PlatinumItem`. The same probe on `dc8b76f` reported none. Use the `qobject_cast` result and never `qApp` in this function.
- **#99 · P2 → P3 · partly confirmed, open.** The working tree did remove the `bordersChanged` relayout that `dc8b76f` had, and `previous != borders()` is not a safe test if borders are applied through a deferred next state. The reported wrong geometry **did not reproduce in real nested KWin 6.8.3**: across open, maximize, restore, horizontal maximize, vertical maximize, and resize, with a normal window and one with a maximum width, every decoration paint had the correct title bar width and right button position in both `dc8b76f` and the working tree (0 wrong paints). A deferred path outside these cases remains possible, and the connection is cheap, so restore it before committing. Gemini's suggested fix is reasonable, but it has not been implemented or tested.

Limits: nested KWin used its virtual backend and Qt Wayland clients only. X11 clients, clients that ignore a maximize size, the user's GPU, and physical displays were not tested.

## 2026-11-22, Antigravity (Gemini 4 Neon) — independent review of uncommitted C++ audit fixes (#85–98)

Audited: full working tree diff against `dc8b76f` (`decoration/platinum.{h,cpp}`, `style/platinum/{nineslice.h,sprite.h,slices.h,platinumstyle.cpp}`, `style/quick/{platinumitem.h,platinumitem.cpp,Platinum/ComboBox.qml}`, `tools/nineslice.py`, and `plasma/make-plasma.py`). Review only (no code modified, nothing installed, `dev/build/audit-baseline/` untouched). Built both `dc8b76f` and the working tree (`-O2` and ASan/UBSan) into an isolated scratch directory with zero compiler warnings.

### New regressions found (ranked by severity)

- **#99 · P2 · open — Removing `bordersChanged` → `updateButtonsGeometry` and checking `previous != borders()` breaks double-buffered `KDecoration3::DecorationState` geometry**
  - **Where:** `decoration/platinum.cpp:240–252` (regression from the `#96` change).
  - **Concrete failure:** In `libkdecorations3.so.6`, `Decoration::borders()` reads `currentState()->borders()` (offset `0xc0`), whereas `Decoration::setBorders()` writes `nextState()->borders()` (offset `0xb0`). With double-buffered state updates (the `KDecoration3` contract used by KWin Wayland, where `apply(nextState)` runs after `init()` or after client configure):
    1. After `init()`, `recalculate()` lays out buttons and `titleBar` against `currentState` borders `(0,0,0,0)` (`size().width() = 400`, `rightBtnR = 396`). When the compositor then calls `apply(nextState)` (growing `size().width()` to `412` and emitting `bordersChanged`), nothing is connected to `bordersChanged`, so `titleBar` stays `400` and the right buttons (`Zoom`/`Collapse`) stay **12 px too far left** (`396` instead of `408`).
    2. When `currentState` and `nextState` are distinct cloned states and a horizontal maximize drops borders `6 → 0` with `widthChanged(1000)` arriving before `apply(nextState)`: `previous != borders()` inside `maximizeChanged` is **false** (comparing `currentState` to itself), `widthChanged(1000)` lays out buttons for `1000 + 12 = 1012` (`rightBtnR = 1008`), and then `apply()` shrinks `size().width()` to `1000` and emits `bordersChanged` with no listener — leaving `titleBarW = 1012` and `rightBtnR = 1008` (**12 px past the right edge of the 1000 px window, clipping the Collapse button off-screen**).
    Offscreen `PreviewItem` hid this because it calls `apply(nextState)` synchronously inside `nextStateChanged`.
  - **Confirmed vs suspected:** **Confirmed** via `objdump` of `libkdecorations3.so.6` (`borders()`/`currentState()` at `0xc0` vs `setBorders()`/`nextState()` at `0xb0`) and a standalone `KDecoration3::DecorationBridge` probe comparing `dc8b76f` vs working tree: `dc8b76f` produced `412 / 408` after `init()+apply()` and `1000 / 996` after `maxH+widthChanged(1000)+apply()`; the working tree produced `400 / 396` and `1012 / 1008`. **Suspected (not tested in live KWin):** exact frequency of `init()` / `widthChanged`-before-`apply()` ordering in real `kwin_wayland` (`libkwin.so` imports `bordersChanged`, `nextStateChanged`, and `apply(DecorationState)`).
  - **Suggested fix:** Restore `connect(this, &KDecoration3::Decoration::bordersChanged, this, &Decoration::updateButtonsGeometry);`, connect `maximizedChanged`/`maximizedHorizontallyChanged`/`maximizedVerticallyChanged` directly to `&Decoration::updateBorders` (deleting `maximizeChanged`), and in `recalculate()` do `const auto previous = borders(); updateBorders(); if (previous == borders()) { updateButtonsGeometry(); }` so synchronous border changes lay out once via `bordersChanged`, non-border changes (`fontChanged`/`reconfigured`) still relayout, and deferred `apply()` updates geometry when `bordersChanged` fires. Zero pixel change at steady state; verify in nested KWin + offscreen preview.

- **#100 · P2 · open — `styleWatcher()` invokes `qApp` before `qobject_cast<QApplication *>`, causing undefined behavior (invalid downcast) in `QGuiApplication`-only apps**
  - **Where:** `style/quick/platinumitem.cpp:25` (regression from the `#94` change).
  - **Concrete failure:** `<QApplication>` defines `qApp` as `static_cast<QApplication *>(QCoreApplication::instance())`. Line 25 evaluates `qApp && quitting == qApp` **before** line 28 checks `qobject_cast<QApplication *>(QCoreApplication::instance())`. Every `PlatinumItem` constructed in a `QGuiApplication`-only Qt Quick application performs an invalid static downcast from `QGuiApplication *` to `QApplication *` (C++ undefined behavior). `dc8b76f` did not have this UB because `qApp` was only reached inside the `qobject_cast<QApplication *>` guard.
  - **Confirmed vs suspected:** **Confirmed** under UBSan (`-fsanitize=address,undefined` on working-tree `libplatinumquick.so` running a `QGuiApplication` QML `Switch` scene): `style/quick/platinumitem.cpp:25:45: runtime error: downcast of address ... which does not point to an object of type 'QApplication' (note: object is of type 'QGuiApplication')`.
  - **Suggested fix:** Check `auto *app = qobject_cast<QApplication *>(QCoreApplication::instance()); if (!app || QCoreApplication::closingDown() || quitting == app) { return nullptr; }` and use `app` (never `qApp`) inside `styleWatcher()`. Zero pixel change.

### Verification of #85–98

- **#85 — Clean.** All four `_platinum_*` dynamic property writes moved to GUI-thread signal handlers (`platinumitem.cpp:97–100`). Confirmed `crossThreadDynProps = 0` under `QSG_RENDER_LOOP=threaded` (both `-O2` and ASan/UBSan) and verified `_platinum_first`/`_platinum_last`/`_platinum_shortcuts` stay in sync after dynamic `Menu.removeAction()`. Follows Claude's verification note.
- **#86 — Clean.** `decorationCount` retains `activeShadow`/`inactiveShadow` across focus changes and resets both when the last `Decoration` is destroyed (`decoration/platinum.cpp:192–208, 334–341`). Follows Claude's verification note.
- **#87 — Clean.** `CT_HeaderSection` checks `option`, and `polish`/`unpolish` return early on `!widget` (`platinumstyle.cpp:759, 1905, 1951`). Confirmed all three survive without SIGSEGV. Follows Claude's verification note.
- **#88 — Clean.** `updateBusyTimer` (`platinumstyle.cpp:1794–1832, 1941–1944, 1966–1968`) lazily starts the timer only while `isVisible() && minimum() == maximum()`. Confirmed: 0 timers on visible determinate bars, stops immediately on parent tab switch (`QEvent::Hide`, 0 fires in 350 ms), restarts on `QEvent::Show`, stops on determinate range change, and cleans up in `unpolish()`. Follows Claude's verification note.
- **#89 — Clean.** Split into 21 property-specific signals (`platinumitem.h:17–58`, `platinumitem.cpp:92–123`). Confirmed 0 binding-loop warnings on a 30-item menu with shortcuts AND 0 `panel`/`ListView` binding-loop warnings during Platinum → Fusion → Platinum style switch **with the menu open** (an edge case previously untested). Confirmed `ToolTip` plain↔rich text transitions (`drawsTextChanged`). Hover across 20 menu items improved from 5,207 µs to 1,657 µs (3.1× faster). Follows Claude's verification note.
- **#90 — Clean.** Removed all three `Button` repaint connections (`decoration/platinum.cpp:493–497`) and skipped `paintTitle()` when `!repaintArea.isEmpty() && !repaintArea.intersects(titleBarRect())` (`:348–350`; all `paintTitle` drawing lies in `y ∈ [2, 17] ⊂ [0, 20)`). Follows Claude's verification note.
- **#91 — Clean.** Horizontal RLE `drawRow` in `nineslice.h`/`sprite.h`, `constexpr` tables in `slices.h`/`tools/nineslice.py`, `static constexpr` `pressedSlice` in `drawBevel`, span coalescing in `drawProgress` (with non-negative `(c - r - phase + 32) % 16`), 7-rect `drawSlider` groove, and single-pass `drawSpinBox`. Independently verified **0 differing pixels** across all 8 scales (`1, 1.25, 1.5, 1.75, 2, 2.25, 2.5, 3×`) against `dc8b76f`, including translucent `QPalette::Base` and `QPalette::Window` fills. Follows Claude's verification note.
- **#92 — Clean.** Cached on polished `QMenu`s via `_platinum_menuShortcutCache` invalidated on `ActionAdded`/`ActionRemoved`/`ActionChanged` and cleared in `unpolish()`. Confirmed pre-polish query, shortcut add/clear, visibility toggle, `\t` text edit, and `removeAction` all update menu width accurately. Follows Claude's verification note.
- **#93 — Clean.** `ComboBox.qml:42–55` decouples `platinumListWidthHint` from `control.width` and guards `!popup`. Confirmed closed 200-item `ComboBox` resize (50 steps) dropped from 27,969 µs (559.4 µs/resize) to 407 µs (8.1 µs/resize, 69× faster) while live same-count model rename still widens the popup (`81 → 262`). Follows Claude's verification note.
- **#94 — Shutdown leak fixed, regressed in #100.** Confirmed `After app.exec(): topLevelWidgets=0` (down from 1), and null `QApplication::style()` guards in `margin()`, `comboWidthHint()`, `updateImplicitSize()`, and `paint()` are clean, but `styleWatcher()` line 25 introduced #100.
- **#95 — Properly remains open.** Verified `RangeSlider.qml` is unchanged against `dc8b76f` (`groove`/`firstThumb`/`secondThumb` all `400×16`) and the translucent-capable black underlays in `drawField`/`drawModalFrame`/`drawMenuPanel` are untouched (0 differing pixels on translucent 50% white fills at all 8 scales).
- **#96 — Factory and signal cleanup clean, regressed in #99.** Confirmed the validating `K_PLUGIN_FACTORY` lambda (`decoration/platinum.cpp:43–50`) safely returns `nullptr` for empty args, null decoration, and `DecorationButtonType::Menu` while accepting valid `DecorationButtonType::Close` and `int(Close)`; `visibilityChanged` and `setSpacing(BoxGap)` moved out of `updateButtonsGeometry()` cleanly. Removing `bordersChanged` and checking `previous != borders()` introduced #99.
- **#97 — Clean.** `SC_GroupBoxLabel` computes `fm.boundingRect` lazily (`platinumstyle.cpp:884`), and `hitTestComplexControl` computes `scrollLayout` once while preserving `rtlFallback` and `upsideDown` swap via `scrollPart` (`:845–863, 958–979`). Confirmed 0 mismatches across all orientations, directions, and reversal settings. Follows Claude's verification note.
- **#98 — Clean.** `plasma/make-plasma.py:131` (`const(?:expr)? NineSlice<(\d+)>`) matches all 13 `constexpr NineSlice<K>` tables in `slices.h`, `tools/nineslice.py:117` matches `slices.h`, and a repo-wide grep found no other text parser for `slices.h`.

### Checks and limits

- Compiled `dc8b76f` and working-tree plugins (`-O2` and `-O1 -g -fsanitize=address,undefined`) into an isolated scratch folder: 0 compiler warnings.
- Ran offscreen widget pixel-diff across 8 scales (`1` to `3×`, including translucent palettes: 0 differing pixels on all 8 sheets), `#87`/`#88`/`#92`/`#97` behavior probes, `style/quick` probes (open-menu style switch, threaded render loop + ASan/UBSan, `QGuiApplication` UBSan, `ToolTip` rich↔plain toggle, `ComboBox` rename/resize, `Menu.removeAction`), and a `KDecoration3::DecorationBridge` double-buffered state probe + `libkdecorations3.so.6` disassembly.
- Limits: offscreen probes only; did not run nested `kwin_wayland`, live Plasma, or physical displays, and did not re-run the repo's `dev/check-*.sh` scripts to avoid writing to `dev/build/` or `dev/shots/`.

## 2026-11-22, Codex (GPT-6) — checkpoint 4 passed

Compared the uncommitted fixes to source baseline `dc8b76f`. Codex ran the
Qt Widgets (135/135) and Qt Quick (29/29) suites inside the network-disabled
sandbox. The user ran Plasma (19/19), install (367/367) and live install
(37/37) outside the sandbox with private D-Bus. All five exited zero.
`dbus-suites-final/` holds the successful rerun and
`dbus-suites-final-failed-1/` preserves the original #98 failure.

| Findings | Final working-tree result |
|---|---|
| #85 | Moved the four dynamic-property writes to GUI-side change notifications. The user's instrumented threaded virtual-KWin working-tree probe observed 16 active off-GUI paints, zero paint-time changes, 18 GUI positive controls and zero violations. With the original code, 16 such paints yielded 18 changes and 82 total violations. |
| #86, #87, #94 | Both shadows expire after the last decoration (one retained reference each before, zero each after). Null header-size, polish and unpolish calls completed. Constructing a Quick item late in shutdown leaves zero watcher widgets, previously one. |
| #88 | Only visible busy bars animate. Ten determinate bars delivered 210 timer events in a two-second baseline sample and zero after. Hidden busy bars went from 200 to zero, visible busy bars delivered 200 in both samples. These count timer deliveries. |
| #89, #93 | Property-specific notifications and a width-independent content hint stopped repeated row sizing. A 200-row combo went from 69,800 to zero implicit-size calls in 350 width assignments. Uninstrumented median time for 50 assignments was 58 ms before and 21 ms after (seven batches). The 30-row menu produced 29 shortcut-column binding-loop warnings before and zero after. |
| #90, #96 | Five hover cycles went from 20 to 10 damage signals, maximize from 15 to 6, and an unchanged-border relayout from 2 to 1. Ten width changes produced 40 signals in both builds. The press and drag-off frames matched, unchanged-border layout ran, and the factory accepted valid arguments and rejected empty arguments. |
| #91, #92, #97 | Run-length drawing, cached menu shortcut presence, and less repeated group-box and scrollbar layout work. Action invalidation passed after add, remove, visibility and shortcut edits. All 40 scrollbar target checks passed across both orientations, layout directions and reversal settings. |
| #95 | Open. The compact thumb candidate changed 45/152 Quick images at the five fractional scales. That change was reverted and the original thumb sizes and translucent underlays are present in the verified tree. |
| #98 | Both header declaration spellings parsed all 13 tables identically. The generator produced byte-identical tracked artwork and the final Plasma run passed. |

### Cost measurements

Offscreen at 1× with optimized builds. Each entry is the median of three
timed batches per build, alternating run order. Values are microseconds per
operation except the menu row, which times a batch of 1,000 size requests.
The decoration probe clips the painter to the damaged area. Full decoration
paint stayed close to its baseline. These are local CPU timings.
Raw logs and probe sources are in `dev/build/audit-baseline/final-costs/`.

| Operation (µs) | Before | After |
|---|---:|---:|
| full decoration | 21.617 | 21.926 |
| side decoration | 10.278 | 5.519 |
| progress | 135.069 | 7.485 |
| busy | 137.919 | 14.473 |
| slider | 74.151 | 4.137 |
| groupbox | 14.040 | 9.574 |
| combo paint | 12.576 | 4.763 |
| pressed spin | 14.681 | 3.513 |
| default button bevel | 6.489 | 5.002 |
| tree disclosure | 1.337 | 1.210 |
| scrollbar hit | 0.037 | 0.016 |
| 1000 menu sizes | 19,323.941 | 82.114 |

### Pixel comparison and limits

All 200 final PNGs matched the twice-rendered source baseline pixel for
pixel after RGBA decoding (228,376,750 pixels). At each of 1, 1.25, 1.5,
1.75, 2, 2.25, 2.5 and 3×, comparisons covered two widget sheets
(including the dedicated opaque/translucent field probe), 19 Quick frames
and four decoration frames. They cover normal, hover, pressed, disabled,
keyboard-focus, active/inactive and drag-off examples as applicable. Busy
progress used phase 4. Pressed and drag-off images visibly differed and each
matched its own baseline. Every requested scale passed for the captured cases.

Full-image comparisons used offscreen software rendering. The threaded #85
probe exercises menu-item painting. Physical-display fidelity, other GPU
rendering paths and user visual review of these fixes remain unverified.
The sanitizer probes passed for all three plugins with leak detection disabled.
Artifacts are under `dev/build/audit-baseline/`, including `final/`,
`final-suites/` and the working-tree patch `checkpoint-4.patch`.

## 2026-11-22, Codex (GPT-6) — #98 Plasma generator regression and #85 threaded verification

**#98 (P2), fixed in the working tree.** The #91 change to `constexpr` tables
broke the text reader in `plasma/make-plasma.py`. The user's final Plasma suite
exited 1 before rendering, in `nineslice("BevelNormal")`. Both install suites
exited 0 (367/367 and 37/37). Codex preserved and compared the complete
`dev/build/audit-baseline/dbus-suites-final-failed-1/` log directory before
editing. Changed only the reader regex under `plasma/`. Running the generator
produced zero tracked output differences. All 13 tables yielded identical
shapes at 81×43 from the original and current header spellings. A project
source search found one text reader. The remaining consumers compile the header
or emit it. Sandbox reruns passed 135/135 widget regions and 29/29 Quick checks.
Checkpoint 4 awaits a fresh set of all three private-D-Bus suite exits.

**#85, verified in the working tree.** The user ran both private, threaded
virtual-KWin probes outside the sandbox. Codex checked their client logs.
The negative control from `dc8b76f` recorded 16 active off-GUI paints, 18
dynamic property changes during those paints, and 82 total violations.
It detected all four original property writes. The working tree recorded
16 active off-GUI paints, zero changes during those paints, 18 GUI positive
controls and zero violations. The probe passed. Logs are under
`dev/build/audit-baseline/threaded-85-negative-JBA4Qa/` and
`dev/build/audit-baseline/threaded-85-normal-ksrc2w/`. This verifies the
exercised menu-item scene on the threaded render loop.

## 2026-11-22, Codex (GPT-6) — checkpoints 2 and 3, working tree

Working-tree fixes pending checkpoint 4: #85–94, #96 and #97. #95 remains
open. This updates the pre-fix summary above. For #85, inspection of
`style/quick/platinumitem.cpp` confirms the four dynamic-property writes
moved to GUI-side property notifications. The software-renderer pixel tests
cannot verify a threaded paint. The private virtual-KWin probe at
`dev/build/audit-baseline/test-threaded-85.sh` requires active off-GUI
paints, GUI property delivery, and zero writes or changes from paint. Its
negative control builds the original Quick plugin from `dc8b76f`.
Both instrumented builds and the shell syntax check passed. No threaded
runtime verdict yet.

Compared complete offscreen images with the two matched baseline runs.
#85 and #89/#93 each matched 152/152 Quick frames; #88, #87, #92 and #97
each matched 8/8 widget sheets. #86 matched 8/8 decoration sheets. #90
and #96 each matched 24/24 decoration sheets plus 8/8 pre-drag pressed
frames. #91 matched 160/160 widget/Quick frames; its final spin-arrow
change also matched 8/8 widget sheets. #94 matched 152/152 Quick frames.
The additional explicit field probe matched 8/8 with correct alpha
compositing. Widget and Quick suites passed 135/135 and 29/29 in both
checkpoints. The user has not yet visually reviewed the changes.

## 2026-11-22, Codex (GPT-6) — #95 remains open

The compact range-slider thumb candidate changed 45 of 152 Quick frames
against the validated `dc8b76f` baseline. All five fractional scales
(1.25, 1.5, 1.75, 2.25 and 2.5×) changed. Integer scales matched.
Moving the painted item's origin changes how its texture lands on physical
pixels. See `dev/build/audit-baseline/fix95/comparison.txt` and the two
image sets. Restored the pre-#95 sources. The translucent-capable black
underlays were preserved throughout.

## 2026-11-22, Codex (GPT-6) — checkpoint 1 suite baseline

Source `dc8b76f`. The user ran the private-D-Bus suites outside the sandbox.
The three logs in `dev/build/audit-baseline/dbus-suites-baseline/` contain
19 Plasma, 367 install and 37 live-install passes. All three exit files contain
zero. Codex's sandbox runs passed 135/135 widget regions and 29/29 Qt Quick
checks. These runs precede the fixes for #85–97.

## 2026-11-22, Claude (Opus 5.5) — verification of Gemini's C++ audit (#85–97)

Audited: findings #85–97 against commit `dc8b76f`. No theme code was changed, nothing was installed, and the live desktop was not touched. The original Gemini entry below is left as written; **the severities and fix notes in this section supersede it**.

Method: exported the commit to a scratch directory, built the plugins, and ran probes offscreen and in disposable nested KWin 6.8.3 (`--virtual`, threaded Qt Quick render loop, Qt 6.12.0). Instrumented copies were used for counts. Timings came from uninstrumented builds. The probes are not in the repo.

| # | Verdict | Severity | What to do with it |
|---|---|---|---|
| 85 | Partly confirmed | P1 → **P2** | Move the four `setProperty()` calls out of `paint()`. The full `QQuickItem` rewrite is not justified by this evidence. |
| 86 | Confirmed | P2 → **P3** | **Do not use the suggested `weak_ptr` fix.** Release both shadows when the last Platinum decoration is destroyed. |
| 87 | Partly confirmed | P2 → **P3** | Optional null guards. The null `viewport()` part is disproved. |
| 88 | Confirmed, cost overstated | **P2** | Run the timer only for visible busy bars. The range mismatch part is disproved. |
| 89 | Confirmed | **P2** | Split the notify signals. The `panel` binding loop was not reproduced. |
| 90 | Partly confirmed | P2 → **P3** | Delete all three `Button` repaint connections. Skipping `paintTitle()` helps only the side and bottom parts. |
| 91 | Confirmed | P2 → **P3** | Use run-length fills. Do not use image blits at fractional scales. |
| 92 | Confirmed | P2 → **P3** | Cache per menu. The cost is once per menu layout, not per frame. |
| 93 | Confirmed, root cause incomplete | **P2** | Fix with #89: the suggested fix alone leaves the per-row recalculation. |
| 94 | Partly confirmed | **P3** | Fix the watcher recreation. Parts 3 and 4 are not bugs. |
| 95 | Confirmed, fix unsafe | **P3** | Shrink the thumbs. **Keep the black underlay** in translucent-capable fills. |
| 96 | Confirmed, low impact | **P3** | Clean up. Check that a relayout still happens when borders do not change. |
| 97 | Confirmed by reading | **P3** | Clean up, keeping the reversed-bar and RTL routing. |

### Evidence

- **#85:** 44 of 44 `paint()` calls ran on the render thread, and all 44 ran inside the scene graph sync, while the GUI thread is blocked. That rules out the concurrent GUI-thread race the P1 rating relied on. `QPixmapCache::insert` and `find` both returned false off the main thread, so the suspected cache race cannot happen (the cache is simply skipped there). No crash or Qt thread warning appeared. Setting properties from the render thread is still a thread-affinity violation. The claimed abort on debug Qt was not tested.
- **#86:** The two shadows do outlive every decoration. In nested KWin, opening 6 windows created **2** shadows with the current code and **8** with the suggested `weak_ptr`, because the active shadow expires on each focus change and is rebuilt.
- **#87:** The three null-argument crashes reproduce (SIGSEGV), but no project caller passes null and the audit shows no Qt path that does. `setViewport(nullptr)` still leaves a non-null viewport, so the suspected viewport crash is disproved.
- **#88:** One idle bar fires its timer 10 times per second. Ten bars fire 100 timer events per second but still wake the thread only **10 times per second**, because Qt coalesces them, so the "~91 wakeups/s" figure counts timer events and not CPU wakeups. `QProgressBar::setRange(10, 5)` becomes 10..10, so the `<=` versus `==` mismatch cannot occur on a real bar.
- **#89:** The `platinumShortcutColumn` binding loop reproduces (13 warnings per load of the test scene). The `panel` loop did not appear across a Platinum → Fusion → Platinum switch with the menu closed; a switch with a menu open was not tested.
- **#90:** Hover produces 20 damage signals per 5 enter and leave cycles. Removing all three `Button` connections gives **10**, and Gemini's conditional version also gives 10, because KDecoration already emits its own. With them removed, press and drag-off still emit damage. In real KWin, a maximize's 15 damage signals became **1 to 4 `paint()` calls**. A full repaint is 4 calls (top, two sides, bottom), each repeating the title layout, so the `repaintArea` skip helps those 3 non-title parts. It cannot help button hover, because the buttons are inside the title bar.
- **#91:** Reproduced: progress 132 µs (Fusion 52), busy 133 µs (Fusion 79), slider 74 µs (Fusion 21). 132 µs is about 1.6% of a 120 Hz frame. Run-length fills matched per-pixel drawing exactly for 24 sprites at 25 offsets and 8 scales (1 to 3×). Image blits matched only at 1×, 2× and 3×, and differed at every fractional scale tested.
- **#92:** 1,000 items: 20.5 ms (Fusion 2.2 ms). The next `sizeHint()` took 1.7 µs, so the cost is paid when the menu is laid out.
- **#93:** Each width step of a closed combo costs **1.33 ms at 200 items** and 0.12 ms at 20. Each step also re-ran `updateImplicitSize()` about 216 times in the 200-item scene, which the suggested measurement split alone would not stop.
- **#94:** The recreated watcher widget is reproduced (one top-level widget left after `exec()`). A null `QApplication::style()` was not reproduced, and every cited use except the `updateActive()` check is behind `m_active`. The style name is `platinum` through the factory, so the comparison is correct. Qt removes destroyed event filters, so the missing `removeEventFilter` is not a leak (Qt behavior, not separately tested).
- **#95:** The full-width thumbs are confirmed in `RangeSlider.qml`. The "zero pixel change" claim for edge-only fills is **false for translucent colors**: a field with a 50% base renders `#808080` over white because of the black underlay, and would render `#FFFFFF` without it. `drawField` and `drawModalFrame` take caller colors. Only opaque fills such as `drawMenuPanel`'s are safe to change.
- **#96:** 15 damage signals per maximize and the factory crash on empty arguments both reproduce. The crash needs invalid arguments that the normal `Button::create` path never passes. Damage is coalesced as described in #90.
- **#97:** Confirmed by reading. `hitTestComplexControl` must keep going through the reversed-bar swap (#32) and the RTL fallback if `scrollLayout()` is shared.

### Limits

Nested KWin used its virtual backend, not the user's GPU or displays. Debug Qt, multi-window GPU stress, and a style switch with a menu open were not tested. Gemini's other timings (#90 paint times, #97) were not re-measured. No fix was implemented, so the suggested alternatives above still need their own pixel checks and suite runs.

## 2026-11-22, Antigravity (Gemini 4 Neon) — C++ performance, resource, latency, and stability audit

Audited: `decoration/` (`platinum.h`, `platinum.cpp`, `build.sh`), `style/platinum/` (`platinumstyle.h`, `platinumstyle.cpp`, `plugin.cpp`, `nineslice.h`, `sprite.h`, `slices.h`, `sprites.h`, `progress.h`, `tabs.h`, `menu.h`, `build.sh`), `style/quick/` (`platinumitem.h`, `platinumitem.cpp`, `build.sh`, and interacting `Platinum/*.qml`), and relevant C++ in `tools/` and `dev/` (`check-wallpaper.cpp`, `decoshot.cpp`, `quickshot.cpp`, `quickkeys.cpp`, `quickref.cpp`, `styleshot.cpp`, `check-quick.sh`), at commit `dc8b76f`. Audit only (no theme code modified, nothing installed). All three plugins were compiled (`-O2` and `-O1 -g -fsanitize=address,undefined`) into a separate scratch directory with zero compiler warnings, and exercised with offscreen Qt / KDecoration3 preview probes and microbenchmarks.

### Findings

- **#85 · P1 · open — `PlatinumItem::paint()` mutates QObject dynamic properties and invokes GUI-thread-only Qt Widgets/QPixmap APIs on the Qt Quick render thread**
  - **Where:** `style/quick/platinumitem.cpp:228–238`, `:255`, `:283` (also `style/platinum/platinumstyle.cpp:1416`, `dev/check-quick.sh:30–40`).
  - **Concrete failure / cost:** Under Qt Quick's threaded render loop (`QSG_RENDER_LOOP=threaded`, the default on Wayland/OpenGL/Vulkan in Plasma 6.8), `QQuickPaintedItem::paint()` executes on `QSGRenderThread`, not the GUI thread. `PlatinumItem::paint()` calls `this->setProperty(...)` four times on a GUI-thread `QObject`, synchronously dispatching `QDynamicPropertyChangeEvent` on the wrong thread (violating Qt's thread-affinity contract and aborting in debug Qt). It also calls `QIcon::fromTheme()`, `QApplication::palette()`, `QApplication::font()`, `QToolTip::font()/palette()`, `CE_MenuItem` (`mi->icon.pixmap(...)` constructing a `QPixmap`), and `PE_IndicatorTabClose` (`QFusionStyle` `QPixmap`) off the GUI thread. Because `dev/check-quick.sh` forces `QT_QUICK_BACKEND=software` (single-threaded `basic` loop), existing suites never exercised this path.
  - **Confirmed vs suspected:** **Confirmed** empirically that `QQuickPaintedItem::paint()` runs on `QSGRenderThread` under `QSG_RENDER_LOOP=threaded` (`thread != guiThread`) and that opening a Platinum Qt Quick `Menu` triggers 12 cross-thread `QDynamicPropertyChangeEvent` deliveries on `PlatinumItem` (`_platinum_first`, `_platinum_last`, `_platinum_combo`) in both `-O2` and ASan/UBSan builds. **Suspected:** data races or aborts in `QPixmapCache` / native `QPixmap` creation under real GPU multi-window or debug-Qt runs.
  - **Suggested fix:** Remove `setProperty()` from `paint()` (update `_platinum_*` in property setters on the GUI thread, or pass context without mutating `QObject` properties). For full thread safety on real Plasma Wayland sessions, migrate `PlatinumItem` from `QQuickPaintedItem` to a `QQuickItem` that renders through `QStyle` into a DPR-scaled `QImage` on the GUI thread inside `updatePolish()` and uploads it as a `QSGSimpleTextureNode` in `updatePaintNode()`. Add a threaded-render-loop smoke test to `dev/check-quick.sh`. **Fidelity:** pixel-identical if rendered at the item's DPR with `Antialiasing = false`; verify with `dev/check-quick.sh` and `tools/compare.py diff` at 1×, 1.25×, 1.5×, and 2×.

- **#86 · P2 · open — `Decoration::updateShadow()` leaks `KDecoration3::DecorationShadow` `QObject`s past `~QCoreApplication()`**
  - **Where:** `decoration/platinum.cpp:306–311`.
  - **Concrete failure / cost:** `KDecoration3::DecorationShadow` is a `QObject` (`kdecoration3/decorationshadow.h:74`). Storing `active` and `inactive` in function-local `static std::shared_ptr`s retains both `QObject`s permanently in KWin even after switching away from Platinum, and destroys them during `__cxa_finalize` after `QCoreApplication` teardown (unsafe for `QObject`s and a plugin-unload/shutdown hazard in KWin).
  - **Confirmed vs suspected:** **Confirmed** via KDecoration3 preview probe: after destroying all `Decoration` instances and flushing `DeferredDelete` while `QApplication` was still alive, both `activeShadow` and `inactiveShadow` stayed alive (`expired=0, use_count=1`), and remained alive past `~QApplication()` (`org.kde.breeze` released its active shadow immediately: `expired=1, use_count=0`).
  - **Suggested fix:** Replace the two `static std::shared_ptr`s with `static std::weak_ptr<KDecoration3::DecorationShadow>` and call `.lock()`, creating a shadow only when expired. All active/inactive windows still share the same two shadow objects via `setShadow()`, and both are destroyed cleanly when the last Platinum decoration closes. **Fidelity:** zero pixel change.

- **#87 · P2 · open — `Platinum::Style` crashes with SIGSEGV on null `option` in `sizeFromContents(CT_HeaderSection)` and null `widget` in `polish()`/`unpolish()`**
  - **Where:** `style/platinum/platinumstyle.cpp:734–737`, `:1828–1834`, `:1876–1878` (suspected additional null dereferences: `:1387`, `:1850`, `:1853`, `:1886`).
  - **Concrete failure / cost:** `sizeFromContents(CT_HeaderSection, nullptr, ...)` dereferences `option->fontMetrics` directly, and `polish(nullptr)` / `unpolish(nullptr)` dereference `widget->inherits(...)` without null guards. `Fusion` handles all three calls cleanly without crashing.
  - **Confirmed vs suspected:** **Confirmed** with standalone probes: `sizeFromContents(CT_HeaderSection, nullptr, QSize(50, 20), nullptr)`, `polish((QWidget *)nullptr)`, and `unpolish((QWidget *)nullptr)` all exited 0 under `Fusion` and segfaulted (exit 139) under `Platinum`. (By contrast, `drawControl(CE_HeaderEmptyArea/CE_MenuBarEmptyArea, nullptr, ...)` also segfaulted in `Fusion`, so those follow Qt's non-null `option` contract for `draw*`.) **Suspected (code inspection only):** unguarded `combo->view()->viewport()` (`:1387`) and `view->viewport()` (`:1850, :1853, :1886`) would crash if a custom `QAbstractItemView` has a null viewport.
  - **Suggested fix:** Guard `if (option)` in `CT_HeaderSection` (else return `s`), add `if (!widget) return;` at the top of `polish(QWidget *)` and `unpolish(QWidget *)`, and guard `if (QWidget *vp = view->viewport())` before dereferencing. **Fidelity:** zero pixel change.

- **#88 · P2 · open — Every polished `QProgressBar` runs an active 100 ms `QTimer` permanently, including hidden and determinate bars**
  - **Where:** `style/platinum/platinumstyle.cpp:1862–1873` (and condition mismatch with `:281`).
  - **Concrete failure / cost:** `Style::polish()` creates and starts a 100 ms `QTimer` on every `QProgressBar` regardless of whether it is busy or visible. Every polished progress bar across all open Qt apps wakes the app event loop 10 times per second forever, preventing CPU deep sleep on an idle desktop. (Noted in passing at AUDIT.md:844, never numbered or measured.) Additionally, `drawProgress()` (`:281`) draws the barber pole whenever `maximum <= minimum`, while the timer lambda (`:1868`) only calls `update()` when `minimum == maximum`.
  - **Confirmed vs suspected:** **Confirmed** with probe: 10 polished, hidden, determinate (`0..100`) `QProgressBar`s created 10 active `"platinum-barber-pole"` timers and fired 50 wakeups in 550 ms (~91 wakeups/s; `Fusion`: 0 timers, 0 wakeups).
  - **Suggested fix:** Replace per-widget always-on timers with a single shared `QTimer` owned by `Style` (or lazily started per-bar timer) that runs only while at least one visible `QProgressBar` has `maximum() <= minimum()`, tracking bars with `QPointer<QProgressBar>` and removing on `Hide`, `destroyed`, or determinate paint. **Fidelity:** zero pixel change (same 100 ms repaint cadence and `currentMSecsSinceEpoch() / 50` phase for visible busy bars).

- **#89 · P2 · open — Single `NOTIFY changed` signal on all 22 `PlatinumItem` properties causes QML binding loops and redundant work on hover/drag**
  - **Where:** `style/quick/platinumitem.h:17–57`, `style/quick/platinumitem.cpp:86–90`, `:128–143`, `:178–226`, `style/quick/Platinum/Menu.qml:23–32`, `style/quick/Platinum/MenuItem.qml:28–33`.
  - **Concrete failure / cost:** Sharing one `changed()` signal across all 22 properties causes: (1) a direct binding loop in `Menu.qml:23` (`platinumShortcutColumn` reads `row.shortcutWidth` → `MenuItem.qml:30` sets `row.shortcutColumn` → emits `changed()` → re-notifies `shortcutWidth`), plus `MenuItem.qml:32` `panel` binding loops during style switches; (2) every hover (`selected`) or slider drag (`position`) calls `updateImplicitSize()` (re-running `QIcon::fromTheme()`, `QFontMetrics::boundingRect`, and `sizeFromContents`) and re-evaluates `Menu.platinumShortcutColumn` across all $N$ items; (3) `icon()` (`:128–143`) calls `QIcon::fromTheme(m_iconName)` fresh on every `updateImplicitSize()` and `paint()` with no caching.
  - **Confirmed vs suspected:** **Confirmed** with `probe_quick`: opening a 30-item Qt Quick `Menu` with shortcuts emitted 10 `Binding loop detected for property "platinumShortcutColumn"` warnings (`Menu.qml:23`), and switching styles emitted repeated `Binding loop detected for property "panel"` warnings (`MenuItem.qml:32`).
  - **Suggested fix:** Split `NOTIFY` signals by role: `shortcutChanged` for `shortcut`/`shortcutWidth`; `layoutChanged` for size-affecting properties (`elementType`, `text`, `iconName`, `iconSource`, `shortcutColumn`, `horizontal`); and visual-only properties (`selected`, `pressed`, `hovered`, `checked`, `keyboardFocus`, `position`, `panel`, `first`, `last`, `combo`, `edge`) calling only `update()`, never `updateImplicitSize()`. Cache the resolved `QIcon` when `iconName`/`iconSource` changes. **Fidelity:** zero pixel change; verify with `dev/check-quick.sh`.

- **#90 · P2 · open — `Decoration::paint()` ignores `repaintArea`, recomputes title layout/icon/1×1 box pixels on every paint, and `Button` triggers duplicate compositor repaints on unpressed hover and inactive windows**
  - **Where:** `decoration/platinum.cpp:88–142`, `:313–322`, `:390–455`, `:461–472`.
  - **Concrete failure / cost:** (1) `Button::Button` connects `hoveredChanged` and `checkedChanged` to `d->update(geometry())`, even though Platinum boxes have no unpressed hover state (`isPressed() && isHovered()`), no checked state, and are not drawn at all on inactive windows; combined with `KDecoration3::DecorationButton`'s own updates, hovering unpressed buttons emits duplicate compositor damage on both active and inactive windows. (2) `Decoration::paint()` ignores `repaintArea`: a 13×13 button damage still executes `paintFrame()` and `paintTitle()` (up to 4 `QFontMetricsF` constructions in the `{100, 92, 85, 78}` stretch loop plus `window()->icon().pixmap(...)`). (3) `drawBox()` issues 64 (normal) to 95 (pressed) individual 1×1 `fillRect` calls per box (~192–223 calls per active title bar).
  - **Confirmed vs suspected:** **Confirmed** with `probe_deco`, `probe_part3`, and `probe_part5`: 5 unpressed enter+leave cycles on Close emitted 20 `damaged` signals on an active window and 20 on an inactive window; `Maximize::setChecked` emitted 2 `damaged` signals; `Decoration::paint()` took 31.89 µs for a 13×13 button `repaintArea` vs 29.23 µs for a full 416×246 active frame (inactive: 7.22 µs). Pre-baked `QImage` blitting for 3 boxes ran in 0.11 µs vs 5.0–5.8 µs (45–52× faster), with **0 differing pixels at 1.0×, 1.5×, and 2.0×**, but **47 differing pixels at 1.25×**.
  - **Suggested fix:** Disconnect `checkedChanged`; in `Button::Button` only schedule updates on `pressedChanged` when `d->isActiveLook()`, and on `hoveredChanged` only when `isPressed() && d->isActiveLook()`. In `Decoration::paint()`, skip `paintTitle()` when `!repaintArea.intersects(titleBarRect())`, and cache title layout (`caption`, `font`, `width`, `stripeL`, `stripeR`) and the icon `QPixmap` keyed on `(cacheKey, dpr, active)`. For `drawBox()`, use the 6 pre-baked 13×13 `QImage`s (`SmoothPixmapTransform=false`) only at integer scales/axis-aligned transforms, and fall back to horizontal RLE `fillRect`s at fractional scales. **Fidelity warning:** unconditional `QImage` blitting changes 47 px at 1.25×; keep the integer-scale gate and verify at 1×, 1.25×, 1.5×, and 2× with `tools/compare.py diff`.

- **#91 · P2 · open — Per-pixel 1×1 `fillRect` loops in `Platinum::Style` make progress bars, slider grooves, combo/spin boxes, buttons, and tree disclosure triangles 3×–60× slower than necessary**
  - **Where:** `style/platinum/nineslice.h:22–54`, `style/platinum/sprite.h:16–23`, `style/platinum/platinumstyle.cpp:258–321`, `:339–357`, `:539–565`, `:1004–1010`, `:1060–1101`.
  - **Concrete failure / cost:** `drawProgress()` issues 14 individual 1×1 `fillRect` calls per column (~5,600 calls for a 400 px bar); `drawSlider()` calls `drawSprite(..., GrooveMid)` once per horizontal pixel (~2,730 1×1 calls for a 400 px groove to draw 7 solid lines); `drawSprite()` and `drawNineSlice()` emit 1×1 `fillRect`s per pixel (~430 for `PopupArrow`, ~430–650 for `SpinArrows`, ~256 corner calls for `PushDefault`, up to ~289 per tree row for `PE_IndicatorBranch`); `drawBevel()` rebuilds the pressed `NineSlice<2>` on every paint instead of a `constexpr` table.
  - **Confirmed vs suspected:** **Confirmed** with `probe_style`, `probe_part2`, and `probe_part4` (Platinum vs Fusion and coalesced spans):
    - Determinate `ProgressBar` 400 px: 138.10 µs (Fusion 48.82 µs); coalesced bands: 144.03 µs → **2.69 µs (53.5× faster)**, **0 differing pixels** at 1.0×, 1.25×, 1.5×, 2.0×.
    - Busy `ProgressBar` 400 px: 132.41 µs (Fusion 62.67 µs); coalesced horizontal runs: 141.34 µs → **12.89 µs (11.0× faster)**, **0 differing pixels** at all 4 scales.
    - `Slider` 400 px: 74.84 µs (Fusion 21.72 µs); 7-rect groove span: 68.72 µs → **1.10 µs (62.7× faster)**, **0 differing pixels** at all 4 scales.
    - `SpinBox` pressed: 14.59 µs vs Fusion 0.31 µs (**47× slower**); `ComboBox`: 12.55 µs vs 0.44 µs (**28.5× slower**); `PushDefaultBevel`: 6.41 µs vs 0.58 µs (**11× slower**); `PE_IndicatorBranch`: 1.31 µs vs 0.24 µs (**5.5× slower**).
    - `PopupArrow` (22×20): horizontal RLE `fillRect`: 11.89 µs → **3.40 µs (3.5× faster)** with **0 differing pixels** across all 6 tested sprites at 1.0×, 1.25×, 1.5×, and 2.0×. Cached `QImage` blitting (`SmoothPixmapTransform=false`): **0.06 µs (189× faster)** with **0 differing pixels** at 1.0× and 2.0×, **but 348 differing pixels at 1.25× and 746 differing pixels at 1.5×**.
  - **Suggested fix:** Coalesce `drawProgress` (vertical color runs across `FillMid`/`TroughMid`, horizontal runs for barber pole), `drawSlider` groove (7 horizontal `fillRect`s for `GrooveMid`), `drawSprite` and `drawNineSlice` corners (horizontal RLE `fillRect`s, provably 0-diff at every scale), make `ToolPressed` `constexpr`, and avoid painting the pressed half of `SpinArrows` twice. Optionally gate cached `QImage` blitting strictly on integer DPR/axis-aligned transform (`1×`/`2×`), keeping RLE at fractional scales. **Fidelity warning:** unconditional `QImage` blitting alters pixels at 1.25×/1.5×; verify all scales (1×, 1.25×, 1.5×, 2×) with `dev/check-style.sh` and `tools/compare.py diff`.

- **#92 · P2 · open — `QMenu` layout is $O(N^2)$ when a menu has no shortcuts**
  - **Where:** `style/platinum/platinumstyle.cpp:462–473`, `:748`.
  - **Concrete failure / cost:** `sizeFromContents(CT_MenuItem)` calls `menuHasShortcuts(widget)` for every item, which copies `menu->actions()` and linearly scans all $N$ actions. Large menus without shortcuts (bookmarks, recent files, font/syntax lists) stall the UI thread quadratically, exceeding a 120 Hz (8.3 ms) and 60 Hz (16.7 ms) frame budget. (Mentioned without measurement in prose at AUDIT.md:845.)
  - **Confirmed vs suspected:** **Confirmed** with `probe_part2` (warm font cache, no shortcuts):
    - 100 items: Platinum 373 µs vs Fusion 185 µs (2.0×)
    - 200 items: Platinum 1,109 µs vs Fusion 374 µs (3.0×)
    - 500 items: Platinum 5,466 µs vs Fusion 934 µs (5.9×)
    - 1,000 items: Platinum **19,861 µs (19.9 ms)** vs Fusion 1,870 µs (1.9 ms) (**10.6× slower**).
  - **Suggested fix:** Cache `menuHasShortcuts` per `QMenu` (e.g. a map on `Style` or cached property invalidated via an event filter on `ActionAdded`/`ActionRemoved`/`ActionChanged` and `destroyed`). **Fidelity:** zero pixel change; verify with `dev/check-style.sh` and `dev/check-quick.sh`.

- **#93 · P2 · open — `ComboBox.qml` re-measures every model item through `comboWidthHint()` on every `control.width` change, even while closed**
  - **Where:** `style/quick/Platinum/ComboBox.qml:42–59`, `style/quick/platinumitem.cpp:156–171`.
  - **Concrete failure / cost:** The `popup.implicitWidth` `Binding` combines `control.width` with the JS loop over all `control.popup.count` items and C++ `comboWidthHint(texts)` (`QFontMetrics::horizontalAdvance` per item). Resizing a window re-measures every item of every closed `ComboBox` on every resize step.
  - **Confirmed vs suspected:** **Confirmed** with `probe_quick`: resizing a single closed 200-item Qt Quick `ComboBox` 50 times took **27.97–29.49 ms (559–590 µs per resize)**.
  - **Suggested fix:** Separate the item-width measurement into its own property (independent of `control.width`, and gated on `popup.visible` or item/text changes) and bind `popup.implicitWidth` to `Math.max(control.width, control.platinumMinListWidth)`. **Fidelity:** zero pixel change; verify with `dev/check-quick.sh` (including live model rename parity from #63).

- **#94 · P3 · open — `styleWatcher()` leaks a recreated `QWidget` during/after `aboutToQuit`, and `PlatinumItem` lacks null guards on `QApplication::style()`**
  - **Where:** `style/quick/platinumitem.cpp:20–33`, `:109`, `:153`, `:170`, `:183`, `:233`.
  - **Concrete failure / cost:** (1) `aboutToQuit` deletes `watcher` and resets `watcher = nullptr`, so any `PlatinumItem` constructed or receiving an event during/after `aboutToQuit` recreates a top-level `QWidget` that is never deleted. (2) `margin()`, `comboWidthHint()`, `updateImplicitSize()`, and `paint()` dereference `QApplication::style()` without null checks. (3) `updateActive()` (`:109`) compares `style()->name() == QLatin1String("platinum")` case-sensitively, whereas `Platinum::Style::Style()` (`platinumstyle.cpp:623`) sets `objectName` to `"Platinum"` (only matching because `QStyleFactory::create()` lowercases it). (4) Every `PlatinumItem` calls `watcher->installEventFilter(this)` with no `removeEventFilter` in a destructor.
  - **Confirmed vs suspected:** **Confirmed** `styleWatcher()` leak with `probe_quick watcher-teardown` (`TopLevelWidgets`: 1 → 0 in `aboutToQuit` → 1 after creating a `Switch` in `aboutToQuit` → 1 leaked after `app.exec()`). **Suspected (code inspection only):** null `QApplication::style()` dereference during teardown or re-entrant style change.
  - **Suggested fix:** Return `nullptr` from `styleWatcher()` once `QCoreApplication::closingDown()` (or a `quitting` flag) is true; emit a `styleChanged()` signal from a single helper `QObject` instead of per-item `installEventFilter`; guard `QStyle *style = QApplication::style(); if (!style) return ...;` at all 4 call sites; compare style name case-insensitively. **Fidelity:** zero pixel change.

- **#95 · P3 · open — `RangeSlider.qml` allocates two full-width `QQuickPaintedItem` textures for 15×16 thumbs (and `Dialog`/`Drawer` allocate full-window textures with interior overdraw)**
  - **Where:** `style/quick/Platinum/RangeSlider.qml:23–48`, `style/quick/Platinum/Dialog.qml:13–22`, `style/quick/Platinum/Drawer.qml:11–21`, `style/platinum/platinumstyle.cpp:372–374`, `:397–398`, `:488–499`.
  - **Concrete failure / cost:** `RangeSlider`'s `firstThumb` and `secondThumb` each bind `width: control.width; height: control.height`, allocating two extra full-width RGBA backing images/GPU textures and repainting/uploading the entire slider width on every drag frame instead of a 19×16 thumb+focus rect (~21× texture waste on a 400 px slider; 4× at 2× DPR). Similarly, `Dialog.qml`/`Drawer.qml` back the entire dialog/drawer area with a `QQuickPaintedItem` texture, and `drawModalFrame`/`drawMenuPanel`/`drawField` fill the full interior with black before overwriting it with the fill color (2×–3× pixel overdraw).
  - **Confirmed vs suspected:** **Confirmed** `RangeSlider` dimensions with `probe_quick` (`groove=400x16, firstThumb=400x16, secondThumb=400x16` on a 400 px `RangeSlider`). `Dialog`/`Drawer` sizing and overdraw confirmed by code inspection.
  - **Suggested fix:** Size and position `firstThumb`/`secondThumb` to the thumb rect + 2 px focus-line margin (`19×16` horizontal, `16×19` vertical), and replace full-rect black fills in `drawModalFrame`/`drawMenuPanel`/`drawField` with four 1 px edge rects. **Fidelity:** zero pixel change; verify with `dev/check-quick.sh` and `dev/check-style.sh`.

- **#96 · P3 · open — Redundant `updateButtonsGeometry()` / `update()` bursts, per-resize `Qt::UniqueConnection` scans, and unguarded `Button` factory constructor in `Decoration`**
  - **Where:** `decoration/platinum.cpp:218–226`, `:242–247`, `:269–304`, `:474–477`.
  - **Concrete failure / cost:** (1) `recalculate()` calls `updateBorders()` (emitting `bordersChanged` → synchronously calling `updateButtonsGeometry()` → `update()`), then calls `updateButtonsGeometry()` and `update()` again; connecting all three maximized signals to `recalculate()` produces 15 `damaged` signals per maximize/unmaximize, and 10 width changes produce 40 `damaged` signals. (2) `updateButtonsGeometry()` runs `connect(b, &DecorationButton::visibilityChanged, ..., Qt::QueuedConnection | Qt::UniqueConnection)` for every button on every width resize step, repeatedly locking Qt's connection mutex and scanning connections. (3) `Button::Button(QObject *parent, const QVariantList &args)` passes `args.value(1).value<Decoration *>()` directly to `KDecoration3::DecorationButton` without validating `args`, segfaulting if invoked via `KPluginFactory` with missing/non-Platinum args (normal KWin/KCM calls pass valid `{type, deco}`).
  - **Confirmed vs suspected:** **Confirmed** with `probe_deco` and `probe_part3`: maximize/unmaximize emitted 15 `damaged` signals each; 10 width changes emitted 40 `damaged` signals; `KPluginFactory::create<DecorationButton>(nullptr, {})` segfaulted (exit 139) whereas valid `{Close, KDecoration3::Decoration*}` succeeded.
  - **Suggested fix:** Connect `visibilityChanged` once in `Button` construction and call `setSpacing(BoxGap)` once in `init()`; avoid double-calling `updateButtonsGeometry()`/`update()` inside `recalculate()` and deduplicate maximized signal handling; use a validating factory lambda for `Platinum::Button` in `K_PLUGIN_FACTORY_WITH_JSON`. **Fidelity:** zero pixel change; verify with `dev/shoot-deco.sh` and `dev/kwin-test.sh`.

- **#97 · P3 · open — `Style::subControlRect(CC_GroupBox)` recomputes `QFontMetrics::boundingRect()` 3 times per `drawGroupBox()` paint**
  - **Where:** `style/platinum/platinumstyle.cpp:825–852`, `:1114–1116` (and `hitTestComplexControl` `:934–941`).
  - **Concrete failure / cost:** `subControlRect(CC_GroupBox)` calls `fm.boundingRect(QRect(), Qt::TextShowMnemonic, gb->text)` unconditionally before switching on `sub`, even for `SC_GroupBoxFrame`, `SC_GroupBoxCheckBox`, and `SC_GroupBoxContents`. `drawGroupBox()` invokes `subControlRect` three times per paint, running three identical text-layout calls. Similarly, `hitTestComplexControl(CC_ScrollBar)` recomputes `scrollLayout()` up to 5 times per pointer hit-test.
  - **Confirmed vs suspected:** **Confirmed** by code inspection. Overall `drawGroupBox` still ran faster than Fusion (`9.84 µs` vs `22.95 µs`), so impact is low.
  - **Suggested fix:** Compute `label` only inside `case SC_GroupBoxLabel:` and compute `scrollLayout()` once in `hitTestComplexControl()`. **Fidelity:** zero pixel change; verify with `dev/check-style.sh`.

### Clean areas

- `style/platinum/plugin.cpp` and `tools/check-wallpaper.cpp`: clean, minimal, no leaks or lifetime bugs.
- `style/platinum/platinumstyle.cpp` 64-bit scroll/slider arithmetic (`scrollLayout`, `drawProgress` range math, `drawSlider` tick bounds) and `polish`/`unpolish` property save/restore symmetry: clean (AUDIT #15, #18).
- `decoration/platinum.cpp` `paintFrame` / `drawStripes` boundary guards (survived `0×0` paint cleanly) and `QTimer::singleShot(0, this, ...)` context lifetime: clean.
- `style/quick/platinumitem.cpp` `QGuiApplication`-only fallback (`probe_quick gui-app` ran cleanly with `m_active = false`), `M9_QUICK_TEST` gate on `setApplicationStyle`, and `ToolButton.qml` `Loader` gating: clean.
- All three plugins build cleanly under `-Wall -Wextra` with zero warnings and produced no ASan/UBSan diagnostics on the exercised paths (leak detection disabled).

### Checks and limits

- Compiled `decoration/`, `style/platinum/`, and `style/quick/` into an isolated scratch directory (`-O2` and `-O1 -g -fsanitize=address,undefined`): 0 compiler warnings.
- Executed standalone C++ probes (`QT_QPA_PLATFORM=offscreen`, plus `QSG_RENDER_LOOP=threaded` for Qt Quick) comparing `Platinum` against `Fusion` and `org.kde.breeze`, and verified pixel diffs at 1.0×, 1.25×, 1.5×, and 2.0× across 6 sprites, determinate/busy progress bars, slider grooves, and decoration title-bar boxes.
- Limits: offscreen Qt and KDecoration3 preview only; did not run nested KWin / live Plasma / real GPU OpenGL or Vulkan compositor or touch the live desktop; `QPixmap` thread races under real Wayland/GPU drivers and null-`viewport()` / null-`QApplication::style()` teardown paths remain code-inspection suspicions rather than live crashes.

## 2026-11-22, Codex (GPT-6.2) — bundled cursor audit and fixes

Reviewed the cursor packaging and lifecycle introduced in `e74412a`.
Finding locations refer to that revision.

- **#81 · P2 · fixed and verified** — `uninstall.sh:328–332`.
  Uninstall deleted the pack after it was picked separately under Breeze,
  leaving `kcminputrc` pointing to an absent theme. Reproduced in a disposable
  home. The uninstaller now keeps the selected pack and its record until the
  user switches cursors. It can put back a previously installed pack with
  the same ID. The tests cover both paths and compare the dry run against
  the resulting config.
- **#82 · P2 · fixed and verified** — `scripts/common.sh:466–471`.
  The checksum comparison stripped trailing line breaks from edited
  symbolic-link targets. Replaced `x-cursor` with a link to the same target
  plus a line break. Uninstall deleted it before the fix and preserved it
  afterward. Existing install records still work.
- **#83 · P2 · fixed and verified** — `install.sh:169–177`.
  A damaged archive passed the dry run and failed only after the real run
  had placed both plugins, the login script and Qt Quick files. Reproduced
  with a zero-length `left_ptr`. Both modes now check the SHA-256 of the
  entire reviewed archive before changing the installation.
- **#84 · P2 · fixed and verified** — `install.sh:169–179`.
  In an offscreen Plasma 6.8 session with no `XCURSOR_PATH`, Plasma's cursor
  picker omitted the XDG data directory and did not list the black pack.
  After sourcing the updated login script, the picker listed
  `macOS-cursors` and Breeze with a custom data directory containing spaces.
  The login script retains custom cursor search paths.

The black-only archive reproduces byte for byte from the tagged v2.0.1
release. libXcursor loaded all 145 names, including 101 aliases, at 24,
32 and 48 px. The archived license matches upstream's tagged source,
linked from `cursors/README.md`.

The installer passed 367/367 checks, live install and undo 37/37,
Plasma artwork 19/19, Qt Widgets 135/135, and Qt Quick 29/29. The
offscreen cursor selector applied macOS and Breeze Light in turn. An
uninstall between the selections kept macOS and the retry removed it.
The user's physical desktop and on-screen cursor appearance are pending.

## 2026-11-21, Claude Code (Claude Opus 5.5) — fixes for Codex's cursor findings #78–#80

At the user's request the black theme's ID is now `macOS-cursors`
(`~/.icons/macOS-cursors`), so it can't collide with another `macOS` theme.

- **#78** (verified: the README's `tar -C ~/.icons` wrote into an existing
  folder): `tools/install-black-cursors.sh macOS.tar.xz` unpacks into a
  temporary folder, checks the pointer file, and moves it to
  `~/.icons/macOS-cursors` only if nothing is there; otherwise it stops
  with nothing changed. The README uses it.
- **#79** (verified: `grep -F '[macOS]'` matched a title): install.sh
  matches the ID at the end of Plasma's "Title [ID]" line and finds the
  theme's folder.
- **#80** (verified: no check of the cursor data): `xcursor_ok` reads the
  pack's `left_ptr` (Xcursor magic, table of contents, the image chunk's
  header and pixels inside the file) before switching.

Checks: `dev/test-install.sh` 339 of 339 (new: a title naming the ID, a
truncated `left_ptr`, the helper installing a pack and refusing an existing
`macOS-cursors`); `dev/test-install-live.sh` 36 of 36. Not seen on the
user's screen.

## 2026-11-21, Codex (GPT-6.2) — audit the optional black cursor integration

Reviewed the working-tree installer and README. The actual upstream black
pack decoded at 24 px with libXcursor. A fresh apply and uninstall in a
disposable home selected the black theme, restored the previous theme and
size byte for byte, and left the external pack in place. The unchanged
installer and nested Plasma checks previously passed 332/332 and 36/36.

- **#78 · P2 · fixed (next section up)** — `README.md:120`. The documented extraction overwrites a customized cursor theme at `~/.icons/macOS`. Seeded a custom `index.theme` in a throwaway home and ran the documented command against the upstream archive. The upstream file replaced the custom file without keeping a copy. Check for a pre-existing destination before extracting.
- **#79 · P3 · fixed (next section up)** — `install.sh:70`. The text check can mistake a display name for the exact theme ID. Plasma listed a fixture with ID `macOS-White` and title `White [macOS]` as `White [macOS] [macOS-White]`. The black opt-in dry run exited 0 and planned to select the absent `macOS` theme. Match the ID field.
- **#80 · P3 · fixed (next section up)** — `install.sh:68–71`. Plasma's list can include a broken cursor pack. Seeded the black ID with an invalid `left_ptr` in a throwaway home. The preflight accepted it, while libXcursor rejected the file. Validate the cursor data before switching.

The fresh retest used an offscreen Qt session with a private D-Bus.
The working-tree audit changed documentation only. The user's on-screen
cursor review is pending.

## 2026-11-21, Codex (GPT-6.2) — verify optional black cursors

Verified the working-tree cursor option with the black `macOS` folder
from upstream v2.0.1 in a disposable home. The Linux archive also contains
a white folder and the README extraction selects the black folder alone.
Plasma's list showed the exact black theme ID. Applying with the opt-in
wrote that ID to `kcminputrc`. Uninstall restored the previous Breeze
Light preference byte for byte and left the external package intact.
The offline suite confirmed the white-only pack is rejected before any
change and the black dry run is read-only. Install passed 332/332, live
install 36/36, Plasma artwork 19/19, Qt Widgets 135/135, and Qt Quick
29/29. No new findings. The desktop visual check remains pending.

## 2026-11-21, Codex (GPT-6.2) — fix wallpaper findings #75–77

- **#75 · P2 · fixed and verified** — Uninstall leaves selected wallpaper packages and their install records in place. It reads the running Plasma desktop when available and the saved config when logged out. A nested Breeze session selected a package and an individual image on different screens. Both survived the dry run and first uninstall. Switching both to solid colors let the next uninstall remove the packages. The panel layout remained intact. The offline test also covered a percent-encoded URL and confirmed that uninstall removes an unselected package immediately.
- **#76 · P3 · fixed and verified** — `install.sh --apply` uses a temporary Qt image-reader probe and warns before switching when it cannot open the JPEG XL files. The no-decoder test verified the warning precedes the successful theme switch. On the normal Qt installation the same probe opened both images and ran under ASan/UBSan with leak detection disabled.
- **#77 · P3 · fixed and verified** — The live test compares exposed areas on both virtual screens against a Qt render of the installed Pastel Ribbon Landscape. The normal suite passed 33/33. A disposable copy with a nonexistent default failed the wallpaper comparison while the other 32 checks passed.

The install and undo suite passed 326/326, Plasma artwork 19/19, Qt Widgets
135/135, and Qt Quick 29/29. These checks used disposable homes and nested
Plasma. The user's desktop remains available for visual review.

## 2026-11-21, Codex (GPT-6.2) — audit the wallpaper lifecycle

Reviewed both wallpaper packages, the global-theme default, and install
and uninstall in the working tree on `83b8bd8`.

- **#75 · P2** — `uninstall.sh:215–221` and `uninstall.sh:279–295`. The documented picker-only workflow can leave both desktops pointing to deleted images. In a two-screen nested session, kept Breeze active, ran the plain installer, and selected Pastel Ribbon Landscape on one screen and Lavender Desktop Pattern on the other through Plasma's image configuration. Tested a package-directory URL and an image-file URL. Both displayed before uninstall. Uninstall exited 0 and removed both packages while leaving the desktop config byte for byte. After restarting the disposable shell, both stored URLs still pointed to the deleted assets and neither selected image displayed. Treat references to the installed wallpapers separately from the global theme's active state and preserve unrelated desktop changes.
- **#76 · P3** — `install.sh:60–64`. The installer checks that the JPEG XL files are readable. It gives no warning if Plasma cannot decode them. Qt opened both files at 3840 × 2160 on this machine. With only the JPEG XL handler excluded from a disposable Qt plugin directory, Qt rejected both files as unsupported. Applying the global theme in a nested shell using that directory succeeded and rendered a white desktop. README.md documents the decoder dependency. Add a readable fallback format or warn before switching on systems without the handler.
- **#77 · P3** — `dev/test-install-live.sh:166–167`. The live test checks the wallpaper plugin name alone. Replaced the default wallpaper ID with a nonexistent ID in a disposable copy. The separate global-theme screenshot showed a different wallpaper, yet the live installer suite passed 25/25. Check the resolved wallpaper or representative rendered pixels as well.

The existing clean-build captures use the supplied artwork. All new
checks ran in disposable homes. This audit changed documentation only.

## 2026-11-21, Codex (GPT-6.2) — verify the second desktop wallpaper

Reviewed Lavender Desktop Pattern and the wallpaper installer changes
in the working tree on `83b8bd8`. No new findings. An upgrade from the
one-wallpaper installer copied both JPEG XL files byte for byte. KDE's
wallpaper picker model listed both titles. Uninstall removed both
packages and preserved the previous desktop config and a separate user
wallpaper.

Nested Plasma rendered Pastel Ribbon Landscape when Platinum was applied
and Lavender Desktop Pattern when selected. In three unobstructed areas
of the 1600 × 900 screenshots, the mean difference from the rescaled
source for each wallpaper was below one RGB level per channel. Installer
checks passed 316/316 and live install and undo passed 25/25. Plasma
artwork passed 19/19, Qt Widgets 135/135, and Qt Quick 29/29. The user's
desktop review is pending.

## 2026-11-21, Codex (GPT-6.2) — check the wallpaper integration

Reviewed the working-tree wallpaper integration on `83b8bd8`. No new
findings. The Plasma wallpaper picker listed Pastel Ribbon Landscape.
Applying the global theme rendered the original artwork in nested Plasma.
Three unobstructed areas of a 1600 × 900 screenshot matched a rescale of
the decoded 3840 × 2160 JPEG XL source with a mean error under one RGB
level per channel. The installer copied the image byte for byte and an
upgrade from the previous installer kept the existing desktop config.

In the two-screen suite a plain install kept each screen’s seeded
wallpaper. Applying Platinum selected the image plugin on both screens.
Uninstall restored both originals and removed the package. The installer
suite passed 314/314, nested install and undo 24/24, Plasma artwork 19/19,
Qt Widgets 135/135, and Qt Quick 29/29. The Qt Quick and decoration
previews ran under ASan/UBSan with leak detection disabled. Verification
used throwaway homes and nested Plasma. The user’s desktop test is pending.

## 2026-11-21, Codex (GPT-6.2) — fix Kwi tab close findings #72–74

Fixed all three findings in the working tree on `83b8bd8`.

- **#72 · P3 · fixed and verified** — `style/quick/Platinum/ToolButton.qml` uses the tab indicator when the Qt Quick caller supplies the tab's selected state and the default small, untinted tab-close icon. The generic QStyle interception is gone. The 32 px icon, custom tint, and ordinary matching button each rendered pixel-identically to their KDE ToolButton counterparts.
- **#73 · P3 · fixed and verified** — The Qt Quick control supplies selected, hover, press, focus, and enabled state to the Qt tab indicator. Disabled indicators are further dimmed so they differ from enabled inactive tabs. In a disposable two-tab Kwi session, the active tab was orange at rest, the inactive tab turned orange on hover, and clicking it closed that tab. Konsole's tab area was pixel-identical to the prior build. The native Kwi Qt Quick path is the reference for the selected color.
- **#74 · P3 · fixed and verified** — `dev/check-quick.sh` gained eight checks covering size, selection, disabled and pressed states, size and tint overrides, ordinary buttons, and fallback after switching to Fusion. All 29 checks passed. The new tests rejected the original oversized bevel and the first fix's missing selected and disabled cues and overwritten custom icons when tested against those builds.

The close indicator remained compact and its four states stayed distinct in offscreen renders at 150% and 200%. Qt Widgets passed 135/135, Plasma artwork 19/19, install and uninstall 312/312, and nested Plasma install and undo 19/19. Qt Quick and decoration previews rendered under ASan/UBSan with leak detection disabled and no sanitizer diagnostics. The user reviewed the follow-up fix on their desktop and reported that it worked well. The automated coverage and detailed state checks are recorded above.

## 2026-11-21, Codex (GPT-6.2) — audit of the Kwi tab close fix

Reviewed the #71 working-tree patch on `83b8bd8` using Kwi `395b1de` and a Qt Quick probe. The fix removes the oversized frame and retains hover and press feedback. A fresh two-tab Kwi session confirmed the close button highlights on hover and closes the clicked tab. The neighboring New Tab button matched the earlier build pixel for pixel. Konsole's tab area also matched the earlier build pixel for pixel.

- **#72 · P3** — `style/platinum/platinumstyle.cpp:1168–1173`. The rule applies to any matching Qt Quick tool button with the icon name `tab-close-other`. Drawing the Qt indicator discards the caller's icon size and tint. An offscreen button requesting a 32 px magenta icon rendered with magenta pixels before the patch and a 14 × 14 gray indicator after it. Preserve explicit icon requests or narrow the rule to the intended control.
- **#73 · P3** — `style/platinum/platinumstyle.cpp:1171–1173`. The active tab loses its colored close cue. In nested KWin, Kwi's native Qt Quick style showed an orange close indicator on the active tab and a gray one on the inactive tab. Both were gray at rest under Platinum. In the offscreen probe the enabled idle and disabled icons also matched pixel for pixel, while press and keyboard focus each changed the icon. Qt's tab primitive draws the idle option as disabled when the style does not supply a selected or raised state. The reference tabs in docs/REFERENCE.md have no close control, so the comparison uses Kwi's native indicator.
- **#74 · P3** — `dev/check-quick.sh:46`. The automated checks miss the original regression. Removed the #71 patch in a disposable project copy and reproduced the 25 px bevel in the named Qt Quick close-button probe. The existing Qt Quick suite still passed 21/21 and Qt Widgets passed 135/135. Add a focused check for this button and its states.

The audit ran in an isolated compositor and offscreen Qt. The other applications that might request the same icon name and the user's physical desktop were outside the verification. This audit changed documentation only.

## 2026-11-21, Codex (GPT-6.2) — Kwi tab close indicator

- **#71 · P3 · fixed and verified in nested KWin** — `style/platinum/platinumstyle.cpp:1166`. Kwi `395b1de` requests the `tab-close-other` icon on a flat, icon-only tool button under the Platinum Qt Quick style. The style drew its 25 px toolbar bevel over the tab. The corresponding Konsole control uses Qt's tab close indicator. Platinum now routes this semantic close control through the tab close primitive, keeping its existing button geometry. No reference tab in docs/REFERENCE.md has a close control, so this uses Qt's artwork.
- Reproduced the user's raised button in nested KWin before the change. After the change, Kwi showed compact gray indicators that highlighted on hover, and clicking one closed the intended tab. The New Tab button was pixel-identical to the baseline, and Konsole showed its usual close indicator. The updated visual awaits the user's desktop test.
- A Qt Quick probe rendered the indicator at 100%, 150% and 200% display scale. Qt Widgets passed 135/135, Qt Quick 21/21, Plasma artwork 19/19, install and uninstall 312/312, and nested Plasma install and undo 19/19. The close control and window decoration rendered under ASan/UBSan with leak detection disabled.

## 2026-11-21, Codex (GPT-6.2) — verify panel fixes #69 and #70

Fixed both findings in the working tree on `83b8bd8`.

- **#69 · P3 · fixed and verified** — `dev/check-plasma.sh` now compares every pixel of both rounded ends and the divider after live resizes to 32, 34, 38, and 40 px. All 19 Plasma comparisons passed, including the seven native-height checks. Erasing rows 5–23 of all three pieces in a disposable 38 px capture failed each of the three corresponding comparisons.
- **#70 · P3 · fixed and verified** — The divider skips a trailing dot if its highlight would land in the bottom margin. The repeat uses both rows of each dot as measured in `reference/desktop-first-check.png` (docs/REFERENCE.md, right end of the menu bar). The new checker rejected both previous captures at 34 and 40 px, and the corresponding fixed captures matched all divider pixels. The 32 and 38 px comparisons also passed.

Nested Plasma artwork was checked at 100% display scale. The updated artwork has yet to be checked on the user's physical displays. Qt Widgets passed 135/135, Qt Quick 21/21, install and uninstall 312/312, and nested Plasma install and undo 19/19. Eleven SVGs, three Plasma metadata files and both color schemes parsed successfully. The Qt Quick and window decoration previews rendered with ASan/UBSan and leak detection disabled, with no sanitizer diagnostics.

## 2026-11-21, Codex (GPT-6) — review of the panel-resize fix

Reviewed the working tree on `83b8bd8`. In the user’s 32 px screenshot at 100% display scale, both ends reach the screen edges, the bottom border is on row 31, and the final divider dot has both its dark and light rows at 25–26. The Plasma artwork suite passed 8/8 in a fresh nested session, including the original 20 px reference checks.

- **#69 · P3** — `dev/check-plasma.sh:69–74`. The 38 px check can pass with most of the resized artwork missing. In a disposable copy of the captured image, erased rows 5–23 of both ends and the divider. The checker still passed 8/8. Compare the complete end and divider regions so a missing curve or interrupted run of dots fails the check.
- **#70 · P3** — `plasma/make-plasma.py:549`. At some heights the divider’s bottom margin cuts off the highlight of its last dot. In fresh 100% captures at 34 and 40 px, the last dark dot row (28 and 34 respectively) was followed by panel gray (`#DDDDDD`). Every complete dot has a light row (`#BBBBBB`) directly below the dark row. End the repeat on a complete dot before drawing the margin. The 32 px desktop capture and the 38 px test capture both have a complete final dot.

Additional captures used a disposable Plasma session. Physical mixed-scale display moves and other live panel configurations were outside this check. The installer and unrelated theme components were outside the scope of this review.

## 2026-11-21, Codex (GPT-6) — #23 top panel resizing

#23 (P3), corner and divider geometry fixed in the working tree. The 38 px desktop screenshot showed the pieces ending at row 19. The generated menu-bar widget now sizes them from the allocated height. The round ends compensate for the extra end padding Plasma adds to thicker panels.

The seven existing comparisons passed at 20 px. A new eighth check resizes the running panel to 38 px and samples the screen corners, lower border and extended dotted grip. Separately captured all combinations of panel heights 20, 32, 38 and 52 with virtual display scales 100%, 125%, 150% and 200%. All 16 panel heights matched the expected rounded physical size, with black corner pixels at both screen edges at the top and bottom of the bar. Fractional-scale bevel shading is not reference-measured. The updated widget has only run on a disposable desktop.

## 2026-11-21, Codex (GPT-6) — audit and repair Claude's latest changes

Reviewed commits `e1fe656` and `49c340b`. Locations below refer to the audited commit so they remain usable after the fixes. All findings were fixed locally and checked in disposable homes.

| Finding | Location at `49c340b` | Reproduction and repair |
|---|---|---|
| #59 · P1 · fixed | `scripts/common.sh:835` | Saved copies of the generated login hook as `-saved.sh` and `-2.sh`. Reinstall deleted both. Reinstall now identifies the hook by its own path and contents and reads it as data. The copies survived, and an edited hook survived simulated login and reinstall byte for byte. |
| #60 · P1 · fixed | `scripts/common.sh:811` | Appended a personal line to the temporary `qmldir`. The next login deleted the file because its first line still matched. Cleanup now checks the whole regular file. The edited contents survived login and a subsequent install/uninstall round trip. |
| #61 · P2 · fixed | `uninstall.sh:148` | Applied over a GTK asset whose filename ended in a newline, changed its contents, and ran uninstall. It refused the intact backup because command substitution stripped the final newline. Decoding directly into a variable restored the original name and bytes. |
| #62 · P2 · fixed | `scripts/common.sh:800` | Forced creation of the temporary Kirigami link to fail. Uninstall exited 1, then its retry exited 0 with a QML module and no cleanup hook. The hook now goes in first, the complete module is published last, and a retry retires the interrupted attempt. Forced both link and module publication failures. In each case a retry restored the session module and the next login removed its directories. |
| #63 · P2 · fixed | `style/quick/Platinum/ComboBox.qml:51` | Renamed a model item without changing the item count. The list stayed 65 px wide for text needing 292 px. A widget comparison with “Mountain Lavender” differed in 3,406 of 7,803 pixels. The width now observes the delegates' text. The 153 × 51 popup matched the widget pixel for pixel after the rename. |
| #64 · P3 · fixed | `scripts/common.sh:771`, `uninstall.sh:345` | Seeded a personal file at the module path, installed, then moved the installed module out of the way. The dry run promised a pass-through at that empty path. The real run restored the personal file there. The preview now accounts for both removals and restorations. |
| #65 · P3 · fixed | `scripts/common.sh:772`, `README.md:69` | With that personal file restored, a launcher still requesting Platinum failed with “module Platinum is not installed”. Uninstall had exited silently on the occupied path despite the README's assurance. It now explains the need for a fresh login and preserves the personal file. |
| #66 · P3 · fixed | `install.sh:213`, `PLAN.md:17` | Followed the documented first switch from Breeze. An app started after apply still reported `org.kde.desktop`. It reported `Platinum` after sourcing the login environment again. The installer and first-install instructions now call out the login after apply. |
| #67 · P3 · fixed | `README.md:17` | The dependency list omitted the providers of Qt Quick/QML and KF6 CoreAddons development files. Checked the build commands and the installed packages owning the three pkg-config files, then updated the list. |
| #68 · P3 · fixed | `dev/quick-regions.qml:113` | A repeat of the Fusion fallback check differed in 977 pixels of the File title by one blue level. Both renders placed the idle test bar under the offscreen pointer while KDE animated the highlight. After moving the bar clear of the pointer, three fresh pairs of fallback and KDE renders were byte-identical. |

The installer suite passed 312/312, nested two-screen Plasma 19/19, Qt Widgets 135/135, Qt Quick 21/21 and Plasma artwork 7/7. Also tested migration from both `0cd95a2` and `e1fe656` with untouched files, an edited module and an edited hook. Built the three plugins with ASan/UBSan and rendered the Quick scenes and decoration preview without sanitizer diagnostics, with leak detection disabled. Rendered the widget gallery at 1, 1.25, 1.5 and 2 times scale and a maximized window in nested KWin.

The private reference matched the desktop sample at (5,500), all 20 rows of the menu-bar column at x=700, and the selected and unselected file-dialog samples. Inspected the checkbox comparison, nested menu and renamed combo. All 11 SVGs, three Plasma metadata files and the color scheme parsed. A binary-diff and filename scan of 44 reachable Git commits found no tracked private capture or font file. The publication review of pixel tables remains deferred under #25.

The tests used private sessions, software rendering for Qt Quick, simulated logins and a stand-in for user systemd. A real login, the user's systemd service, physical mixed-DPI moves, a live package upgrade and the user's visual judgment remain unverified.

## 2026-11-21, Claude Code (Claude Opus 5.5) — fixes for Codex's findings #53–#58

Verified each by reading the code (and, for #57, sha256sum's output for
such a name), then fixed them with a test for each. Uncommitted at the time
of writing.

| Finding | Verified | Fix |
|---|---|---|
| #53 (reopened) | yes (read: QComboBox::showPopup widens the list to the combo box's width hint, its widest text through `CT_ComboBox`; the Qt Quick list took the rows' width, 2 px more) | The item works out the same hint (`comboWidthHint`); the list is the wider of it and the button. New narrow fixture (60 px, narrower than its items) on both sides: both lists 90 px, pixel exact. |
| #54 | yes (read: the script was written with `>`) | The pass-through's login script takes a free name (`macos9-theme-cleanup-2.sh`, ...); install finds any of them by its first line. Tested with a script of the user's at the name. |
| #55 | yes (read: the cleanup removed any link pointing at KDE's plugin) | The link is made only if none is there, and the cleanup removes it only if it made it. Tested with a link of the user's. |
| #56 | yes (read: only `qmldir` was checked; `mkdir` on a file fails) | No pass-through if anything is at the module's place (or a folder can't be made there). Tested with a file and with a folder of the user's. |
| #57 | yes (sha256sum writes `\<hash>  name\\x` for such names) | The parser takes the leading `\` and unescapes the name. Tested with `custom\blue.svg` in `gtk-3.0/assets`. |
| #58 | yes (read: the dry run saw the module still there) | In a dry run, what the real run will have removed counts as free, unless something is put back there (which also fixed the real run's check: it now looks only at what's on disk). Tested. |

### Checks

- `dev/test-install.sh`: 272 of 272. `dev/test-install-live.sh`: 19 of 19.
- `dev/check-quick.sh`: 21 of 21. Style and Plasma unchanged since 135/135
  and 7/7.

### Limits

- Not on the user's desktop; no real login.

## 2026-11-21, Codex (GPT-6) — review the fixes for #49–53

Reviewed main at `0cd95a2`. All 429 project checks passed. The new pass-through lets an existing launcher start Qt Quick apps after an ordinary uninstall. The additional cases below concern what happens when uninstall encounters files that already belong to the user. All cases used fresh throwaway homes and the project's scripts.

| Finding | Location | What happened and how it was verified |
|---|---|---|
| #54 · P1 · fixed (next section up) | `scripts/common.sh:792`, `scripts/common.sh:786` | Uninstall overwrites an existing login script. Seeded a personal `plasma-workspace/env/macos9-theme-cleanup.sh`, then ran plain install and uninstall. Both exited 0. The original contents were replaced with the generated cleanup script. Running that script to simulate the next login deleted the file. The hook needs the same ownership protection as other install targets. |
| #55 · P1 · fixed (next section up) | `scripts/common.sh:766`, `scripts/common.sh:777` | The next login deletes a user's restored Kirigami link. Seeded the target link to KDE's desktop plugin before install. Uninstall restored it. The generated cleanup script subsequently removed it because it pointed to the expected plugin, even though this cleanup had never created that link. Verified the link existed immediately after uninstall and was gone after running the hook. |
| #56 · P2 · fixed (next section up) | `uninstall.sh:372`, `scripts/common.sh:755`, `scripts/common.sh:764` | Uninstall tries to create the pass-through inside a path it just restored to the user. Seeded a regular file at the Platinum QML module path. Install succeeded and uninstall restored its contents, but then failed at mkdir. A second uninstall failed identically. With a pre-existing directory containing only a personal file, uninstall instead succeeded and added its own qmldir inside the restored directory. |
| #57 · P2 · fixed (next section up) | `uninstall.sh:143`, `uninstall.sh:150` | A valid GTK asset filename can block rollback. Seeded a regular file named `custom\blue.svg` in gtk-3.0/assets. Apply succeeded. Uninstall refused the untouched backup as damaged. Running GNU sha256sum in strict check mode directly on that same SUMS file reported OK. Its escaped filename format includes a leading backslash before the hash, which the new parser rejects. |
| #58 · P3 · fixed (next section up) | `scripts/common.sh:755`, `uninstall.sh:372` | Uninstall preview misses the pass-through and login cleanup. In another fresh home, plain install, preview and uninstall all exited 0. The preview omitted the pass-through; the actual run created it and reported doing so. The preview checks for the existing qmldir while the real uninstall first removes it. |

**Previous findings.** The nested suite now launches a Qt Quick app from an environment inherited before uninstall, covering the original #49 failure. Empty backups, the named menu icon and slider focus checks passed (#50–52). **#53 (P3, reopened for narrow controls):** the replacement fixture at `dev/quick-regions.qml:93` sets the button to 140 px and passes. Restoring just the original 102 px width in temporary copies of the two fixtures reproduced the original difference: a 103×51 Quick popup beside a 102×51 widget popup and 145 differing pixels along the right edge. The wider test does not establish narrow-popup parity.

**Other checks and limits.** Installer 249/249, nested live 19/19, Qt Widgets 135/135, Qt Quick 19/19 and Plasma 7/7. Built all three plugins with ASan/UBSan and ran the Quick scenes and decoration preview without sanitizer diagnostics (leak detection disabled). Rendered widget galleries at scales 1, 1.25, 1.5 and 2. Inspected the nested maximized window and desktop menu. Compared checkbox, radio and disclosure-triangle crops with the private reference at 4×. Independent samples matched the documented desktop color (#63639C) and menu-bar column. Parsed 11 SVGs, three Plasma metadata files and the color scheme. A path and binary-diff scan of 42 reachable commits found no reference assets or font binaries; the text-table provenance question remains deferred under #25.

Physical screens, a real login or systemd session, library upgrades and a screen reader session remain unverified. Deferred login behavior was exercised by running the actual generated hook in throwaway homes. This review changed only the two logs.

## 2026-11-21, Claude Code (Claude Opus 5.5) — fixes for Codex's findings #49–#53

Verified each by reading the code (and Codex's reproductions), then fixed
them with a test for each. Uncommitted at the time of writing.

| Finding | Verified | Fix |
|---|---|---|
| #49 | yes (read: the session's processes keep `QT_QUICK_CONTROLS_STYLE=Platinum` from the login script; uninstall removed the module; a running environment can't be changed from outside) | uninstall.sh leaves a pass-through: the module only forwarding to KDE's style (`import org.kde.desktop 1.0`) and Kirigami's link, so apps started from the old environment still start, with KDE's look. A one-shot login script (`macos9-theme-cleanup.sh`) removes what it recognizes, the folders it made, and itself at the next login. A reinstall before that runs it first. Tests: an app started from the session's environment after uninstall starts (offline), a launcher held across the uninstall starts one (live test, real Plasma), a reinstall takes the pass-through's place, nothing is left after the next login. |
| #50 | yes (read: `sha256sum -c` exits 1 on an empty list) | The copy's files are compared with the checksum list: each file must be listed, each listed file there and unchanged. An empty list with no files passes; a list cut short is now caught (it wasn't before). Tests for both. |
| #51 | yes (read: the row item had no icon) | The row item takes the action's icon (theme name, file or qrc URL) and the style lays it out as in QMenu (18 px row, label at 41 px). The checked menu now has an icon row on both sides: still pixel exact. |
| #52 | yes; also true for widget sliders (the style drew no focus) | While the keyboard moves the focus, two 1 px #6666CC lines either side of the focused thumb (a ring would be cut off: the thumb fills the slider's height). Drawn by the style, so QSlider, Qt Quick's Slider (through KDE's bridge) and each RangeSlider handle show it. Checked with real Tab focus in `dev/quickkeys.cpp`. |
| #53 | yes (the fixture's combo box was only as wide as its rows, so another font made the list 1 px wider; read: a Binding's value runs even while off) | The fixture's combo box is 140 px on both sides. The combo's width binding reads rows only while Platinum, and only rows still in Platinum's look while the style changes. KDE's Menu still logs one binding loop of its own during a live switch (FINDINGS.md). |

### Checks

- `dev/test-install.sh`: 249 of 249. `dev/test-install-live.sh`: 19 of 19.
- `dev/check-quick.sh`: 19 of 19 (menus with an icon row; focus on
  three kinds of slider). `dev/check-style.sh`: 135 of 135.
  `dev/check-plasma.sh`: 7 of 7.

### Limits

- The pass-through covers apps started before the next login; the
  session's environment itself only changes with that login.
- Icons from image providers (`image://`) aren't drawn in menu rows.
- No screen reader session; not on the user's desktop.

## 2026-11-21, Codex (GPT-6) — full audit after the Qt Quick implementation

Reviewed main at `88a3732`. All installer and desktop runs used a fresh archive, throwaway homes and private runtime directories. The checks in the audit request passed 407/408. Additional cases uncovered two ways the normal rollback tests can give a user false confidence.

| Finding | File and line | Impact and verification |
|---|---|---|
| #49 · P1 · fixed (next section up) | `install.sh:142`, `uninstall.sh:272`, `dev/test-install-live.sh:163` and `:190` | New Qt Quick apps can fail to start after a successful uninstall until the login environment is refreshed. In a seeded home, applied Platinum, sourced the generated login script, and successfully opened the gallery. Ran uninstall in that same shell (exit 0), then launched the same gallery again. It exited 2 with “module Platinum is not installed”. Clearing the two Qt Quick exports let it start with KDE's style (exit 0). Uninstall deletes the selected QML module while existing launchers retain its name. The live test sources the hook in a child for its first probe and runs its final probe from a parent that never inherited those exports. Verify the fix with one long-lived launcher across uninstall. |
| #50 · P2 · fixed (next section up) | `scripts/common.sh:703`, `uninstall.sh:138`, `uninstall.sh:148` | Normal uninstall refuses a valid backup if no original settings files existed. Applied in a disposable fresh profile. The generated SUMS file was present and zero bytes because there were zero regular files to hash. Uninstall exited 1 and reported damage before restoring the original absence of the files. A separate profile seeded with a single kwinrc passed the same restore. Handle a verified empty inventory while continuing to reject a truncated checksum list for a nonempty backup. |
| #51 · P2 · fixed (next section up) | `style/quick/Platinum/MenuItem.qml:34`, `style/quick/platinumitem.cpp:60` | Qt Quick menu items lose their action icons. Rendered an open menu twice, changing only the row's icon from empty to `document-open`. Platinum's two images were identical. KDE's control under the same widget style changed 348 pixels. The override hides the content containing KDE's icon and its replacement never sets the icon in the menu style option. The measured menu layout includes a 16 px icon row (`docs/REFERENCE.md`, “Menu items”). |
| #52 · P2 · fixed (next section up) | `style/quick/Platinum/RangeSlider.qml:48`, `style/quick/platinumitem.cpp:297` | Keyboard focus is invisible on a range slider. Compared the slider crop before and after giving its first handle focus with Qt.TabFocusReason. The control and handle reported active focus. Platinum changed zero pixels; KDE's control visibly changed. Both original handles are hidden and the new painted thumb receives pressed and enabled state only. Include focus on each handle in the accessibility checks. |
| #53 · P3 · fixed (next section up) | `style/quick/Platinum/ComboBox.qml:40`, `dev/quick-regions.qml:92`, `dev/quickref.cpp:78` | The 19/19 Qt Quick result did not reproduce with a clean home. The suite reported “FAIL combo 145 of 5202 px differ (bbox (99, 0, 102, 50))”. In a second run instrumented only to read geometry, the 102 px button opened a 103×51 Quick popup; the widget reference was 102×51. The right bevel falls outside the expected column. The fallback log also reports a width binding loop during the switch to Fusion, although its final image matched. The one-pixel difference was measured against the widget fixture; its width is not a fixed OS 9 reference measurement. |

### Checks and limits

1. **Installation and undo.** The stock installer suite passed 230/230, including the changed Kirigami link ownership checks and earlier rollback regressions. The nested two-output live suite passed 17/17 and restored both panels, their widgets, the clock setting and the seeded config files. The extra rollback cases above used the actual generated login hook, a private runtime and a stand-in systemctl. A real systemd session, upgrade in place and physical login were outside this test.
2. **Application style and Qt Quick.** All 135 widget comparisons passed. Qt Quick passed 18/19, including menu-edge, dialog, drawer, range-slider geometry, switch keyboard/accessibility and Fusion fallback fixtures. Visually inspected gallery output and a nested System Settings Application Style page. Rendered widget galleries at 1, 1.25, 1.5 and 2. Built the widget, Quick and decoration plugins with ASan/UBSan; the Quick control scenes and decoration preview completed without sanitizer diagnostics (leak detection disabled). The System Settings window rendered, although portal and KDE helper services logged startup failures in its private bus. Physical mixed-DPI transitions, a screen reader session, exhaustive interactive control states and performance under load remain unverified.
3. **Decoration.** Inspected the maximized window in nested KWin and the instrumented preview, including inactive and long-title windows. The decoration implementation itself has no change since the prior audit. Interactive tiling and library upgrades were not retested.
4. **Plasma.** All seven menu-bar/dock crops matched. Inspected the menu and desktop image. Parsed 11 SVGs (also checked for duplicate IDs within each), three Plasma metadata JSON files and the color scheme. The installed layout and source match apart from the generated-file comment. This pass did not repeat edit-mode, auto-hide, crowded-dock or vertical-panel interaction checks.
5. **Fidelity.** Compared checkbox, radio and disclosure-triangle reference/render pairs at 4×. Re-sampled the private desktop image: (5,500) was #63639C, and the column at x=700 was white at row 0, #DDDDDD at 17, #999999 at 18 and black at 19. The popup-window placement issue already recorded under #3 remains unverified against a KDE control on real hardware.
6. **Documentation.** The audit request lists the correct five suites. Its 19/19 Quick expectation differs from the clean-home result. The live test's “after uninstall” result covers a fresh process environment; #49 describes the missing inherited-environment case.
7. **Publication.** Scanned all 41 locally reachable commits for binary diff entries and reference, image, font and ROM filenames. No matching entries surfaced. Text-encoded pixel tables and naming remain subject to the existing publication decision under #25. The private checkout was used read-only.

## 2026-11-21, Claude Code (Claude Opus 5.5) — Qt Quick dialogs, drawers and range sliders (finding 3, step 6)

Working tree after `6e3d450`; uncommitted at the time of writing.

### What was done

- **Measured** the plain modal dialog frame (`dialog-modal-plain.png`) and
  the movable alert frame (`dialog-save-changes.png`) into REFERENCE.md
  "Dialog frames".
- **Style**: `PE_PlatinumModalFrame` (a custom primitive) draws the plain
  modal frame; the slider draws its groove and thumb only when
  `subControls` asks (QSlider always asks for both).
- **Qt Quick**: `Dialog` in the modal frame on its white (View) body,
  without KDE's dimmed backdrop; `Drawer` framed like a menu on its open
  side (derived: Mac OS 9 had none); `RangeSlider` from the QSlider's groove
  and two thumbs, KDE's hidden handles kept on the thumbs.

### Checks

- `dev/check-style.sh`: 135 of 135 (new: the frame's four edge bands
  against the capture, 0 differing pixels; the 131 others unchanged).
- `dev/check-quick.sh`: 19 of 19 (new: the dialog's frame bands, the range
  slider against a QSlider with a second thumb, KDE's handles within 1 px
  of the thumbs, the drawer's edge against a menu's; each also after a
  switch to Fusion against KDE's style).
- `dev/test-install.sh`: 230 of 230.

### Limits

- KDE's dialog header keeps its close button (Mac OS 9 modal dialogs had
  none); the dialog's title stays KDE's heading.
- Vertical range sliders and the other drawer edges (right, top, bottom)
  are drawn but not checked.
- Not seen on the user's screens.

## 2026-11-21, Claude Code (Claude Opus 5.5) — Qt Quick style installed (finding 3, step 8), switch and real-session checks

Working tree after `f00439e`; uncommitted at the time of writing.

### What was done

- **Packaging.** install.sh builds `style/quick` and installs it in
  `~/.local/lib/macos9-theme/qml/Platinum` (a folder target with checksums)
  and links `kf6/kirigami/platform/Platinum.so` to KDE's plugin in the
  style's plugin folder. Links are a new target kind: recorded with where
  they point, put in place under a recorded temporary name, removed only
  while they still point there (a re-pointed link is left alone), and a
  link already in the way is moved aside and put back. The login script
  sets `QT_QUICK_CONTROLS_STYLE=Platinum` and `QML_IMPORT_PATH` only when
  `widgetStyle` is Platinum (`kdeglobals`, else `kdedefaults/kdeglobals`),
  the user hasn't set the variable, and KDE's `org.kde.desktop`
  (`kde-qmlmodule.version`) is the version install.sh saw (finding 44's
  login part). If KDE's Qt Quick style or Kirigami's plugin is missing,
  the Qt Quick style is left out.
- **Switches** (plan step 5): `dev/quickkeys.cpp` presses Space on a
  `Switch` and a `SwitchDelegate` and reads their accessible role and
  state: the same as with KDE's style. Part of `dev/check-quick.sh` now.
- **Real session**: `dev/quick-live.qml` in the nested KWin with the
  Platinum decoration: the menu, the combo box's list over its button and
  the help balloon render right as in-window pop-ups (Qt Quick's default).
  A menu as its own window, opened by a real click, draws its frame and
  shadow with see-through corners.

### Checks

- `dev/test-install.sh`: 230 of 230 (new: the Qt Quick folder and link
  installed and removed, a user's link moved aside and back, a re-pointed
  link left alone, the login script on with Platinum, off with Breeze, not
  over the user's own choice, not after a KDE Frameworks upgrade, no
  duplicate path).
- `dev/test-install-live.sh`: 17 of 17 (new: a Qt Quick app started with
  the login script's environment after `--apply` gets the Platinum Qt
  Quick style; after uninstall KDE's).
- `dev/check-quick.sh`: 13 of 13.

### Limits

- A menu opened as its own window lands at the window's corner, not where
  asked; KDE's style wasn't compared (its menu didn't open in that test).
- Not on the user's desktop; no real login.
- Dialogs, drawers and the range slider are still KDE's.

## 2026-11-21, Claude Code (Claude Opus 5.5) — Qt Quick style built (finding 3, steps 2-5 and 7)

Built `style/quick` from the spike (menus, menu bar, combo box list,
tooltips, switches) and a pixel check for it, `dev/check-quick.sh`.
Working tree after `3fd0e68`; uncommitted at the time of writing.

### Checks

- `dev/check-quick.sh`: 12 of 12. Each Qt Quick piece equals its widget
  counterpart pixel for pixel (menu with the first and with the last row
  selected, the combo box's open list, the menu bar, a switch's indicator,
  a tooltip); after switching the app to Fusion while running, each equals
  KDE's own style under Fusion. The fallback half found two bugs first
  (rows kept a bound width; KDE's list stayed over the button), both fixed.
- System Settings (`kcm_mouse`) in the nested KWin with the style: runs, no
  QML errors, the sidebar's switch is a Platinum check box.
- `dev/check-style.sh` and `dev/check-plasma.sh` not rerun: the widget
  style is unchanged since 131/131 and 7/7.

### Limits

- Software renderer and offscreen windows; real pop-up windows (menus as
  their own Wayland surfaces) not checked; no menu opened in a real app.
- Switches: Space toggling and the accessible checked state not checked.
- Not installed: install.sh and the login script don't know the Qt Quick
  style yet (step 8).
- Dialog, drawer and range slider still KDE's (step 6).

## 2026-11-21, Claude Code (Claude Opus 5.5) — Qt Quick spike (finding 3, step 1)

Built the spike in `spikes/qtquick/` (sandbox only) and ran the checks the
plan lists; full results in docs/FINDINGS.md "Qt Quick style spike". Also
changed `style/platinum/platinumstyle.cpp`: with no widget, a menu row's
place and the shortcut gap come from properties on `styleObject`.

| Finding | What the spike showed |
|---|---|
| #43 | `import org.kde.desktop 1.0` loads; fallback controls are KDE's (`KQuickStyleItem` button background), ours are used. |
| #44 | The run-time part works: switching the app's QStyle to Fusion brings KDE's look back and back again (after two fixes: a hidden `QWidget` for `StyleChange`, and hiding KDE's parts by opacity instead of replacing them). The login-script part is for step 8. |
| #45 | Rows drawn through our item with the row's place on `styleObject` match the widget `QMenu` pixel for pixel, selected first and last rows included. |
| #46 | Not exercised (lists are step 6). |
| #47 | Same pattern found in `Menu` itself: KDE's `Menu.delegate` makes KDE's `MenuItem` for actions and submenus, so ours overrides it; the combo box is step 3. |
| #48 | Menus ignored the asked position; comparisons find the pop-up by its pixels and fail if it's missing. |

### Checks

- Menu vs widget `QMenu`: 16,376 of 16,380 pixels equal (the other 4 are
  see-through in both), first and last row selected.
- Kirigami's seven color sets and units: identical to KDE's style with the
  link, different without it.
- `QGuiApplication` with and without KDE's platform theme: opens, KDE's
  look.
- System Settings (`kcm_mouse`) in the nested KWin: runs, our module and
  KDE's Kirigami plugin loaded, no QML errors.
- `dev/check-style.sh` 131/131 and `dev/check-plasma.sh` 7/7 after the
  style change; no build warnings.

### Limits

- Software Qt Quick renderer and the nested KWin only; no keyboard or
  screen reader checks yet; real pop-up windows not checked.
- The spike's code isn't installed by install.sh.

## 2026-11-21, Claude Code (Claude Opus 5.5) — the Qt Quick plan revised for findings #43–#48

All six are about the plan for #3 (PLAN.md), not shipped code; nothing was
built. Checked each claim against the installed files, the style source
and the captures, then rewrote the plan.

| Finding | Verified | Change to the plan |
|---|---|---|
| #43 | yes (read): KDE's `qmldir` exports all 52 controls at 1.0 only | The fallback is pinned, `import org.kde.desktop 1.0`; the spike checks where each control actually comes from. |
| #44 | yes (read: the planned conditions didn't include the selected style) | Two layers: the login script sets the variable only when `widgetStyle=Platinum` at login (plus the user-override and version checks), and every override applies only while the app's QStyle is Platinum (`Binding { when }` restores KDE's look), so switching away takes effect at once, in running apps and in apps started later in the same session. Activation cases added to the checks. |
| #45 | yes (read): `platinumstyle.cpp` takes the first/last-row and combo branches from `QMenu`/`QComboBox` pointers; KDE's bridge passes no widget | Draw through our own small C++ Qt Quick item instead of KDE's bridge; it passes row context through `QStyleOption::styleObject` properties. Spike compares selected first/last rows, a separator and a combo row with the widget renders. |
| #46 | yes: sampled `dialog-file-open.png` (780,341) = #CCCCFF and `popup-open.png` (700,306) = #333399; REFERENCE.md lines 95, 123, 158 agree | Menus and combo rows #333399 with white text; list rows #CCCCFF with black text; Finder's label inversion not used; selection, keyboard focus (the #16 ring) and hover kept apart; separate fixtures for views and menus. |
| #47 | yes (read): `ComboBox.qml` declares its own `popup: Menu` and `delegate: MenuItem` | Our `ComboBox` keeps KDE's closed control and replaces only `popup` and `delegate`; its real pop-up is tested. |
| #48 | yes (read): `dev/quickshot.cpp` grabs only the main window | Region tests set `popupType: Popup.Item` and assert the pop-up's pixels are present; real pop-up windows are checked in the nested KWin. |

Also from Codex's notes: the Kirigami platform plugin link is now a spike
question (needed or not); if it ships, install.sh gets a link target kind
with its own tests. Using KDE's private `StyleItem` bridge is put to the
user as a decision (the project rule allows only officially supported
hooks); the plan recommends our own item, which needs no private module.
Switches keep their role, checked state and Space toggling.

### Checks

- Plan text only. The claims above were checked by reading the installed
  qqc2-desktop-style 6.32 files, `style/platinum/platinumstyle.cpp`,
  `dev/quickshot.cpp`, and by sampling two private captures.

### Limits

- Nothing was built or run; Codex's probes (#43, #44, #47, #48) weren't
  repeated here. The spike is where the plan gets proven.

## 2026-11-21, Codex (GPT-6) — Qt Widgets and Qt Quick plan review

Reviewed the proposal for #3 at `7b20bd8`. Keep the existing Platinum QStyle. A one-control Qt Quick style successfully reused KDE's widget-backed button after correcting the fallback import. All findings below concern the proposed work or its acceptance tests.

| Finding | Location | Evidence and change needed in the plan |
|---|---|---|
| #43 · P2 · addressed in the plan (next section up) | `PLAN.md:184` | The proposed fallback can prevent a Qt Quick app from opening. Tested a minimal custom module exporting ToolTip 2.0. With `import org.kde.desktop auto`, the loader requested KDE's nonexistent module version 2.0 and quickshot exited 2, with and without the KDE platform theme. Using `import org.kde.desktop 1.0` loaded our marked tooltip and a fallback button whose background was a KDE KQuickStyleItem. The installed KDE qmldir exports its controls at 1.0. Pin the tested import and check actual control origins in the spike. |
| #44 · P2 · addressed in the plan (next section up) | `PLAN.md:194`, `PLAN.md:234`, `README.md:24` | The login script as proposed selects custom controls even after a plain install or after switching back to Breeze. Its conditions check an existing environment override and a package version, but omit the selected application style. The custom tooltip loaded in a fresh home with no Platinum widget style configured. Define how activation follows the selected style and verify install-only, apply, switching away, and launching another app in the same session. A check performed only at login cannot update the environment of an already-running app launcher. |
| #45 · P2 · addressed in the plan (next section up) | `PLAN.md:188`, `style/platinum/platinumstyle.cpp:1333` | Reusing the menu renderer loses edge information. KDE 6.32 calls CE_MenuItem without a QWidget; Platinum takes its first/last-row and combo-popup bevel branches from a QMenu or QComboBox pointer. A selected first row therefore cannot get the first-row treatment through that call alone. Include a selected first and last row, separator, and combo row in the spike. Pass row context explicitly to shared painting code if those comparisons fail. Verified by tracing both implementations and the measured top-edge rule in `docs/REFERENCE.md:129`. [KDE bridge source](https://github.com/KDE/qqc2-desktop-style/blob/v6.32.0/plugin/kquickstyleitem.cpp#L1699) |
| #46 · P2 · addressed in the plan (next section up) | `PLAN.md:228`, `docs/REFERENCE.md:95`, `docs/REFERENCE.md:123` | Applying dark lavender and white to every selected delegate conflicts with the reference and the existing widget palette. Re-read the private captures: the file-dialog list at (780,341) was #CCCCFF; the popup menu at (700,306) was #333399. Finder label inversion is another distinct case documented at reference line 158. Give ordinary views and menus separate reference fixtures and distinguish keyboard focus, hover and selection. |
| #47 · P2 · addressed in the plan (next section up) | `PLAN.md:228`, installed `org/kde/desktop/ComboBox.qml:37` and `:141` | A top-level menu override does not restyle the fallback combo's popup. Exported marked Menu and MenuItem overrides and instantiated both a standalone Menu and a fallback ComboBox. The standalone menu had our marker; the combo's popup retained KDE's Menu with no marker. KDE's ComboBox constructs its menu and delegate locally. Include an explicit combo override or adaptation and test its actual popup while preserving the existing widget-backed closed control. |
| #48 · P3 · addressed in the plan (next section up) | `PLAN.md:231`, `dev/quickshot.cpp:45` | A valid screenshot can omit the popup being tested. Rendered the same 80×50 solid-color popup inside a 200×120 root. With Popup.Item the PNG contained all 4,000 popup pixels. With Popup.Window it contained zero. Both captures exited 0. Set Popup.Item for deterministic region tests, assert popup pixels, and use the nested compositor to verify separate popup windows. |

**Kirigami and packaging.** With the custom import fixed, the sampled grid unit and text color were identical with and without a per-style plugin link (18 and #232629). Qt's loader trace showed the actual KDE platform plugin loading through the alias; those two values alone cannot verify plugin selection. If the link ships, give it an ownership and uninstall test: the present installer recognizes file and directory targets and explicitly excludes links in `scripts/common.sh:458`. The installed private bridge is also a dependency under the project's supported-hooks rule; decide whether using it is acceptable before building the overrides around it.

**Scope.** Used Qt 6.12.0, qqc2-desktop-style/Kirigami 6.32.0 and the existing QApplication-based quickshot with temporary homes, private runtime paths and offscreen rendering. These probes establish module selection and capture behavior. They did not exercise System Settings, a QGuiApplication-only client, keyboard or assistive technology interaction, or a login/upgrade cycle. For switches, retain switch semantics and verify keyboard toggling and accessible checked state when changing their appearance. No shipping implementation, plan text or private assets were changed.

## 2026-11-21, Claude Code (Claude Opus 5.5) — fixes for Codex's findings #39–#42

Wrote a test for each first and ran it against `cdbde37`: #39, #40 and #42
failed as described; the run stopped before #41's case (read instead).
Then fixed all four. Uncommitted at the time of writing.

### Verification and what was done

| Finding | Verified | Fix |
|---|---|---|
| #39 | yes, reproduced (`first` lost, `second` in place) | When more than one thing was moved aside from the same place, uninstall first moves every later one into the dated folder (`later-versions/`, with a warning naming it), then puts back the one from before the first install. Later ones go first, so a second run after an interruption can't put a later one over the original. Tested: `first` back in place, `second` kept and named. |
| #40 | yes, reproduced (a missing `kdedefaults/custom-settings` passed) | The `SUMS` check no longer drops "open or read" failures (only duplicates of a top-level entry already reported) and no longer ignores the check's exit status: a missing or changed file anywhere in the copy, or an unreadable `SUMS`, stops uninstall before any change. Tested, including the way out the message gives (move the copy away, run again). |
| #41 | yes (read; tested after the fix) | `installed_tree` also counts folders: a folder that holds no installed file is the user's, so the installed folder counts as changed and a reinstall moves it aside (put back by uninstall). Uninstall already kept such folders (#35); tested both. The theme's own sources have no empty folders. |
| #42 | yes, reproduced (three "No such file" lines) | `record_sums` does nothing in a dry run (no build to read, no record written). The main scenario checks a fresh-home dry run prints no errors. |

### Checks

- `dev/test-install.sh`: 214 of 214 (21 new).
- `dev/test-install-live.sh`: 15 of 15.
- Style and Plasma checks not rerun: no style or Plasma file changed.

### Limits

- Still no real desktop, real login or real systemd failure.
- Which version goes back in place for #39 is a choice: the one from
  before the first install (README says so); later ones are kept, not put
  back.

## 2026-11-21, Codex (GPT-6) — fourth pre-install audit

Reviewed main at `cdbde37`, including the fixes for #34–38. Used a fresh archive, disposable homes and private runtime directories. The regression tests for all five fixes passed. The first two cases below exercise variants the regression tests miss.

| Finding | Location | Verification and consequence |
|---|---|---|
| #39 · P1 · fixed (next section up) | `uninstall.sh:223`, `uninstall.sh:270`, `uninstall.sh:278`, `uninstall.sh:282` | Two displacements of the same regular file lose the oldest original. Seeded a custom `Platinum.colors`, installed, replaced the installed file with different custom contents, installed again, then uninstalled. All three commands returned 0. Only the second custom version remained anywhere in the test home. Uninstall marks the destination as gone when it removes the installed file, restores the first saved file, then uses the same stale marker to move the second saved file over it. This can happen with plain installs, before applying the theme. |
| #40 · P2 · fixed (next section up) | `uninstall.sh:124`, `uninstall.sh:133`, `uninstall.sh:163` | A missing file inside a backed-up directory passes validation. Seeded `kdedefaults/custom-settings`, applied the theme, and removed only that file from the backup. Uninstall reported a successful restore and exited 0. The file disappeared from the active config. The top-level directory still passes the existence check, and the checksum pipeline filters out the missing-file diagnostic and ignores the exit status. The dated copy of the pre-uninstall state can aid manual recovery if it still contains the wanted version. |
| #41 · P3 · fixed (next section up) | `scripts/common.sh:395`, `scripts/common.sh:399`, `scripts/common.sh:530` | Reinstall drops user-added empty folders. Created an empty `user-templates/` under the installed desktop theme and ran plain install again. The folder disappeared. The ownership check skips directories, so an empty addition does not trigger preservation before the tree is replaced. |
| #42 · P3 · fixed (next section up) | `install.sh:69`, `scripts/common.sh:349`, `scripts/common.sh:495` | In a fresh disposable home, `install.sh --dry-run` returned 0 but emitted three “No such file or directory” diagnostics for the two plugins and the login script. The checksum step tries to inspect build outputs under `/nonexistent` before the dry-run return. This makes an otherwise successful preview look broken. |

### Checks, in audit-request order

1. **Packaging.** `dev/test-install.sh` passed 193/193, including repeat installs, interruption/retry fixtures, symlink checks and the new checksum cases. `dev/test-install-live.sh` passed 15/15 in nested Plasma, including shell replacement and restoration of both panels, their widgets, a clock setting and the fixture's config and GTK files. The four findings above came from additional runs independent of the stock assertions. No login on a physical desktop, real systemd service failure, or upgrade of the installed Qt/KWin libraries was exercised.
2. **Application style.** All 131 native-scale region comparisons passed. Rendered the widget gallery, dialog, menu and focus sheets at 1, 1.25, 1.5 and 2. Inspected the fractional-scale renders and ran the instrumented style renderer with ASan/UBSan and leak checking disabled. No sanitizer diagnostic. The style source is unchanged since the prior audit. Runtime style changes, all keyboard paths, physical mixed-DPI transitions and painting performance were not exhaustively exercised. Qt Quick controls outside the QStyle remain tracked in #3.
3. **Decoration.** Built both plugins and inspected the maximized nested KWin screenshot and the ASan/UBSan decoration preview, including the long title. No sanitizer diagnostic. Interactive tiling, physical scaling and behavior across a KWin upgrade remain unverified.
4. **Plasma.** All seven menu-bar and dock comparisons passed. Parsed 11 theme SVGs, three package metadata JSON files and the color scheme. The generated layout matches the source apart from its generated-file comment. Inspected the nested menu and desktop render. The two-output fixture covers the chosen main-screen layout. This pass did not repeat edit-mode, vertical/auto-hide or crowded-dock interaction tests.
5. **Fidelity.** Compared fresh check-box, radio and disclosure-triangle renders to the corresponding private captures side by side at 4×. Independently sampled the desktop base at (5,500), RGB (99,99,156), and the menu bar at x=700, rows 0, 17, 18 and 19 (white, #DDDDDD, #999999 and black). Those values match the reference notes.
6. **Documentation.** All four expected suite counts in the request match the observed results. The README's put-back guarantee at line 62 does not cover the observed outcome in #39. The changelog accurately describes the single-displacement and top-level backup fixtures that passed.
7. **Publication.** Scanned names and binary diff entries across all 35 locally reachable commits. No tracked reference paths or binary entries surfaced. This does not establish provenance of pixel values encoded as text. The existing measured-glyph and naming decisions remain for public release. No reference assets were added to the project.

## 2026-11-21, Claude Code (Claude Opus 5.5) — fixes for Codex's findings #34–#38

Wrote a test scenario for each first and ran it against `1c47e23`: #34 and
#35 failed as described (the run stopped in #35's second case). Then fixed
all five. Uncommitted at the time of writing.

### Verification and what was done

| Finding | Verified | Fix |
|---|---|---|
| #34 | yes, reproduced (a link `kdedefaults/kdeglobals` → a dotfile: the switch rewrote the dotfile, uninstall put back only the link) | `check_backup_links` also looks inside every copied folder (`kdedefaults`, GTK `assets`) and stops before any change, naming the link. Tested: install `--apply` refuses, nothing changes, the dotfile keeps `ColorScheme=Custom`. The live test now runs `install.sh` again after the switch, which passes, so Plasma itself puts no links there. The user's real config has none either (checked read-only). |
| #35 | yes, reproduced (an added `my-variant.svg`, a changed `metadata.json` and a replaced color scheme were all deleted) | The record keeps a checksum of every file installed, inside folders too (record format 4; written before each copy, old ones dropped after it). Uninstall removes only files that still match, then the folders that held them if empty; anything else stays and is listed in a warning. A changed installed file is left as the user's. A reinstall moves a changed installed file or folder aside like anything else in its way, and uninstall puts it back. Tested both. |
| #36 | yes (read; reproduced in the new test) | The config copy has a `SUMS` file. Before stopping the shell, uninstall checks every listed entry is in the copy (or was absent) and every checksum matches; if not, it stops with nothing changed, names what's wrong, and says how to remove the theme without restoring (move the copy away). Tested with a missing and with a changed `kwinrc`. |
| #37 | yes, reproduced (the dry run warned the earlier color scheme would stay aside) | The dry run remembers what the real run would have removed, so it reports the same put-backs. |
| #38 | yes (read; reproduced with a stand-in systemd whose starts fail) | Uninstall writes `shell-stopped` in its state folder before stopping the shell and removes it once the shell is up (the direct route now waits for the shell on the session bus). If the start fails, it finishes the rest, exits 1 and says how to start the shell; the next run starts it first, even when nothing else is left. Tested: first run exits 1 with the config restored, second run starts the service and exits 0. |

### Checks

- `dev/test-install.sh`: 193 of 193 (38 new).
- `dev/test-install-live.sh`: 15 of 15 (new: `install.sh` again after the
  switch).
- Style and Plasma checks not rerun: no style or Plasma file changed since
  131/131 and 7/7.

### Limits

- Still no real desktop, real login or real systemd failure.
- The checksum check costs one `sha256sum` per installed file (about 50)
  on install and uninstall.
- A record or config copy from an earlier version (format 3, no `SUMS`) is
  refused; only test homes had them.

## 2026-11-21, Codex (GPT-6) — third pre-install audit

Reviewed main at `05cd9bd`. All desktop operations used throwaway homes. The following cases are additional to the project's passing tests.

| Finding | Location | Impact and verification |
|---|---|---|
| #34 · P1 · fixed (next section up) | `scripts/common.sh:496`, `scripts/common.sh:525` | A link inside a backed-up directory can lose its target's original contents. Linked `kdedefaults/kdeglobals` to a custom dotfile in the test home, then ran apply and uninstall. Both exited 0. The dotfile's original `ColorScheme=Custom` became `Platinum` and stayed that way. The link check visits the listed entries only, and the recursive backup preserves the child link itself. |
| #35 · P1 · fixed (next section up) | `uninstall.sh:181`, `uninstall.sh:184`, `README.md:62` | Uninstall deletes user additions inside an installed package. Added `my-variant.svg` to the installed Platinum desktop theme after an ordinary install. Uninstall succeeded and no copy of that file remained in the throwaway home. The removal checks only the recorded path's type before recursively deleting it. The same type check also treats a replacement regular file as installed, despite the README's promise to preserve a user's replacement. |
| #36 · P2 · fixed (next section up) | `uninstall.sh:96`, `uninstall.sh:136`, `uninstall.sh:146` | An incomplete backup can produce a successful partial restore. After apply, moved the saved original `kwinrc` out of the backup while retaining its entry and the absence list. Uninstall reported success and archived the backup. The left button setting stayed at Platinum's `X` instead of the original `M`. |
| #37 · P3 · fixed (next section up) | `uninstall.sh:184`, `uninstall.sh:203` | Dry-run reports a collision that the real uninstall resolves. Installed over an existing Platinum color scheme, then ran preview and actual uninstall consecutively. Preview warned that the earlier file would stay displaced. Actual uninstall returned 0 and put it back. Preview checks the path while the installed file is still there. |
| #38 · P2 · fixed (next section up) | `uninstall.sh:144`, `uninstall.sh:148`, `scripts/common.sh:597` | If both shell start attempts fail, retrying uninstall can succeed while Plasma remains stopped. A private systemctl stub recorded a successful stop and two failed starts. Uninstall exited 1. Enabled starts and retried. Uninstall exited 0 without calling systemctl, and the simulated service remained inactive. The script had already archived the backup and only starts the shell inside the restore branch. |

### Coverage and limits

1. **Install and restore.** The installer suite passed 155/155. The nested live suite passed 14/14, including replacement of the shell process, both original panels with their widgets, the clock's seconds setting, and byte-for-byte restoration of the fixture's config and GTK files. The extra cases above identify configurations outside those tests. Coverage applies to the tested plugin builds, service paths and config files. A real login, a Qt/KWin upgrade, and a real systemd failure were outside this run.
2. **Application style.** The build passed and all 131 reference regions matched. Rendered the gallery at 1, 1.25, 1.5 and 2. The fractional-scale gallery views retained recognizable controls and visible selection. The exact pixel count applies to the native-scale test. ASan/UBSan completed the stock style render with leak detection disabled. These exercises do not cover every style transition, null option, keyboard traversal, or hot path.
3. **Decoration.** The instrumented decoration renderer completed and displayed title bars and controls for the fixture windows. Physical mixed-DPI output, interactive tiling and compositor upgrades remain unverified in this pass.
4. **Plasma.** All seven measured parts matched. All 11 theme SVGs parsed. Inspected the nested desktop with the menu open. The main-screen-only panel layout remains the accepted #21 behavior. Edit mode, vertical/auto-hide docks and two physical 4K screens were outside this run.
5. **Fidelity.** Independently sampled the private desktop capture. Pixel (5,500) was `#63639C`. At x=700 the menu bar was white at y=0, `#DDDDDD` at y=1 and 17, `#999999` at y=18 and black at y=19, matching the reference notes. Visually compared the enlarged check, radio and disclosure triangle crops.
6. **Documentation.** The four requested check counts in the audit request matched this checkout. The README's recovery promises need qualification for #35 and #38.
7. **Publication.** A filename and binary-diff scan of the 33 reachable commits found no reference image paths, font binaries or ROMs. That scan cannot establish provenance of numeric tables. The glyph-derived menu data and naming decision remain release questions under #25 and PLAN.md. The private reference checkout was read only.

## 2026-11-21, Claude Code (Claude Opus 5.5) — fixes for Codex's findings #27–#33

Verified all seven by reading the code and reproducing them, then fixed
them. Working tree after `ece4355`; uncommitted at the time of writing.

### Verification and what was done

| Finding | Verified | Fix |
|---|---|---|
| #27 | yes, reproduced (new test: a target replaced by the user's folder made the first uninstall exit 1 with the record intact, so a second run removed the login hook it had just put back) | `uninstall.sh` takes each entry off the record as soon as it's done (`manifest_drop`): removed files, put-back items, emptied folders. A target that isn't the installed kind any more is left alone as the user's and taken off too, so it's never removed later. What can't be done (a moved-aside item whose place is taken) stays on the record; uninstall then exits 1 and says to run it again. The `rmdir` of a non-empty displaced folder no longer stops the run. **New test: an uninstall interrupted after its 1st…119th file operation (16 points of 120), then run again, leaves the home as before the install** (both moved-aside items back, config restored). That test found two more leftovers (an empty state folder with a lock after a second run, or after a stop just before the end), now removed. |
| #28 | yes, reproduced (button order X/AI kept after uninstall) | If Platinum is already the global theme and there's no copy, install now copies the settings as they are (`TAKEN=apply`) before anything changes, with a warning that this state, not the one before Platinum, is what uninstall puts back. Tested: the user's `ButtonsOnRight=HIAX` and every config file come back. |
| #29 | yes, reproduced (with `~/.config` a link to profile A, repointed to a copy B after install: uninstall would have written into B) | The record keeps where every path led when it was recorded (`real_path`: folders above it resolved, the path itself not), and the config copy's `ENTRIES` does the same per entry. Both scripts compare before any change and stop if anything leads elsewhere, listing the paths. Tested for a repointed `~/.config` (install and uninstall refuse, profile B untouched, uninstall works after pointing it back) and a repointed `gtk-4.0` link (uninstall refuses before stopping the shell). |
| #30 | yes (read) | Temporary copies are recorded before they're created (`make_temp`, random name, `mkdir` or `noclobber` so an existing name is never taken over) and taken off the record once renamed or removed. Leftovers are removed only from the record. Uninstall's own temporaries (restoring config files) work the same way. Tested: look-alike files `.macos9-theme.abc123` and a folder `.macos9-theme.XYZ789` survive install and uninstall. `backup.*` folders in the theme's own state folder are still cleaned by name. |
| #31 | yes, reproduced | The record keeps the data and config folders it was made with (record format 3). Install and uninstall stop before any change if `XDG_DATA_HOME` or `XDG_CONFIG_HOME` now differ, and say which value to use. Tested both. |
| #32 | yes, reproduced (real `QTest` clicks: track click left of the thumb on a reversed bar moved it right) | On a reversed bar (`upsideDown`), the page and arrow parts are swapped in `subControlRect` (and the pressed arrow follows), so clicks page and step towards the click. Probe: every track and arrow click on normal and reversed, horizontal and vertical bars now goes the right way. Fusion itself still moves away there (Qt's common style doesn't swap). |
| #33 | yes (read) | The live test now records the shell's pid before uninstall and checks that the process is gone afterwards and a new one runs. The user's second panel gets a clock widget with a setting (seconds shown), and the widgets of every panel, in order, with that setting, must come back. |

Correction to the #19 row below: right-to-left horizontal scroll bars aren't
`upsideDown` (Qt mirrors them with `visualRect` instead), and Platinum
doesn't mirror them. They work consistently (clicks match what's drawn)
but run left to right. Added to #26.

**#26 (P3, closed later by the user) widened:** besides menu items, horizontal scroll bars
don't mirror in right-to-left layouts.

### Checks

- `dev/check-style.sh`: 131 of 131 regions pixel exact.
- `dev/check-plasma.sh`: 7 of 7.
- `dev/test-install.sh`: 155 of 155 (61 new: findings 27–31, the
  interrupted uninstall, and an empty-state check).
- `dev/test-install-live.sh`: 14 of 14 (shell pid replaced, widgets and
  their setting back).
- Scroll bar probe (scratch, `QTest` clicks on Platinum and Fusion): results
  in the #32 row.
- Style builds with no warnings.

### Limits

- Not run on the user's desktop or with a real login.
- The systemd path of uninstall's shell stop and start still isn't
  exercised.
- No sanitizer run for the scroll bar change (it only swaps which
  rectangle answers which part).
- A record from an earlier version (format 2) is refused; only test homes
  ever had one.
- The temporary-name window: between recording a name and creating it, a
  file of that exact random name could appear; it would then be taken for
  a leftover on the next run. Not tested.

## 2026-11-21, Codex (GPT-6) — second independent pre-install audit

Reviewed the uncommitted working tree on main over `ece4355`, including
`dev/test-install-live.sh`. Tests ran from a private temporary copy with its
own HOME, runtime and session bus. **Hold the first install.** The ordinary
two-screen round trip now works, but retrying a failed uninstall can erase a
file that belonged to the user before installation.

### New findings

| Finding | Where | Verification and effect |
|---|---|---|
| **#27 P1, fixed (next section up) — retry deletes an already-restored original** | `uninstall.sh:150`, `uninstall.sh:174`, `uninstall.sh:194` | Seeded an original login hook and color scheme. After plain install, changed the installed color target from a file to a directory. The first uninstall restored the original hook but exited 1 during cleanup of a nonempty displaced folder. The second uninstall processed the same manifest, deleted the restored hook, and warned that its moved-aside copy was gone. Neither the hook nor its original copy remained. A retry needs to distinguish completed restores from installed files. |
| **#28 P1, fixed (next section up) — reset proceeds without any backup when Platinum is already selected** | `install.sh:131`, `install.sh:148`, `uninstall.sh:78` | Seeded kdeglobals with `LookAndFeelPackage=platinum.desktop`, kwinrc with a custom left button and no install record. Apply warned and ran the reset. After uninstall there was no backup and kwinrc still held X/AI instead of the original button order. This also exposes an existing custom panel layout to reset. The lost button order was reproduced offscreen. |
| **#29 P1, fixed (next section up) — a changed parent symlink can send restore to a different directory** | `scripts/common.sh:392`, `scripts/common.sh:409`, `uninstall.sh:94`, `uninstall.sh:106` | Traced backup and restore paths. ROOTS records the spelling of the config path. If a linked .config or GTK parent is repointed between installation and removal, the final-entry link check passes for an ordinary file under the new parent. Restore can overwrite or remove that other profile's files. The manifest target check at `scripts/common.sh:248` also checks only the final component. Static finding. An unchanged parent link is a different case. |
| **#30 P1, fixed (next section up) — staging cleanup deletes unrecorded siblings** | `scripts/common.sh:346`, `install.sh:64` | Reviewed the cleanup before the build. Every non-link sibling matching the six-character staging suffix is recursively removed, including on a first install with no record. Matching names alone cannot establish ownership. No destructive probe was needed. |
| **#31 P2, fixed (next section up) — changing XDG_DATA_HOME strands installed assets** | `scripts/common.sh:103`, `uninstall.sh:148`, `uninstall.sh:197` | Installed normally, then supplied a different absolute data home during uninstall with the same state home. The command exited successfully and discarded the manifest. The color scheme remained at its original path. The warning for skipped targets does not preserve the record for a retry. |
| **#32 P2, fixed (next section up) — reversed scrollbars page away from the click** | `style/platinum/platinumstyle.cpp:183`, `style/platinum/platinumstyle.cpp:194`, `style/platinum/platinumstyle.cpp:900` | Sent a real QtTest left-click at x=10 on a 300 px horizontal QScrollBar with inverted appearance, range 0–100, value 50. Its thumb center moved right from 134 to 158 and its value fell to 40. The position calculation reverses the thumb but leaves the page hit regions in their original order. |
| **#33 P3, fixed (next section up) — the live restart assertion checks an unrelated message** | `dev/test-install-live.sh:142` | Read the assertion against the uninstall output. It passes on the config-restore message without comparing shell process IDs. Subsequent assertions establish service availability and restored panel geometry. They do not independently establish process replacement or preservation of panel widgets and their settings. |

### Retests, scope and limits

- **Install and undo.** The clean-home suite passed **94/94**, including collisions, GTK files, backup refresh, repeat apply, failed apply, quoting, version guard, lock contention and 12 interrupted-install cases. The nested live suite passed **10/10**. Before apply the panels were screen 0 bottom 46 and screen 1 left 48. After apply both were on screen 0 (bottom 52, top 20). After undo the two original geometries and the fixture's config/GTK snapshot returned. These runs support the earlier fixes on their covered paths. They do not cover interrupted uninstall (#27). The real systemd branch, physical login, stale ABI after an actual OS upgrade and loss of power while writing the journal remain unverified. The login guard compares resolved library paths, so a same-path binary replacement is outside its detection. The old record format is explicitly refused at `scripts/common.sh:193`.
- **Style and decoration.** A fresh normal build and ASan+UBSan builds of both plugins rendered the widget state sheet and KWin decoration preview without sanitizer diagnostics (leak detection disabled). The widget gallery rendered at 1, 1.25, 1.5 and 2×. Reviewed 64-bit arithmetic, bounded ticks, keyboard-focus and mixed-state drawing, widget property restoration, RTL fallback and the decoration's button factory. The earlier report covers unchanged minimum-size, narrow-title, tiled-edge, private popup, vertical-control and timer behavior. Reviewed active/inactive, long-title and pressed decoration previews. No new physical mixed-DPI, tiled-window, exhaustive malformed-option, assistive-technology or frame-time test was run.
- **Plasma and fidelity.** Fresh comparisons passed **131/131** widget regions and **7/7** Plasma regions. Inspected the state sheet, menu, dock, 1.5× gallery and a 4× checked-box pair. Independently sampled (5,500) in `reference/desktop-first-check.png` as #63639C and (620,282) in `reference/progress-determinate-55.png` as #EEEEEE, matching REFERENCE.md. All 11 SVGs parsed with unique IDs per file. JSON metadata and the four scheme/config inputs parsed. The current selection palette addresses #22. Layout, resizing, edit-mode and dock geometry code are unchanged from the prior audit. The earlier non-default dock and 32 px results still apply. Monitor placement (#21) remains a user decision.
- **Documentation and provenance.** DEVELOPMENT.md now distinguishes the isolation provided by each runner. The current README and the prior status summary overstate rollback in #27–#31. AUDIT-REQUEST.md still quotes the superseded 31-check install suite. Reviewed local history across all 32 reachable commits: no reference path, PNG or font in the filename scan and no Git binary numstat entries. The only commit since the prior blob review changed the audit and changelog. The working-tree generator omits the old raw pointer tables, but committed history still contains them, and `style/platinum/menu.h:19` still ships the sampled check glyph. #25 and the public-name decision remain outstanding. No publication clearance or remote visibility check was performed.

## 2026-11-21, Claude Code (Claude Opus 5.5) — fixes for Codex's findings #4–#25

Verified every finding by reading the code and reproducing the testable
ones, then fixed them. Working tree after `ece4355`; uncommitted at the
time of writing.

### Verification and what was done

| Finding | Verified | Fix |
|---|---|---|
| #4 | yes (read; reproduced in the new test) | Anything in the way of a target that install.sh didn't install is moved to `~/.local/state/macos9-theme/displaced/` and recorded. Uninstall puts it back. Staging names are unique (`mktemp`), never a fixed `.new`. |
| #5 | yes, **reproduced live**: with plasmashell and kded6 running, the switch rewrote `gtk-3.0/{gtk,colors}.css`, `gtk-4.0/colors.css`, `xsettingsd/xsettingsd.conf`, `~/.gtkrc-2.0` | The backup now covers those (plus `gtk-*/settings.ini`, `window_decorations.css`, `assets/`, `kscreenlockerrc`). Note: the user's real `~/.config/gtk-4.0/gtk.css` holds the Vapor libadwaita import, so this would have hit them. dconf is not copied (applying the theme keeps the GTK theme name; a re-login resyncs). |
| #6 | yes (read) | Any linked entry in the backup list (dangling or not) stops install before any change, with a message naming it. |
| #7 | yes, reproduced | Every parent folder is checked before any write. The record is written **before** each change (`madedir`, `displaced`, `file`, `dir` entries). The new test interrupts install after its 1st…40th file operation (12 points) and checks uninstall leaves the home as before. That found one more gap (a half-written staging file uninstall didn't remove), now fixed. |
| #8 | yes (read) | The config copy is taken by a plain install already (`TAKEN=install`), refreshed on every run until the switch, and frozen after it (`TAKEN=apply`). Uninstall restores it after `--apply`, or after a switch in System Settings (Platinum active). If Platinum isn't active it leaves the config alone and keeps the copy as `unused/`. |
| #9 | yes (read) | Uninstall removes only paths that are both recorded and one of the 7 install targets, of the recorded kind, never through a link. It rmdirs only recorded `madedir` folders above a target, and only when empty. The record stores and checks the home it was made for. Relative XDG values are ignored (spec). HOME must be an absolute existing folder; tabs and newlines in paths are refused. |
| #10 | yes (read; reproduced with a seeded leftover) | Fresh `mktemp` staging per backup, leftovers removed. One run at a time (`flock` on `$state/lock`). |
| #11 | yes (read; reproduced with a failing stand-in) | A failing `plasma-apply-lookandfeel` exits 1 before the button order is written. |
| #12 | yes, and worse than reported: plasmashell saves its layout when it quits, so a file restored under a running shell can be overwritten at the next logout | Uninstall stops the shell first (systemd service if active, else `kquitapp6` over the session bus and waits for the pid), restores, then starts it again (also on failure, via a trap). The copy is never deleted: it moves to `~/.local/state/macos9-theme-uninstalled-*/original/`, next to `current/`. **Live test: both panels (one per screen) back after uninstall.** The systemd path is not tested (it would need the real user session). |
| #13 | yes | Every step has a "would …" line in a dry run; no temporary folder or lock in a dry run; cache removal only for the exact names Plasma uses for this style, and only if the record had it. |
| #14 | yes | test-install.sh rewritten: exit statuses checked, the backup is re-read after the second `--apply` and a plain install, 94 checks over 11 scenarios. |
| #15 | yes (expression types) | Scroll bar layout and slider ticks in 64-bit; at most one tick per 3 px. Full `INT_MIN..INT_MAX` ranges place the thumb at 0/90/180 of 270 px; a full-range slider with interval 1 paints instantly. |
| #16 | yes, reproduced (0 px change with real Tab key events on button and tab bar) | Not Mac OS 9: while the keyboard moves the focus, a 1 px #6666CC ring (the text field's focus color) around the focus rect of buttons, check boxes, radio buttons and tabs. Mouse focus shows nothing, as before. Measured with real Tab key events: 366/122/98 px change (button/check box/tab) at 1×, 0 for mouse focus; also at 1.5× and 2×. |
| #17 | yes, reproduced | Partly checked: a 6×2 px bar in the empty box (derived, not captured). Differs from unchecked by 12 px and from checked by 31 px at 1×. |
| #18 | yes, reproduced | polish keeps the widget's earlier translucency, margins, frame and fill in properties; unpolish puts them back. Menu margins (3,4,5,6) are back after switching to Fusion. |
| #19 | yes | Scroll bars honor `upsideDown` (right-to-left horizontal bars; corrected two sections up: Qt doesn't set `upsideDown` for those). Pop-up menus, spin boxes and group boxes in a right-to-left layout use Fusion's mirrored layout and drawing (consistent hit areas). Menu items stay left to right: new finding #26. |
| #20 | yes (read) | Only close, zoom (Maximize) and collapse (Minimize/Shade) boxes are created; other buttons are left out. Rendered in nested KWin with `ButtonsOnLeft=MSX`, `ButtonsOnRight=HFBAIL`: only the three boxes show. |
| #21 | yes, reproduced in the live test (panels on screens 0 and 1 → menu bar and dock both on screen 0) | **Not changed: the user's decision** (decided later the same day: main screen only, PLAN.md decision 10; closed). Mac OS 9 shows the menu bar on the main screen only, which is what this does. The other choice is a menu bar on every screen (like macOS since 10.9). The user's second-screen panel does come back on uninstall. |
| #22 | yes | Plasma's selection text roles are light colors on #333399 (derived; all ≥ 4.5:1, white 10.1:1, inactive and link #CCCCFF 6.6:1). |
| #23 | yes (read) | Not changed: a known limit (docs/FINDINGS.md "20 px panel"). Stays open, P3. |
| #24 | yes | DEVELOPMENT.md says exactly what each tool isolates. AGENTS.md, PLAN.md and README.md stale lines fixed. |
| #25 | yes | The raw crops with mouse-pointer pixels (`TrianglePressedRaw`, `CheckOffPressedRaw`, `RadioOffPressedRaw`, `PopupArrowPressedA/B`) are no longer written to `sprites.h`. The clean sprites are byte-identical. README no longer says "everything is redrawn". Stays open: the measured tables and git history need the user's decision before anything goes public. |

**#26 P3, closed (user: right-to-left isn't supported, PLAN.md decision 11) — menu items don't mirror in right-to-left layouts.**
`style/platinum/platinumstyle.cpp` CE_MenuItem uses fixed left offsets
(check, icon, text) and a right-hand shortcut and submenu arrow. Found while
fixing #19 (read only). Mac OS 9 had no right-to-left menus.

Also found while fixing:
- The decoration only loads if it matches the installed KDecoration, so a
  Plasma upgrade can't crash KWin. The login script compares
  `readlink -f` of `libkdecorations3.so.6` and `libkdecorations3private.so.2`
  with what the plugin was built against. If they differ, it leaves the
  decoration's folder off `QT_PLUGIN_PATH` and KWin falls back to Breeze.
- The plugins now live in their own folder, `~/.local/lib/macos9-theme/`,
  not the shared `~/.local/lib/qt6/plugins`.
- The login script quotes its paths for `sh`. It's tested with a home whose
  path has spaces, quotes and `$`.

### Checks

- `dev/check-style.sh`: 131 of 131 regions pixel exact.
- `dev/check-plasma.sh`: 7 of 7.
- `dev/test-install.sh`: 94 of 94.
- `dev/test-install-live.sh` (new; nested KWin with two virtual screens,
  plasmashell, kded6): 10 of 10.
- Style regression program (scratch, not in the repo), checking #15–#19 at
  1×, 1.5× and 2×: results in the table above.
- ASan+UBSan builds of the style, run with `styleshot` and that program: no
  diagnostics (leak detection off).
- Style and decoration build with no warnings. The decoration render was
  checked with extra buttons configured.

### Limits

- The user hasn't seen any of this on screen.
- The systemd path of uninstall's shell stop and start isn't exercised.
- No real login: the login script was sourced in bash and sh only.
- dconf (GSettings) isn't backed up.
- The focus ring and the mixed check box are derived, not measured.
- #16's ring was checked offscreen only, not on the user's displays.

## 2026-11-21, Codex (GPT-6) — independent review before first install

Reviewed all seven sections of `docs/AUDIT-REQUEST.md` at `591e96d` on
`main`. **Hold both the plain install and `--apply`.** The clean-home tests
pass. An existing color scheme was lost even on a plain install. A running
Plasma session also exposed settings that uninstall leaves behind.

### 1. Install, apply and undo

| Finding | Where | Consequence and verification |
|---|---|---|
| **#4 P1, fixed** — existing install targets are lost | `install.sh:67`, `install.sh:87`, `install.sh:92`, `scripts/common.sh:153`, `uninstall.sh:64` | Seeded a custom `Platinum.colors` and an extra file inside an existing `desktoptheme/platinum`. Plain install replaced both. After uninstall neither original existed. The first install assumes ownership of all seven destinations, including whole directories. It also removes the fixed directory staging name before copying. |
| **#5 P1, fixed** — applying the theme changes GTK settings outside the backup | `scripts/common.sh:32`, `install.sh:132`, `uninstall.sh:47` | Hashed the config and data trees before apply, after apply and after uninstall with real plasmashell and kded6 on a private bus. Existing GTK 3 `colors.css`, `gtk.css`, `settings.ini` and `xsettingsd/xsettingsd.conf` still had different hashes after undo. GTK 3 decoration assets and GTK 4 CSS files were also added. Neither the backup nor the dated archive covers these paths. The seeded Plasma panel file itself was restored byte for byte. |
| **#6 P1, fixed** — a linked config entry can back up its own changes | `install.sh:119`, `uninstall.sh:50` | Tested an absolute `kdedefaults` symlink. `cp -a` preserved the link, so the backup and live path resolved to the same directory. After apply **and** uninstall its original `ColorScheme=MyOriginalScheme` was `Platinum`. Relative links can resolve differently inside the backup, and `-e` classifies dangling links as absent. Separately, linking the entire `.config` parent worked when its entries were regular files/directories. |
| **#7 P1, fixed** — a partial first install has no usable removal record | `install.sh:67`, `install.sh:107`, `scripts/common.sh:155` | Made the color-schemes parent an ordinary file in a throwaway home. Install exited 1 after placing both plugins and the login script. No manifest existed. Uninstall exited 0 and the style plugin remained. A Ctrl+C between those writes and manifest save has the same ordering. Directory replacement also has a gap between removal and rename. Both builds finish in a temporary directory before the first install write, so a build failure alone avoids this window. |
| **#8 P1, fixed** — the suggested System Settings switch bypasses the only snapshot | `install.sh:109`, `install.sh:153`, `uninstall.sh:36` | Plain install followed by plain uninstall produced no config snapshot. Traced the printed instruction to select the global theme manually. That route can replace panels before any snapshot exists. A later first `--apply` would save the already-switched desktop. Uninstall then has no copy of the original layout to restore. |
| **#9 P1, fixed** — recursive removal has no destination or ownership checks | `scripts/common.sh:8`, `scripts/common.sh:121`, `uninstall.sh:47`, `uninstall.sh:64` | Traced the manifest loader to deletion. Both file and directory entries use recursive removal with no check against the seven expected paths, their recorded types, or the home that created the record. A previously installed file replaced by a directory would be deleted with its contents. Config restore also uses today's XDG config root with yesterday's snapshot. Relative XDG roots are accepted. Empty XDG values fall back to HOME, but an empty HOME passes the root-user check for a non-root caller. Reviewed statically. |
| **#10 P1, fixed** — an interrupted backup can contaminate the next snapshot | `install.sh:116`, `install.sh:120`, `install.sh:125` | Traced a retry after a partial copy of an existing `kdedefaults/`. The same `backup.new` is reused. Copying the directory again into that existing destination nests it one level deeper and leaves stale entries in the outer copy. Only the ABSENT list is truncated. Concurrent invocations also share the staging names with no lock. The final rename only protects an uninterrupted, single-writer copy. |
| **#11 P2, fixed** — theme application can fail with a successful exit | `install.sh:132`, `install.sh:139`, `install.sh:155` | A stand-in theme applier returned 1 on a private bus. Install warned, wrote `ButtonsOnRight=AI`, printed “Done” and exited 0. Uninstall recovered the seeded kwinrc in this case. A caller cannot distinguish this partial switch by its exit status. |
| **#12 P2, fixed** — the original snapshot is discarded before panel recovery is confirmed | `uninstall.sh:51`, `uninstall.sh:55`, `uninstall.sh:82` | The two-output sandbox had the original panel file back on disk while the running shell still reported the Platinum panels. The restart happens after both backup and manifest removal. A failed restart leaves no retryable original snapshot, and a dirty shell could write during shutdown. The dated archive contains the outgoing setup. A real user-systemd stop/start and a shutdown overwrite were not demonstrated. |
| **#13 P3, fixed** — the dry run omits backup and cleanup steps | `scripts/common.sh:39`, `install.sh:114`, `uninstall.sh:39`, `uninstall.sh:69` | Read the dry-run logs. They showed the theme reset and restoration commands but suppressed the “would copy/keep” lines via `say`. Manifest writes/removal and empty-parent cleanup were also absent from the preview. Install briefly creates and removes a temporary directory even in dry mode. The stock before/after checks found no persistent file-content changes from dry install. |
| **#14 P2, fixed** — a repeat-apply regression can pass the installer suite | `dev/test-install.sh:95`, `dev/test-install.sh:102` | Both apply exit statuses are discarded. The repeat assertion compares a copy made **before** the second apply with the seed. It never rereads the backup for that assertion. Final uninstall gives some indirect coverage. Independently compared the entire backup after both successful applies in a home with a pre-existing defaults tree. The bytes matched on this revision. |

Other packaging checks and limits

- Plain install twice, uninstall without applying, uninstall again, then reinstall
  and apply twice all ran in a home with spaces. Existing nested defaults and
  markers for `kscreenlockerrc`, `kxkbrc` and `Trolltech.conf` survived the
  offscreen round trip. In the running session the dconf file hash also matched.
  These fixtures do not establish a complete list of writes for other modules.
- Inspected the other cleanup paths. The build trap uses the result of
  `mktemp -d`. Cache globs at `scripts/common.sh:111` match other names starting
  with “platinum” and run on uninstall even without a manifest. The untracked
  parent-folder cleanup at `uninstall.sh:73` can remove pre-existing empty
  folders. Conversely, some empty data directories created by install survive.
- At `install.sh:82` the login hook preserves existing search paths and the
  stock test verified duplicate suppression and a successful style load. It
  prepends a shared per-user Qt plugin directory to inheriting processes.
  An empty directory contributes no plugin. Shell quoting handles ordinary
  spaces, but the installer embeds the literal path as shell source without
  escaping shell metacharacters. Existing processes do not inherit a later
  login hook. No package upgrade or real login was exercised. Both plugins
  are rebuilt by rerunning install. The decoration also depends on the
  installed KDecoration ABI. [Qt plugin search and compatibility rules](https://doc.qt.io/qt-6/deployment-plugins.html)
- No actual Ctrl+C, concurrent install, disk-full restore or real systemd
  restart was performed. All systemctl checks during installer runs used a
  stand-in. The stock fixture has no running shell. Its regular-file hash
  snapshot also omits empty directories, symlinks, permissions and ownership.

### 2. Application style

| Finding | Where | Consequence and verification |
|---|---|---|
| **#15 P2, fixed** — scroll and slider arithmetic exceeds the supported int range | `style/platinum/platinumstyle.cpp:165`, `style/platinum/platinumstyle.cpp:953` | Range, position offset and range plus page step are evaluated as signed int before the 64-bit scrollbar calculation. Valid int endpoints can overflow or yield the wrong thumb geometry. The tick-spacing limits also add/subtract an interval as int, and the paint loop scales with the number of values even when many ticks map to one pixel. Verified by reviewing expression types and loop bounds. The ordinary render sanitizer pass below does not cover these extremes. |
| **#16 P2, fixed** — keyboard focus is invisible on common controls | `style/platinum/platinumstyle.cpp:1443`, `style/platinum/platinumstyle.cpp:1396` | In an active offscreen widget window, moved Tab focus from another field to a normal push button, check box and tab bar, verified `hasFocus()`, then compared each widget grab. Each changed **0 pixels**, at 1, 1.25, 1.5 and 2×. The line edit changed 1,734 pixels at 1×. This prevents a keyboard user from identifying the current target even when the measured decoration is accurate. |
| **#17 P2, fixed** — partially checked looks unchecked | `style/platinum/platinumstyle.cpp:1557` | A real tristate QCheckBox gave identical grabs for Unchecked and PartiallyChecked at all four scales. The painter tests only `State_On`. A settings dialog can therefore misrepresent a mixed selection. |
| **#18 P2, fixed** — switching styles loses widget-owned appearance settings | `style/platinum/platinumstyle.cpp:1648`, `style/platinum/platinumstyle.cpp:1686` | Set QMenu margins to (3,4,5,6), polished with Platinum and switched to Fusion. The resulting margins were (0,0,0,0). The tooltip and combo container also acquire translucent backgrounds, and the popup view loses its frame and autofill without symmetric restoration. Filters are removed and the named progress timer is deleted. |
| **#19 P2, fixed in part (rest is #26)** — control geometry does not mirror in RTL | `style/platinum/platinumstyle.cpp:831`, `style/platinum/platinumstyle.cpp:168` | A 120×20 non-editable combo returned the same right-hand arrow rectangle (98,0,22,20) in both directions. The custom spin, group and menu geometry also uses fixed left/right offsets. The scrollbar calculation ignores `upsideDown`, so its thumb geometry also ignores reversed direction. |

- Normal style build completed without compiler warnings. ASan+UBSan
  `styleshot` selected Platinum and rendered the state sheet without
  diagnostics (leak detection disabled). Reviewed option casts, null widget
  paths, generated table dimensions and nine-slice minimum-size guards.
  Small nine-slices skip drawing and fixed sprites can paint beyond a tiny
  requested rectangle without caller clipping. No exhaustive size or
  unexpected-option test was performed.
- At 1× the button's top and bottom black rules were one device row each.
  They measured 1/2 rows at 1.25×, 2/1 at 1.5× and 2/2 at 2×. The sampled
  column remained filled without gaps. This is offscreen raster behavior.
  North/document-mode panes intercept paint and return true, which can
  suppress a subclass's own painting. Combo popup handling depends on Qt's
  private class name. Neither hook has been tested across Qt versions.
- South/east/west tab shapes and vertical progress fall through to Fusion.
  Vertical sliders transpose the measured horizontal shape. Disabled and
  inactive cases in the fixture passed. A balloon uses a bounded number of
  fills per row. Wider busy bars do 14 pixel writes per interior column and
  every polished progress bar starts a 100 ms timer, including hidden and
  determinate bars. Menu sizing can rescan all actions per item. No frame-time
  profile or assistive-technology session was run.

### 3. Window decoration

**#20 P2, fixed — custom title-bar actions look like Close.**
At `decoration/platinum.cpp:482` the factory accepts Menu, OnAllDesktops,
KeepAbove and other actions. At `decoration/platinum.cpp:496` only zoom and
collapse receive distinct glyphs. All other actions get the plain close-box
drawing. Reviewed the switch and inspected the KWin preview's default layout,
which showed multiple plain boxes. The installer's X/AI arrangement avoids
these extra actions.

The warning-enabled build and the ASan+UBSan KDecoration preview produced
active, inactive, long-title and pressed frames. A maximized window in virtual
KWin had a 22-row title and no side frame. The code sets a fixed 6-pixel
normal frame and checks horizontal/vertical maximization independently. It
does not consult the selected border size or individual tiled edges. Narrow
titles drop the text, then the icon. The 100/92/85/78 font-stretch sequence at
`decoration/platinum.cpp:415` has no measured thresholds in the reference
table. With asymmetrical button groups the room calculation uses the gap
between groups, while the content is centered on the whole window. Extreme
narrow widths, tiling and fractional decoration damage were reviewed only.
The Wayland collapse button is Minimize as documented. X11 shading and a
post-upgrade load were not tested.

### 4. Plasma

| Finding | Where | Consequence and verification |
|---|---|---|
| **#21 P2, closed (user's decision: main screen only, PLAN.md decision 10)** — the second monitor loses its panel | `plasma/layout.js:16`, `plasma/layout.js:53` | Seeded a bottom panel on virtual output 0 and a left panel on output 1. Queried the running shell before and after the actual installer's `--resetLayout`. Both new panels reported screen 0, top and bottom. Output 1 had no panel. The layout also changes wallpaper on every desktop at line 65. This affects the user's two-screen setup. |
| **#22 P2, fixed** — selected secondary text can have zero contrast | `plasma/make-plasma.py:413`, `plasma/platinum/colors:105` | The generated Selection group sets both `ForegroundInactive` and `BackgroundNormal` to RGB (51,51,153), a 1:1 contrast ratio. A consumer using that pair will hide the text. Normal selected text is white and readable in the rendered File menu. No particular applet using the inactive role was identified. |
| **#23 P3, on hold (user, PLAN.md decision 12)** — resizing the top panel breaks the corner treatment | `plasma/make-plasma.py:216`, `plasma/plasmoids/platinum.menubarpiece/contents/ui/main.qml:23` | In the 20 px render the top-left pixel is black as in `reference/desktop-first-check.png` (REFERENCE “Menu bar”). At 32 px it was white and the bar gained a blended #F4F4F4 second row at x=300. The applet's rows remain fixed at 0–19. The 1.5× virtual output showed uneven device-pixel steps in the corner. |

- Inspected desktop, open menu, launcher, edit mode, auto-hide and vertical
  dock renders. Edit mode opened with its controls visible. The left dock
  hid when requested and reappeared when set always visible. It uses the
  unprefixed panel art there. Only the south edge has pop-up-tab artwork.
  With 24 separately registered test windows and three pins on a 1,000 px
  output the dock used the full width and compressed its task buttons.
  Input on every task and reveal timing were not checked. Real dual-4K
  output, moving a window between mixed-DPI screens and GPU-specific
  artifacts remain unverified.
- Regenerating Plasma assets in the temporary tree produced the checked-in
  files. The packaged layout matched the source after its generated comment.
  All 11 SVGs parsed with xmllint and had unique element IDs within each
  document. Inspected center/edge families, directional and mask IDs. Some
  pieces intentionally provide only a center and the border they paint.
  The 5 JSON and 4 scheme/config files parsed.

### 5. Fidelity

The requested suites independently returned **131/131 style regions exact,
7/7 Plasma regions exact and 31/31 install assertions passed**. For the
seven Plasma checks the differences were 0/20, 0/160, 0/160, 0/120, 0/20,
0/57 and 0/57 pixels. These are selected regions at 1×.

Re-measured the desktop base at (5,500) as #63639C, and x=700, y=0–19 as
one white row, 17 #DDDDDD rows, #999999, then black in
`reference/desktop-first-check.png`. The empty trough in
`reference/progress-copy-window.png` at x=650, y=276–289 matched all 14
documented rows including eight #BBBBBB rows. The filled-bar highlight in
`reference/progress-determinate-55.png` at (620,282) was #EEEEEE. The
empty-trough column and the bar's left corner independently diffed 0/14 and
0/160 against the fresh renders. Inspected 4× views of the checked box,
corner and trough alongside the state sheet. Text substitution and derived
states remain outside those matches.

### 6. Documentation and process

**#24 P2, fixed — the general sandbox instructions promise more isolation
than the launcher provides.** `docs/DEVELOPMENT.md:4` describes the development commands collectively
as isolated. `dev/run.sh:107` exports config/data/cache/state directories
and disconnects the session bus, but inherits HOME and XDG_RUNTIME_DIR.
`dev/plasma-test.sh:63` starts a private bus with the inherited runtime.
Programs using HOME directly or contacting user systemd can therefore reach
outside the advertised sandbox. The install fixture does isolate both in its
outer launcher at `dev/test-install.sh:31`. Its inner-mode flag at line 20
assumes the caller has already done that setup. Verified by reading the exec
environments. All runs for this audit also set an outer throwaway HOME and
runtime.

The changelog accurately labels its original packaging run as running without plasmashell.
Its “puts every config file back” claim describes the seed in that fixture.
README's broader undo promise at line 35 fails in #4–#8. AGENTS.md:288 still
calls the style engine undecided although PLAN.md:53 records the decision.
PLAN.md:144 and :151 still ask about the known VM and Wayland shading.
The top of DEVELOPMENT.md describes decoration tools as forthcoming even
though `dev/build.sh` builds them. FINDINGS.md correctly calls out the
20 px panel assumption, the limited global-theme button-order support, and
the need to isolate user systemd.

### 7. Provenance and publication

**#25 P1, open for publication, deferred until the user goes public (PLAN.md decision 12) — the generated source includes sampled
glyph and pointer pixels.** `tools/gen-style-data.sh:182` and :209 emit the
9×8 normal menu check and its highlighted RGB version from the captures.
The clean and raw inputs also coexist in `style/platinum/sprites.h:120`
and :369. The generator appends the corrected shapes at
`tools/gen-style-data.sh:150`, retaining crops explicitly identified as
containing pointer fragments. Checked every retained RGB value against the private reference. All 63
nontransparent values in TrianglePressedRaw and all 434 in PopupArrowPressedA
matched their source crops. The source
also contains sampled slider thumbs, spin arrows, disclosure triangles,
panel corners and button slices. README.md:44 says everything is redrawn.
That description and the project's own no-Apple-material rule need a
provenance review before publication, including already-reachable history.

Inspected local `git log --all --stat`, paths and all **271 distinct blobs
across 31 reachable commits**. No tracked reference capture, standalone
font, binary blob containing NUL, or base64 data URI was found. The
text-encoded tables above survive a binary scan. The reference checkout
was accessed locally and read-only. No remote visibility or unreachable
Git objects were audited. The installable IDs use Platinum/platinum. The
public name remains open under PLAN decision 4. The association with Apple's
appearance warrants a naming review before release. No trademark status or
license clearance for that name was established. [Apple's guidelines for third parties](https://www.apple.com/legal/intellectual-property/guidelinesfor3rdparties.html)

## 2026-11-21, Claude Code (Claude Opus 5.5) — install and uninstall scripts

Audited: `install.sh`, `uninstall.sh`, `scripts/common.sh` in a throwaway
home (`dev/test-install.sh`); working tree after 160b3b6. Not run on the
user's desktop.

Findings: none open. Found and fixed during development: the global theme
skipped the widget style before a re-login (now gets `QT_PLUGIN_PATH`);
install reported a switch even when `plasma-apply-lookandfeel` failed;
uninstall left empty `plasma-workspace/env` folders.

### Checks

`dev/test-install.sh`: 31 of 31: dry runs change nothing; install puts the
7 recorded parts in place and leaves the config files alone; the login
script adds the plugin folder once; the installed style plugin loads;
`--apply` copies the config files (noting absent ones), applies the global
theme (widget style via `kdedefaults`), sets the button order; a second
`--apply` keeps the first copies; uninstall puts every config file back
byte for byte, removes `kdedefaults` (absent before), every installed file
and the record, keeps the replaced files, and only asked systemd whether
Plasma was running.

### Limits

Throwaway home without a running Plasma: the panel layout switch
(`--resetLayout` talks to plasmashell) and the shell restart on uninstall
weren't exercised; a real session is the user's call. Restoring whole
files also undoes settings the user changed while the theme was on (they
are kept in `~/.local/state/macos9-theme-uninstalled-*`).

## 2026-11-21, Claude Code (Claude Opus 5.5) — the dock

Audited: the dock (PLAN.md decision 9): `south-` panel background,
`widgets/tasks.svg`, the dock in `plasma/layout.js`; headless
(`dev/plasma-test.sh`), working tree after 2b3465b.

Findings: none. Fixed during development: one missing white pixel inside
the tab's top-left corner; task frames spanned the dock's full thickness
(now inset inside the frame).

### Checks

`dev/check-plasma.sh`: 7 of 7 exact; new: the dock's top-left and
top-right corners against `finder-popup-tab.png` (57 tab pixels each,
desktop pixels around the tab left out). Looked at (4x): pinned apps as
bare icons, a running app in the raised bevel, the active one in the
selected bevel, both 40 px tall like the Monitors buttons.

### Limits

Headless only; not seen by the user. The bevels are wider than the
Monitors ones (icontasks sizes items by the dock's thickness), the icons
are the icon theme's, attention / progress looks are derived, and the
dock's design itself is ours (Mac OS 9 had no dock).

## 2026-11-21, Claude Code (Claude Opus 5.5) — menu bar ends, divider, look-and-feel package

Audited: `plasma/plasmoids/platinum.menubarpiece`, `plasma/look-and-feel/
platinum.desktop` and the updated layout, headless (`dev/plasma-test.sh`,
also with `M9_APPLY=lnf`); working tree after ca530b0.

Findings: none new. Found: a global theme can't set the title bar button
order (docs/FINDINGS.md), so it moved to the install script's to-do.

### Checks

`dev/check-plasma.sh`: 5 of 5 exact (bar column 0/20, left end 0/160,
right end 0/160, divider 0/120, open title 0/20). Applying the package in
the sandbox set widget style Platinum, color scheme Platinum, Plasma style
platinum, decoration platinum (icons and cursors stay Breeze), and the
layout; the desktop came up Platinum except the button order. JSON and
kcfg files parse; SVGs valid. `dev/check-style.sh` still 131 of 131.

### Limits

Headless only; not seen by the user. The spacing between the clock, the
divider and the Window List follows the applets' own padding (not
measured against Mac OS 9's 7 / 6 px yet). The Apple menu stand-in still
has a placeholder icon. Install / uninstall scripts don't exist yet.

## 2026-11-21, Claude Code (Claude Opus 5.5) — Plasma style and menu bar, first check

Audited: `plasma/platinum/` (generated by `plasma/make-plasma.py`) and
`plasma/layout.js` in a headless nested plasmashell (`dev/plasma-test.sh`,
1440x900), with the decoration and style; working tree before commit.

Findings: none new. Found and fixed during development: Plasma gives panel
applets the panel's full height (the panel's margin hints didn't keep the
open title off the bar's black line), so the open title draws that row
itself; title padding 6 px gives Mac OS 9's 7 / 8 px ink padding.

### Checks

`dev/check-plasma.sh`: the empty bar's column (x=700) and an open global
menu title's column match `desktop-first-check.png` and `menu-file-open.png`
exactly (0 of 20 each). Looked at: the demo's menus move into the global
menu (with `kded6` running), "View" opens under its Lavender title with
the app's Platinum QMenu; the launcher (Kicker) opens in the menu frame
with a focused search field; the clock, tray and Window List (the
Application menu's place) sit at the right; the desktop color matches the
capture's. All SVGs pass `xmllint`, `metadata.json` parses.

### Limits

Headless only; not seen by the user. Not done or not matched: the rounded
screen corners (Plasma drops a top panel's side and top borders), the
divider before the Application menu, the Apple menu icon (a neutral icon
is still to pick), menus open 1 px below the bar's black line (Mac OS 9
overlaps it) and 1 px right of the title, the panel must stay 20 px thick
(its center piece holds the white top row), hover highlights titles
(Plasma's global menu would draw hovered titles in white otherwise).
Plasma tooltips, buttons and fields in popups are generated from measured
data but not compared; the open-applet look (#CCCCFF) is derived.

## 2026-11-21, Claude Code (Claude Opus 5.5) — real-app pass (headless) and tooltips, finding 3

Audited: the whole theme (decoration + style + colors) in Dolphin, Kate
and System Settings (`kcm_mouse`, `kcm_style`) via `dev/app-test.sh`
(headless nested KWin, 1440x900), plus the QML and Kirigami galleries;
style tooltips added in the same session. Working tree after 36673ab.

### Findings

3. **P3, open (plan in PLAN.md, 2026-11-21): Qt Quick menus, tooltips and switches aren't Platinum.**
   qqc2-desktop-style draws them itself (rounded panels with shadows,
   Breeze-like switch) instead of through the QStyle
   (`dev/shots/platinum-quick.png`). Reference: menus `menu-view-checked.png`,
   balloons `help-balloon.png`. Mac OS 9 has no switch; a check box would be
   the closest. Needs a different hook (a Qt Quick Controls style of our
   own, or palette-only tweaks); not done yet.

Found and fixed during the pass (sandbox, not the theme): `dev/run.sh`
wrote `widgetStyle=Union` regardless of `QSTYLE`, so Qt Quick apps fell
back to `org.kde.union`; now `QSTYLE` is written (docs/FINDINGS.md).

### Checks

Dolphin and Kate: frames, toolbars and bevel buttons, menus and menu bar,
document tabs, buttons, scroll bars all Platinum; nothing left in Fusion
that showed. System Settings: with `org.kde.desktop` its controls (search
field with focus ring, buttons, check boxes, radios, sliders, spin boxes,
pop-ups, tool buttons, scroll bars) are Platinum; the style page lists
"Platinum" with a working preview. Tooltip balloon: `dev/check-style.sh`
compares its outline by pixel class with `help-balloon.png` (10 px band,
tail corner left out): 0 of 4880 differ; 131 of 131 regions in total. A
real `QToolTip` renders with see-through corners. ASan + UBSan: styleshot,
the tooltip test and the Kirigami gallery, no reports.

### Limits

Headless and offscreen only; not seen by the user. One window size, empty
data (no mouse found, no recent files). The balloon's top-right corner is
derived; tooltips have no tail.

## 2026-11-21, Claude Code (Claude Opus 5.5) — style batch 7 fidelity check (tool buttons)

Audited: `style/platinum/` tool buttons, toolbars, working tree before
commit. Reference: `controls-monitors.png`, `help-viewer.png` (regions in
`dev/check-style.sh`).

Findings: none.

### Checks

`dev/check-style.sh`: 130 of 130 regions pixel exact. New (12): the large
bevel button normal and selected, the small toolbar bevel (3 px bands on
all four sides, icons excluded). A real `QMainWindow` toolbar (offscreen,
looked at 2x): normal, disabled and checked actions, a separator, a menu
button, text beside icon; a standalone "…" tool button and a checked
large one. ASan + UBSan: no reports, identical render.

### Limits

Offscreen only; not seen by the user yet. Derived: the small bevel's
pressed / checked look (colors mapped like the large bevel's), the menu
triangle on tool buttons with a menu, the toolbar separator (etched pair),
no toolbar background or handle. Which bevel goes where is a judgment:
auto-raise (toolbar) buttons get the small one, others the large one;
Mac OS 9 has no hover-only buttons, so both are always drawn. The size
grip is still Fusion.

## 2026-11-21, Claude Code (Claude Opus 5.5) — style batch 6 fidelity check (groups, lists)

Audited: `style/platinum/` group boxes, separators, list headers,
disclosure triangles and scroll-area frames, working tree before commit.
Reference: `controls-general-controls.png`, `disclosure-triangles.png`,
`appearance-3-fonts-clean.png` (regions in `dev/check-style.sh`).

Findings: none. Found during development: Qt applies `PM_HeaderMargin` on
all four sides and `CE_Header` asks the base style for the label rect, so
the 8 px label inset is drawn by our own `CE_Header`.

### Checks

`dev/check-style.sh`: 118 of 118 regions pixel exact. New (15): the
"Desktop" group box (left 12 columns, top lines right of the title, right
8 columns, bottom 2 rows), both header sections (3 px bands on all sides),
closed and open triangles (whole 17x17), the separator line. Real widgets
(offscreen, looked at 2x): titled, checkable and flat group boxes, a
sorted `QTreeWidget` with header and triangles, an HLine, a text area.
ASan + UBSan: no reports, identical render.

### Limits

Offscreen only; not seen by the user yet. Derived, not captured: the
list / text area frame (the text field's sunken edge and black line, no
focus ring), flat group boxes (top line pair only), pressed header
sections (unchanged), the pressed triangle (sprite generated but Qt gives
branch indicators no pressed state). Titles use the substitute font, so
the title gap's width differs from the capture.

## 2026-11-21, Claude Code (Claude Opus 5.5) — style batch 5 fidelity check (text fields)

Audited: `style/platinum/` text fields (`QLineEdit`), focus ring and spin
boxes, working tree before commit. Reference:
`appearance-3-fonts-clean.png` (regions in `dev/check-style.sh`).

Findings: none.

### Checks

`dev/check-style.sh`: 103 of 103 regions pixel exact. New (10): the Fonts
tab's two size spin boxes, unfocused and focused: the field's outer 5 rows
and columns on all four sides (margin or ring, edge, black line, 2 white)
and the little arrows with the 2 px gap. Real widgets (offscreen): a
framed `QLineEdit` and a `QSpinBox` are both 26 px tall, text and selection
start 3 px inside the black line; focused, read-only (no ring), disabled
fields looked at (2x). ASan + UBSan: no reports, identical render.

### Limits

Offscreen only; not seen by the user yet. Not captured: pressed arrow
halves (drawn like a pressed push button), disabled fields and arrows
(frame unchanged, gray text; arrows washed out), a focus ring in an
inactive window (hidden). Editable combo boxes, multi-line text areas and
list/text frames are still Fusion.

## 2026-11-21, Claude Code (Claude Opus 5.5) — style batch 4 fidelity check (menus)

Audited: `style/platinum/` menus, pop-up menu lists and the menu bar,
working tree before commit. Reference: `menu-view-checked.png`,
`popup-open.png`, `menu-file-open.png` (regions in `dev/check-style.sh`).

Findings: none new. Finding 2 fixed: checked items now show the Mac OS 9
check mark 4 px in, left of the icon (icon 19 px in, as in the Apple
menu), no frame around the icon. Found during development: the capture's
View menu is 180 px wide (not 181); Qt's combo popup delegate covers any
frame behind the list (docs/FINDINGS.md); the check mark on the highlight
differed by up to 2 levels when blended from the black-on-gray mask, so it
is its own measured sprite.

### Checks

`dev/check-style.sh`: 93 of 93 regions pixel exact. New (15): the View
menu rendered by a real `QMenu` (left 20 columns over the whole height,
right 14 columns minus the capture's pointer, the shadow's corners), the
open pop-up list rendered by a real `QComboBox` (left 18 and right 5
columns, minus the pointer), the menu bar's empty stretch and the open
"File" title outside its label. Labels aren't compared (no Charcoal), so
menu widths differ. ASan + UBSan: styleshot and a menu/menu bar/pop-up
test, no reports, identical render. A menu with icons, check marks, a
shortcut and a submenu was looked at (2x), not diffed: no Mac capture has
a checked item with an icon (layout follows the Apple menu's icon offset).

### Limits

The user tried it live (`dev/live-test.sh`: demo menu bar and context
menu, pop-up lists, Dolphin, Kate) on 2026-11-21: "everything looks good
so far", no findings. Not captured: a highlighted last
item (bottom row derived), disabled check marks (`#777777` from the mask),
radio-style menu items (same check mark), tear-off and scroll arrows
(Fusion). A menu opened from a menu bar sits below the bar's black line;
Mac OS 9 overlaps it by 1 px (not checked in Qt). Menu titles use the
substitute font.

## 2026-11-21, Claude Code (Claude Opus 5.5) — first live test (user), findings 1-2

Audited: the user ran `dev/live-test.sh` (nested KWin window on their
desktop, Platinum decoration + style + colors) with Dolphin, Kate and the
demo, at commit c2e581f plus the uncommitted test scripts.

### Findings

1. **P2, fixed (853468b, 2026-11-21): tabs without a pane in document
   mode.** Dolphin's settings
   (`reference/testing/dolphin-settings-tab-lines-seam.png`) use a document-mode
   `QTabWidget`, for which Qt draws no pane: the tabs' pane rows (black,
   `#CCCCCC`, white) and the current tab's `#EEEEEE` opening ended loose
   over the `#DDDDDD` window, a white seam under the tabs. Reference:
   Mac OS 9 tabs always sit on a pane (`appearance-1-themes.png`, REFERENCE
   "Tab pane"). Fix: the style draws the Platinum pane for document-mode
   tab widgets too (event filter on their paint event) and puts the pane
   rect under the tab bar's last 3 rows in both modes. Verified: a
   document-mode tab widget now renders pixel-identical to a normal one
   (offscreen). Also found there: tabs with icons fell back to Fusion's
   label (no white label when pressed, text 3 px low and clipped once the
   padding was right); they now use the Platinum label area and colors
   with Qt's icon + text layout, and `PM_TabBarTabVSpace` is 0.
2. **P3, fixed (menu batch, 2026-11-21): checked menu items with an icon.** Dolphin's
   view-mode menu
   (`reference/testing/dolphin-menu-icon-selected-close-to-border.png`): the
   checked first item gets Fusion's sunken frame around its icon, touching
   the menu's top border. Reference: `menu-view-checked.png` (Mac OS 9 marks
   checked items with a check mark, no icon frame). Menus are still Fusion;
   fix with the menu batch (item metrics, check marks, `#333399` highlight).

### Checks

`dev/check-style.sh`: 78 of 78 regions pixel exact after the fix.
Document-mode vs normal tab widget render: identical. Icon tabs in
document mode, pressed: label centered like plain tabs, white on the
pressed tab (looked at 2x, not diffed: no capture of icon tabs).

### Limits

The fix itself was checked offscreen only; the user hasn't rerun the live
test since. Standalone document-mode tab bars (Dolphin's and Kate's own
document tabs, no `QTabWidget`) still draw the pane rows under the tabs
with no pane below: Mac OS 9 had no document tabs, so that look is still
undecided. Tab scroll buttons are Fusion's.

## 2026-11-20, Claude Code (Claude Opus 5.5) — style batch 3 fidelity check (tabs)

Audited: `style/platinum/` tabs and tab pane, working tree before commit.
Reference: `appearance-1-themes.png`, `appearance-6-options.png`,
`tab-pressed.png` (regions in `dev/check-style.sh`).

Findings: none open. Found during development: above the pane, the
captures' two outermost columns belong to the window (frame black line,
then its content area's white / `#AAAAAA` edge), not to the tabs; the check
leaves them out. The window content edge itself is a note for the
decoration / window background, not a tab issue.

### Checks

`dev/check-style.sh`: 78 of 78 regions pixel exact. New (31): for each of
the three tab rows, the 6 rows above the labels and the 10 rows from below
the labels into the pane (pressed row: split around the pointer), and the
label-free columns at both ends and between all six tabs; the pane's left,
right and bottom bands (whole 466×280 pane). Live `QTabWidget` offscreen:
geometry as measured, selection on release. ASan + UBSan build: no reports
from styleshot or the tab test, render identical to the normal build.

### Limits

Offscreen only; not seen by the user on screen. Label pixels not compared
(Charcoal substitute). Vertical / south tabs, pressed-current and disabled
tabs not captured or themed.

## 2026-11-20, Claude Code (Claude Opus 5.5) — style batch 2 fidelity check

Audited: `style/platinum/` pop-up menus, sliders and progress bars, working
tree before commit. Reference: captures named in `dev/check-style.sh`.

Findings: none open. Fixed during development: the pop-up body's own right
corners showed through the arrow box's transparent corners (the body now
stops where the box starts); both open-menu captures have the pointer over
the pressed arrow box, in different columns, so the pressed box is merged
from the two (columns 0-1 from popup-open-no-hover, the rest from
popup-open) and each part is checked against the capture where it's clean.

### Checks

`dev/check-style.sh`: 47 of 47 regions pixel exact. New: pop-up normal and
disabled (top/bottom 3 rows, left 6 columns, arrow box), pressed arrow box
(two clean parts), slider with ticks (whole 91×23 slider), pressed thumb,
disabled slider (140×16), progress bar at 55 % and empty (188×14 each),
barber pole stripes (60×10, phase pinned with `PLATINUM_BARBER_PHASE=4`).
The gallery renders its real combo boxes, sliders and progress bar with the
style, without warnings.

### Limits

- Pop-up labels and the label position not compared (no Charcoal); the
  pressed pop-up's body is hidden by its menu in both captures, so the body
  isn't checked pressed.
- The slider drag ghost isn't implemented (Qt moves the thumb live); vertical
  sliders are drawn transposed, not captured.
- The barber pole's speed (20 px/s) comes from two frames 0.2 s apart; its
  animation isn't checked frame by frame. Its frame comes from the
  determinate bar (Sherlock draws its own).
- Editable combo boxes and the opened pop-up list are still Fusion.
- Offscreen at 1x only; nothing installed.

## 2026-11-20, Claude Code (Claude Opus 5.5) — style batch 1 fidelity check

Audited: `style/platinum/` (C++ Qt style), working tree before its first
commit. Reference: the captures named in `dev/check-style.sh`; values in
REFERENCE.md and FINDINGS.md.

Findings: none open. Fixed during development: derived marks for uncaptured
radio states first took the whole shading (now only black mark pixels);
push button corner diffs turned out to be the white dialog behind the
captures (the render now matches it); the default button's bottom band
included the "p" of "Open" (now starts a row lower).

### Checks

`dev/check-style.sh`: 31 of 31 regions pixel exact (0 differing pixels each):
push buttons normal / pressed / disabled / default / default pressed (four
edge bands each), check box off / on / off pressed / on disabled, radio off
/ on / off pressed / off disabled, vertical scroll bars with the thumb at
the top and partway down, and the horizontal scroll bar (drawn by
transposing the vertical one, exact on the first try). The style also
renders the real widget gallery without warnings.

### Limits

- Labels not compared (no Charcoal); the label color rule (black, white when
  pressed, `#777777` disabled) is from REFERENCE.md, not diffed.
- Not captured, so derived and unchecked: check box on + pressed, off +
  disabled; radio on + pressed, on + disabled; the mixed (partial) check
  box isn't themed yet.
- The pressed captures' pointer hides a few pixels; those were taken from
  the unpressed outline (gen-style-data.sh says where).
- Rendered offscreen at 1x only; not in a running app in a real compositor,
  not at scale 2. Nothing installed; the user hasn't seen it.

## 2026-11-20, Claude Code (Claude Opus 5.5) — decoration fidelity check

Audited: `decoration/` (Platinum KDecoration3 plugin), working tree before
its first commit. Reference: `window-document-active.png`,
`window-document-inactive.png`, `window-close-pressed.png`,
`window-zoom-pressed.png`; values in REFERENCE.md "Window frame".

Findings: none open. Fixed during development, before this check: the
pinstripes started 1 px late (QRectF::right() is one past the group), the
inactive window's lines and shadow are `#555555`, not black, and the
collapse box was missing on Wayland (see FINDINGS.md; now drawn on the
minimize button).

### Checks

All with `tools/compare.py diff`, reference region against the plugin's
output; 0 differing pixels in every case:

- Active, nested KWin (`kwin-test.sh`, `VT_SINGLE=1`): title bar left end
  60×22 (frame, close box, pinstripe start), left side 6×20, right side
  6×20, bottom edge 20×6, bottom-left corner frame 16×6.
- Active, KWrite in nested KWin (`app-test.sh`): title bar right end 60×22
  (pinstripe end, zoom and collapse boxes, frame), left end 60×22.
- Inactive, KWin's decoration preview (`shoot-deco.sh`): title bar left and
  right 150×22 each, left side, right side, bottom edge.
- Pressed, preview: zoom box top 13×8, close box top 13×7 (the capture's
  pointer covers the rest).

### Limits

- Title text and icon not compared: no Charcoal, and the reference icons
  are Apple artwork. Condensing and dropping long titles was seen working
  in the preview, not measured against Mac OS 9's thresholds.
- Drop shadow not seen: the nested KWin background is black and the
  preview draws no shadow. Code path reviewed only.
- Not tested: maximized windows, X11 apps (real shading), Plasma scale 2,
  the user's real session. Nothing installed. The user hasn't seen it on
  screen yet.

<!--
Template for a new section (copy above the previous newest one):

## YYYY-MM-DD, <Agent> (<model>) — <what was audited>

Audited: <component(s)>, <git commit or "working tree">.
Reference: <reference/ files and docs/REFERENCE.md entries used>.

### Finding N (P1/P2/P3, open): <short title>

What: ...
Where: <file:line or screenshot>
Expected (reference): ...
Measured: ...
Suggested fix: ...

### Checks

- <command or method>: <result with numbers>

### Limits

- <offscreen only / not seen by the user / one app / one scale / ...>
-->
