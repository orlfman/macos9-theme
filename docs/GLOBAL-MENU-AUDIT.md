# Platinum Global Menu Audit (`Screencast_20261130_221930.webm`)

**Date:** 2026-11-30  
**Auditor:** Antigravity (Gemini 4 Carbon)  
**Audited component:** `plasma/globalmenu/` (`platinum.globalmenu`) and `plasma/make-plasma.py` (`widgets/menubaritem.svg`), working tree over `c61ef5e`  
**Observed recording:** `/home/pieman/Videos/Screencasts/Screencast_20261130_221930.webm` (27.331 s, nominal 60 fps, 1,000 decoded video frames; Dolphin 26.08.3 focused on Plasma 6.8.3 / KWin Wayland 6.8.3 / Qt 6.12.0)  
**Findings:** **#415–#419** (`#415`–`#418` fixed in the working tree; `#419` hover highlight accepted by user decision 2026-11-30 and `down` binding guard fixed)

---

## Executive Summary: What Is Happening in Plain English

What looks like random "flaking out" in the video is actually a deterministic **two-bug chain reaction** inside `platinum.globalmenu` (inherited from upstream `ChathurangaBW/global-menu-KDE` when it rewrote KDE Plasma's `AppMenuApplet::onMenuAboutToHide()`):

1. **Opening and closing any application menu title once permanently detaches all of its menu items (`#415`, P1).**  
   When you click a menu title (say `Edit`) the **first** time, `AppMenuApplet::trigger()` temporarily moves `Edit`'s 19 `QAction`s out of its `DBusMenuImporter` submenu (`m_sourceMenu`) into a shared popup `QMenu` (`m_popupMenu`) and rebinds `Edit`'s top-level `QAction` (`topAct->setMenu(m_popupMenu)`).  
   When that popup closes, `restoreSourceMenu()` moves the 19 actions back into `m_sourceMenu`, **but calls `m_sourceMenu->menuAction()->setMenu(m_sourceMenu)` instead of KDE's `m_currentMenu->menuAction()->setMenu(m_sourceMenu)`**. Because `DBusMenuImporter` creates external `QAction`s (`new QAction(parent)` + `action->setMenu(menu)`), reassigning `topAct` to `m_popupMenu` cleared `m_sourceMenu`'s back-pointer. Calling `m_sourceMenu->menuAction()` allocates a brand-new orphan `QAction` and **leaves `Edit`'s real `topAct->menu()` pointing at the now-empty `m_popupMenu` (`0` actions)**.

2. **Clicking that "poisoned" title a second time locks the bar into a phantom-open state (`#416`, P1).**  
   On the second click of `Edit`, `trigger()` reads `topAct->menu()`, gets the empty `m_popupMenu` (`0` actions), and calls `m_currentMenu->popup(pos)` without checking `isEmpty()` (unlike `CompactView`, which checks `if (m_currentMenu->isEmpty()) return;`). Qt refuses to show an empty `QMenu` (`isVisible() == false`) and **never emits `aboutToHide()`** — yet line 279 still executes `setCurrentIndex(idx)`.  
   Because `onMenuAboutToHide()` is the **only** place that resets `m_currentIndex` to `-1`, the menu bar is now trapped with `Plasmoid.currentIndex == idx` and **no popup or Wayland grab active**:
   - **Stuck purple highlight:** `down: Plasmoid.currentIndex === index` keeps that title highlighted `#333399` Lavender even when the cursor moves far away onto the desktop.
   - **Completely dead clicks on that title:** Clicking the stuck title again hits `if (m_currentIndex == idx) return;` (`appmenuapplet.cpp:211`) and returns immediately without doing anything (`15.63 s–20.50 s` on `View`).
   - **Menus flashing open and immediately slamming shut on neighbor titles:** Because `menuIsOpen` (`Plasmoid.currentIndex !== -1`) is `true` while no popup holds a Wayland pointer grab, simply moving the mouse toward *another* menu title fires `MenuDelegate.onHoveredChanged` -> `navigated()` -> `trigger()`, **popping that neighbor menu open on hover before the subsequent dismissal**. The visible dismissal follows 50–100 ms later (`Tools` at `11.72 s -> 11.82 s`, `Settings` at `13.02 s -> 13.08 s` and `25.08 s -> 25.17 s`, `File` at `9.13 s -> 9.18 s`). A panel click outside the open `QMenu` can **dismiss the popup** — and via `#415` poisons *that* title too!
   - **Survives desktop / launcher switches (`#417`, P2):** `AppMenuApplet` never connects to `QAbstractItemModel::modelReset`, so clicking the desktop (`18.53 s`, switching from Dolphin's 8 titles to the 7-title desktop fallback) or opening the Apple/Kicker menu (`22.33 s`) leaves `m_currentIndex` stuck on the old index. Only defocusing and **refocusing** Dolphin happens to recreate `KDBusMenuImporter`, briefly un-poisoning Dolphin's menus until the first close poisons them again.

---

## Frame-by-Frame Timeline of `Screencast_20261130_221930.webm`

Frame indices identify the last decoded frame presented by each listed timestamp. The recording shows popup and highlight transitions. Click timing and event ordering in the interpretation column are inferred.

| Time (s) | Decoded frame index (0-based) | What Happens on Screen | Interpretation from code and reproduction |
|---:|---:|---|---|
| `0.00–3.85` | `0–148` | Dolphin is focused (`File Edit View Go Tools Settings Help Search`). Idle menu bar. | Fresh `KDBusMenuImporter`; all 7 D-Bus submenus intact. |
| `3.87–4.08` | `149–157` | Pointer sweeps across `Go -> View -> Edit` without clicking; each lights up `#333399` purple. | `menubaritem.svg` uses identical `#333399` fill for `hover` and `pressed` (`#419`). |
| `4.37–5.02` | `169–192` | User clicks `Edit`: popup opens (`4.37 s`). User clicks `Edit` again (`4.98 s`): popup closes. | `restoreSourceMenu()` leaves `Edit`'s `topAct->menu()` pointing to empty `m_popupMenu` (`#415`). **`Edit` is now poisoned.** |
| `5.58–7.45` | `214–265` | User clicks `Edit` again (`5.58 s`) and moves pointer down onto desktop (`6.00 s`). **No menu opens; `Edit` stays stuck purple.** | `popup()` called with `0` actions (`isVisible() == false`), then `setCurrentIndex(1)` (`#416`). `m_currentIndex` stuck at `1`. |
| `7.48–7.92` | `266–283` | Pointer moves over `View` without clicking: `View` pops open (`7.53 s`), then closes (`7.92 s`). | `menuIsOpen == true` (`m_currentIndex == 1`) triggers hover-open (`MenuDelegate.qml:25`); closing **`View` poisons `View`**. |
| `8.62–9.05` | `310–327` | User clicks poisoned `Edit`: nothing opens, `Edit` sticks purple (`m_currentIndex = 1`). | `#415` + `#416`. |
| `9.08–10.75` | `328–390` | Pointer moves to `File`: `File` flashes open for **50 ms** (`9.13–9.18 s`) and slams shut; re-click at `9.43 s` sticks `File` purple (`m_currentIndex = 0`). | The visible popup lasts about 50 ms; click dismisses `QMenu` and **poisons `File`**; re-click sticks `m_currentIndex = 0`. |
| `10.78–11.65` | `391–420` | User clicks poisoned `Edit`: purple highlight jumps to `Edit` (`m_currentIndex = 1`), no popup. | `trigger(1)` runs on empty `m_popupMenu`, setting `m_currentIndex = 1`. |
| `11.68–12.95` | `421–470` | Pointer moves to `Tools`: popup flashes open for **100 ms** (`11.72–11.82 s`) and slams shut; re-click (`12.42 s`) sticks `Tools` purple (`m_currentIndex = 4`). | Hover opens `Tools`; a subsequent click can dismiss and **poisons `Tools`**; re-click sticks `m_currentIndex = 4`. |
| `12.98–14.35` | `471–524` | Pointer moves to `Settings`: popup flashes open for **66 ms** (`13.02–13.08 s`) and slams shut; re-click sticks `Settings` purple (`m_currentIndex = 5`). | Hover opens `Settings`; a subsequent click can dismiss and **poisons `Settings`**. |
| `14.38–15.63` | `525–574` | User clicks poisoned `View` (`m_currentIndex = 2` stuck), moves onto `Go` (`Go` opens on hover at `15.47 s`, **poisoning `Go`**), moves back to `View` (`15.63 s`, `View` stuck again). | Every used Dolphin menu (`File`, `Edit`, `View`, `Go`, `Tools`, `Settings`) is now poisoned. |
| `15.63–20.50` | `574–754` | User clicks `View` repeatedly (`15.75 s`, `17.00 s`), clicks desktop (`18.53 s`, `Search` disappears), clicks `View` again (`19.50 s`), clicks Dolphin (`20.13 s`, `Search` returns). **`View` stays stuck purple and completely unresponsive the entire 5 seconds.** | `if (m_currentIndex == idx) return;` (`appmenuapplet.cpp:211`) ignores clicks on `idx = 2`; `AppMenuApplet` ignores `modelReset` (`#417`), so `m_currentIndex = 2` persists across desktop fallback and back! |
| `20.80–22.93` | `760–834` | Refocusing Dolphin at `20.13 s` rebuilt `KDBusMenuImporter`, so `File` briefly flashes open at `20.83–20.92 s` before immediately getting poisoned and stuck (`m_currentIndex = 0`). At `22.33–22.92 s`, user opens the Apple menu (Kicker) while `File` **remains highlighted purple simultaneously**. | Kicker popup does not reset `AppMenuApplet::m_currentIndex`, so both Kicker and `File` (`idx = 0`) show active state (`#417`). |
| `22.93–27.25` | `834–996` | Closing Kicker refocuses Dolphin again; `View` hover-opens at `23.03 s` and gets re-poisoned; `Edit` sticks at `24.03 s`; `Settings` flashes open on hover for **83 ms** (`25.08–25.17 s`), slams shut on click, and sticks purple (`25.67–27.25 s`). | Exact repeat of the `#415` -> `#416` cycle. |

---

## Detailed Findings

### `#415` (P1, fixed in working tree) — `AppMenuApplet::restoreSourceMenu()` detaches D-Bus top-level `QAction::menu()` onto an empty `m_popupMenu` after the first close

- **Location:** `plasma/globalmenu/src/appmenuapplet.cpp:166–180` and `227–241` (vs KDE Plasma 6.8.3 `applets/appmenu/appmenuapplet.cpp:158–164, 188–205`)
- **Code in `platinum.globalmenu`:**
  ```cpp
  // trigger() (lines 234-240):
  m_sourceMenu = actionMenu;
  auto menuAction = m_sourceMenu->menuAction();
  for (QAction *action : m_sourceMenu->actions()) {
      m_sourceMenu->removeAction(action);
      m_currentMenu->addAction(action);
  }
  menuAction->setMenu(m_currentMenu);

  // restoreSourceMenu() (lines 166-180):
  void AppMenuApplet::restoreSourceMenu()
  {
      if (!m_popupMenu || m_currentMenu != m_popupMenu.get()) {
          return;
      }
      for (QAction *action : m_popupMenu->actions()) {
          m_popupMenu->removeAction(action);
          if (m_sourceMenu) {
              m_sourceMenu->addAction(action);
          }
      }
      if (m_sourceMenu) {
          m_sourceMenu->menuAction()->setMenu(m_sourceMenu); // <-- BUG
      }
  }
  ```
- **Why it breaks every D-Bus menu:**  
  `DBusMenuImporter::createAction()` (`plasma/globalmenu/third_party/libdbusmenuqt/dbusmenuimporter.cpp:97–108`) constructs an external `QAction *action = new QAction(parent)` owned by the root menu and attaches its submenu via `action->setMenu(menu)`.  
  When `trigger()` runs `menuAction->setMenu(m_currentMenu)` (`topAct->setMenu(m_popupMenu)`), Qt detaches `topAct` from `m_sourceMenu` (`m_sourceMenu`'s internal `d->menuAction` is cleared to `nullptr`, while `m_popupMenu->menuAction()` becomes `topAct`).  
  In `restoreSourceMenu()`, calling `m_sourceMenu->menuAction()` lazily creates a **new, unreferenced internal `QAction`** on `m_sourceMenu` instead of restoring `topAct`! `topAct->menu()` remains bound to `m_popupMenu` (whose actions were just emptied back into `m_sourceMenu`).
- **Sandbox reproduction proof (nested `kwin_wayland` + `plasmashell` + `dolphin`):**
  ```text
  # Click 1 on &Edit:
  topAct= QAction(0x55b266c98a40 text="&Edit") topActMenu= QMenu(0x55b2680bbaf0) actionMenuActs= 19 m_popupMenu= QWidget(0x0)
  calling popup(pos= QPoint(69,20)) actions= 19 isEmpty= false -> after popup: isVisible= true
  onMenuAboutToHide -> restoreSourceMenu popupActs= 19 srcMenu= QMenu(0x55b2680bbaf0) srcActsAfter= 19

  # Click 2 on &Edit:
  topAct= QAction(0x55b266c98a40 text="&Edit") topActMenu= QMenu(0x55b267d282d0) actionMenuActs= 0  m_popupMenu= QMenu(0x55b267d282d0)
  calling popup(pos= QPoint(69,20)) actions= 0  isEmpty= true  -> after popup: isVisible= false
  setCurrentIndex: -1 -> 1 menuVis= false
  ```
- **Why `appmenuapplet_test` missed it:**  
  `plasma/globalmenu/tests/appmenuapplettest.cpp:48` builds its test menu using `auto *file = model.root.addMenu(QStringLiteral("File"));`, where `file` owns its internal `menuAction()` from birth, rather than `new QAction(&model.root)` + `action->setMenu(new QMenu(&model.root))` as `DBusMenuImporter` does.
- **Verified fix:**  
  Track the actual `QPointer<QAction> m_sourceAction` (or restore via `m_popupMenu->menuAction()` before clearing, e.g. `if (QAction *ma = m_popupMenu->menuAction()) ma->setMenu(m_sourceMenu);`, guarding `m_sourceMenu != m_popupMenu.get()`). Tested in an isolated scratch build under nested Wayland: `Edit` retained `QMenu(0x559179b6af20)` with all `19` actions and `isVisible=true` across 3 consecutive open/close/hover cycles. Add a regression test in `appmenuapplettest.cpp` using externally owned `QAction` + `QMenu` pairs matching `DBusMenuImporter`.

---

### `#416` (P1, fixed in working tree) — `AppMenuApplet::trigger()` sets `m_currentIndex` even when `FullView` popup is empty or fails to map, locking the bar into phantom-open mode

- **Location:** `plasma/globalmenu/src/appmenuapplet.cpp:206–280`, `plasma/globalmenu/src/qml/main.qml:123–129`, `plasma/globalmenu/src/qml/MenuDelegate.qml:25–41`
- **Problem:**  
  1. `CompactView` (`appmenuapplet.cpp:272–274`) checks `if (m_currentMenu->isEmpty()) { return; }` before calling `popup(pos)`, **but `FullView` (`lines 227–270`) has no `isEmpty()` check and no post-`popup()` visibility check**.
  2. When `m_currentMenu` has no visible actions (either due to `#415`, or because an exported submenu's initial async D-Bus `GetLayout` has not populated actions yet), `m_currentMenu->popup(pos)` does not map the window (`m_currentMenu->isVisible() == false`) and will **never emit `QMenu::aboutToHide`**.
  3. Line 279 unconditionally calls `setCurrentIndex(idx)`.
  4. Once `m_currentIndex != -1` with no visible `QMenu`:
     - `down: Plasmoid.currentIndex === index` (`main.qml:123`) locks that button in `MenuDelegate.State.Down` (`pressed` purple bevel).
     - `if (m_currentIndex == idx) return;` (`appmenuapplet.cpp:211`) drops all subsequent clicks on that button. Even when a real popup *is* open, line 211 also prevents `trigger()` from explicitly toggling closed if Wayland ever routes a press without popup-dismissal.
     - `menuIsOpen: Plasmoid.currentIndex !== -1` (`main.qml:127`) turns on hover-to-open (`onHoveredChanged: if (hovered && menuIsOpen) navigated()`) without a popup grab, causing neighbor menus to pop open on hover and immediately close 50–100 ms later when the user's click arrives.
- **Fix:**  
  - Before stealing actions or calling `popup(pos)` in `FullView`, verify `actionMenu` has at least one visible action (or trigger `AboutToShow` / bail out cleanly without mutating `m_currentIndex`).
  - Only call `setCurrentIndex(idx)` if `m_currentMenu && m_currentMenu->isVisible()`; otherwise call `restoreSourceMenu()` and `setCurrentIndex(-1)`.
  - If `trigger(ctx, idx)` is called when `m_currentIndex == idx`, check `!m_currentMenu || !m_currentMenu->isVisible()`: if the menu is not actually visible, do **not** early-return — reset `m_currentIndex = -1` and proceed to open it.

---

### `#417` (P2, fixed in working tree) — `AppMenuApplet` never resets `m_currentIndex` or closes `m_currentMenu` when `AppMenuModel` resets, switches to `DesktopFallback`, or loses panel focus to another popup

- **Location:** `plasma/globalmenu/src/appmenuapplet.cpp:74–84`, `plasma/globalmenu/src/appmenumodel.cpp:238–269, 386–442`
- **Problem:**  
  `AppMenuApplet::setModel()` only reacts when the `QAbstractItemModel*` pointer itself changes (which happens once in `Component.onCompleted`). It connects **no** slots to `modelAboutToBeReset`, `modelReset`, `rowsRemoved`, or `destroyed` on `m_model`.  
  Consequently:
  1. When the active window changes (e.g. Dolphin -> Desktop fallback at `18.53 s`, or Dolphin -> Kicker at `22.33 s`), `AppMenuModel` swaps `m_menu`, destroys `m_importer` (scheduling the old `QMenu`s for `deleteLater()`), and emits `beginResetModel()`/`endResetModel()`, while `AppMenuApplet` keeps stale `m_currentIndex`, `m_sourceMenu`, and any open `m_currentMenu`.
  2. In the screencast (`18.53 s–20.50 s`), `m_currentIndex == 2` (`View`) carried straight over from Dolphin onto `DesktopFallback`'s `View` and back, keeping `View` highlighted purple and dead to clicks in both modes. At `22.33 s–22.92 s`, opening Kicker left `File` (`m_currentIndex == 0`) highlighted purple simultaneously beside the highlighted Apple icon.
  3. If `m_currentIndex` was `7` (`Search` on Dolphin) when switching to the 7-row `DesktopFallback` (`0..6`), `m_currentIndex` stays `7` out-of-bounds (`!= -1`), leaving `menuIsOpen == true` invisibly with no highlighted item at all.
- **Fix:**  
  Connect `m_model`'s `modelAboutToBeReset` (and `rowsRemoved` / `destroyed`) in `AppMenuApplet::setModel()` to hide `m_currentMenu`, call `restoreSourceMenu()`, clear `m_sourceMenu`, and `setCurrentIndex(-1)`. Also clear any stale state when the applet/containment loses active status to another panel popup such as Kicker.

---

### `#418` (P2, fixed in working tree) — Submenu D-Bus updates trigger full-bar `beginResetModel()` resets, skip `AboutToShow` on `m_popupMenu`, and use immediate `removeAction()` on live menus

- **Location:** `plasma/globalmenu/src/appmenumodel.cpp:425–428`, `plasma/globalmenu/third_party/libdbusmenuqt/dbusmenuimporter.cpp:77, 274–283, 372–383`, `plasma/globalmenu/src/appmenuapplet.cpp:228–241`
- **Three upstream divergences from KDE Plasma 6.8.3 found during diff audit:**
  1. **Full `Repeater` teardown on every submenu update (`appmenumodel.cpp:425–428`):**  
     Stock KDE 6.8.3 ignores `DBusMenuImporter::menuUpdated(QMenu *menu)` when `menu != m_menu` (`applets/appmenu/appmenumodel.cpp:358–360`) because top-level bar titles haven't changed. `platinum.globalmenu` changed this to `if (menu != applicationMenu) { Q_EMIT modelNeedsUpdate(); return; }`, which queues `beginResetModel()`/`endResetModel()` and **destroys and recreates every `MenuDelegate` button in the panel** whenever any submenu finishes `GetLayout` (observed 4 full resets across 14 submenu `GetLayout` replies just focusing Dolphin, plus a transient `downChanged: true` pulse on every newly created delegate before `index` finishes binding in `main.qml:123`). If a submenu updates while the user is pressing a `MenuDelegate`, destroying `ctx` also cancels `QTimer::singleShot(0, ctx, ungrabMouseHack)` (`appmenuapplet.cpp:246`).
  2. **Immediate `menu->removeAction(action)` + dead `m_idsRefreshedByAboutToShow` (`dbusmenuimporter.cpp:77, 274–283, 376`):**  
     Stock KDE's `libdbusmenuqt` intentionally omits `menu->removeAction(action)` before `action->deleteLater()` with the warning: *"Not calling removeAction() as QMenu will immediately close when it becomes empty, which can happen when an application completely reloads this menu."* `platinum.globalmenu` removed that safeguard and added `menu->removeAction(action);`, and also removed `m_idsRefreshedByAboutToShow` (leaving `QSet<int> m_idsRefreshedByAboutToShow;` as an unused member at line 77), causing redundant `GetLayout` refreshes after `AboutToShow` that can empty and auto-close an open popup menu mid-display.
  3. **`m_popupMenu` bypasses `DBusMenuImporter::slotMenuAboutToShow` (`appmenuapplet.cpp:228–241`):**  
     `DBusMenuImporter` connects `QMenu::aboutToShow` to each `action->menu()` (`m_sourceMenu`), not to `AppMenuApplet`'s `m_popupMenu`. Opening a top-level menu in `FullView` pops up `m_popupMenu` without emitting `aboutToShow` on `m_sourceMenu`, so dynamic/lazy D-Bus menus (e.g. clipboard/undo/selection state updated on `AboutToShow`) are not refreshed when opened.

---

### `#419` (P3, accepted / guard fixed in working tree) — Passive hover on closed menu titles draws the `#333399` open-menu highlight, masking open vs. hovered state and differing from Mac OS 9.2.2

- **User decision (2026-11-30):** Keep the `#333399` passive hover highlight as-is; the `down: index >= 0 && Plasmoid.currentIndex === index` binding guard in `main.qml:123` is fixed in the working tree.

- **Location:** `plasma/make-plasma.py:259–270` (`plasma/platinum/widgets/menubaritem.svg`), `plasma/globalmenu/src/qml/MenuDelegate.qml:34–41, 68`
- **Problem:**  
  In Mac OS 9.2.2 (`docs/REFERENCE.md`), menu bar titles remain unhighlighted (`#DDDDDD` bar background, black text) when passively hovered with no menu open; a title highlights in `#333399` Lavender with white text **only** when pressed / open.  
  `plasma/make-plasma.py:262–266` gave `hover` the same `#333399` fill as `pressed` as a workaround for stock `org.kde.plasma.appmenu` (whose `MenuDelegate.qml` hardcodes `highlightedTextColor` for `Hover`). Now that Platinum ships its own `platinum.globalmenu` with its own `MenuDelegate.qml`, keeping `#333399` + white text on passive `Hover`:
  - makes sweeping across the closed menu bar flash purple on every item (`3.87 s–4.08 s` in the screencast), and
  - makes passive hover visually indistinguishable from an open/stuck menu title until the cursor leaves the bar.
- **Options (for user decision if desired):**  
  - Keep `menubaritem.svg`'s `hover` frame `#333399` so fallback to stock `org.kde.plasma.appmenu` stays readable, **and** in `platinum.globalmenu`'s `MenuDelegate.qml` use `MenuDelegate.State.Rest` when `!menuIsOpen && !down` (classic Mac OS 9 behavior: highlight only on press / open), **or** keep hover highlighting if preferred on desktop Linux.
  - Also guard `down: index >= 0 && Plasmoid.currentIndex === index` in `main.qml:123` so delegate instantiation during `Repeater` population does not transiently evaluate `down == true` when `currentIndex == -1`.

---

## Summary of Recommended Fix Order

1. **`plasma/globalmenu/src/appmenuapplet.cpp` (`#415`, `#416`, `#417`):**
   - Store `QPointer<QAction> m_sourceAction` when moving actions into `m_popupMenu`, and in `restoreSourceMenu()` restore `m_sourceAction->setMenu(m_sourceMenu)` (matching KDE's `m_currentMenu->menuAction()->setMenu(m_sourceMenu)` semantics without null-dereference risk), guarding `actionMenu != m_popupMenu.get()`.
   - Emit/forward `aboutToShow` to `m_sourceMenu` (or `m_importer->updateMenu(m_sourceMenu)`), check `!m_currentMenu->isEmpty()` in `FullView` before `popup(pos)`, and only set `m_currentIndex = idx` when `m_currentMenu->isVisible()` is true (otherwise restore and reset to `-1`).
   - In `trigger()`, only early-return on `m_currentIndex == idx` when `m_currentMenu && m_currentMenu->isVisible()`.
   - In `setModel()`, connect `modelAboutToBeReset` and `destroyed` (plus applet/containment deactivation) to hide `m_currentMenu`, `restoreSourceMenu()`, and `setCurrentIndex(-1)`.
2. **`plasma/globalmenu/src/appmenumodel.cpp` & `third_party/libdbusmenuqt/dbusmenuimporter.cpp` (`#418`):**
   - Stop calling `Q_EMIT modelNeedsUpdate()` (`beginResetModel()`/`endResetModel()`) on `menu != applicationMenu` submenu updates; update search actions only if filter text is non-empty.
   - Restore KDE 6.8.3's `m_idsRefreshedByAboutToShow` guard and deferred `deleteLater()` removal (without immediate `menu->removeAction(action)`) in `dbusmenuimporter.cpp` so live submenu reloads cannot empty and close an open `QMenu`.
3. **`plasma/globalmenu/src/qml/{main,MenuDelegate}.qml` (`#419`):**
   - Guard `down: index >= 0 && Plasmoid.currentIndex === index`, and optionally suppress passive closed-bar hover highlighting in `platinum.globalmenu` to match Mac OS 9.2.2 while keeping `menubaritem.svg` compatible with stock `org.kde.plasma.appmenu`.
4. **Tests (`plasma/globalmenu/tests/` & `dev/`):**
   - Add a `DBusMenuImporter`-style external-`QAction` multi-open/close/reopen + hover + `modelReset` regression test to `appmenuapplettest.cpp`, and add a multi-click reopen + neighbor-hover assertion in nested KWin Wayland.
