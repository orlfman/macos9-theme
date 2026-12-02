# Global Menu: Firefox submenu fix plan (#440)

Plan written 2026-12-01 by Claude Code (Claude Opus 5.5), then audited and
revised the same day (see "Plan audit" at the end). **Steps 1–5 were
implemented the same day** (working tree). Results against "Targets" are in
`AUDIT.md` under "fix #440". Step 6 still needs a live check. The finding and its evidence are in `AUDIT.md` under #440.

## In short

In Firefox's Bookmarks and History menus, hovering over a folder shows
"Loading…" for a moment and then the whole menu closes. It can get bad enough
that the bar switches to the desktop menu. KDE 6.8.3's own Global Menu has the
same problem.

**Cause:** opening a folder for the first time makes Firefox rebuild its whole
exported menu, with new ID numbers for every item. We then see what looks like
a completely new menu bar, replace every heading and close the open menu.

**Fix:** when Firefox sends a renumbered menu, recognize the items we already
have by where they are and what they look like. Then reuse them with the new
numbers instead of throwing them away. The open menu stays open, and clicks go
to the right items.

## What the logs show

Read-only `dbus-monitor` logs, made with the user's consent on 2026-12-01
(17:22 with ours, 21:50 with KDE's), 40 seconds each. Item names were compared
only as hashes. The logs contain bookmark and history names, so they stay
local and aren't committed.

| In 40 seconds | Platinum Global Menu | KDE Global Menu |
|---|---|---|
| Firefox sent `LayoutUpdated(rev, 0)` (root renumbered) | 17 | 12 |
| Firefox errors: "The ID supplied N does not refer to a menu item we have" | 10 | 80 |
| `Event(id, "opened")` sent to Firefox | 35 | 261 |
| `AboutToShow` calls sent to Firefox | 139 | 261 |

Facts the fix depends on:

- **Every renumber followed an `opened` event within 50 ms** (17 of 17 and 12
  of 12). Only some `opened` events cause one (13 of 35 with ours, 9 of 261
  with KDE's). That fits Firefox renumbering when it fills a folder for the
  first time, not on every open.
- **The root never changed shape.** In all 31 renumbers, the 8 headings kept
  their order, types and labels. Only the IDs changed. They jumped by about
  1,100 to 6,000 each time, so the whole tree is renumbered.
- **Submenus can change during a renumber.** 3 of the 9 submenus seen more than
  once came back with different contents, for example 8 items, then 27. So
  matching only by position isn't enough below the root.
- **Retrying makes it worse.** After an ID error, the next request for that
  same folder failed again 2 of 3 times with ours and 39 of 65 times with KDE's.
  KDE sending `opened` repeatedly is why it got 80 errors. The fix must not
  answer a renumber by sending `opened` again.
- Firefox answers quickly: replies came within 1–2 ms, and `LayoutUpdated`
  arrived in the same millisecond as the error. The biggest submenu reply had
  35 items.

The sequence that fails today:

1. The user hovers over a folder that hasn't been loaded yet. The importer's
   `slotMenuAboutToShow()` shows "Loading…", then sends `Event(id, "opened")`
   and `AboutToShow(id)`, then `GetLayout(id)`.
2. The `opened` event makes Firefox fill the folder and renumber everything,
   so `AboutToShow` or `GetLayout` for the old ID comes back with the error.
3. On the error, `slotAboutToShowDBusCallFinished()` or
   `slotGetLayoutFinished()` calls `finishLoading()`, which removes
   "Loading…" and hides the now empty submenu.
4. `GetLayout(0)` returns the same 8 headings with new IDs.
   `slotGetLayoutFinished(0)` creates 8 new heading actions and retires the
   old ones. `AppMenuModel::updateApplicationActions()` sees different
   `QAction` objects, reloads all 8 headings (8 `AboutToShow` + 8
   `GetLayout`) and emits `modelNeedsUpdate()`. The model reset runs
   `AppMenuApplet::closeCurrentMenu()` (#417), and the menu closes.

Firefox loads `libdbusmenu-glib.so.4`. Every reply had the `children-display`
markers, so the first theory (#432 recreating items) is ruled out.

## Step 0: Firefox check (done)

The fix assumes the renumbered tree already has the opened folder's items, so
`GetLayout(newFolderId)` returns them **without** sending `opened` again.

**Confirmed 2026-12-01 22:00** (with the user's OK, read-only). The user opened
one Bookmarks folder that hadn't been opened since Firefox started. Firefox
answered our `GetLayout` for the old ID (`50693`) with the unknown ID error,
and renumbered 20 ms after the `opened` event. The Bookmarks heading came back
with the same 25 item signatures (names compared as hashes), and the folder
was at the same position (index 20) with ID `55664`. Then a plain
`GetLayout(55664)` (`gdbus`, no `opened` or `AboutToShow`) returned
**15 items**. Folders that hadn't been opened returned 0 items. Firefox's
revision stayed at 4275, and the logger saw no further `LayoutUpdated` from
those reads.

So after a rekey, reload an open folder with `GetLayout(newId)` only. Never
send `opened` again because of a renumber. The "send `opened` once" fallback
isn't needed.

## Plan

All code changes are in `plasma/globalmenu/` (plasma claim). Most of them are in
`third_party/libdbusmenuqt/dbusmenuimporter.{h,cpp}`. `src/appmenumodel.cpp`
needs no change if action objects are reused, because its "same actions"
check then skips the reset and the 16 reload requests.

### 1. Read the ID when it's needed, not when the action is created

`slotGetLayoutFinished()` connects:

```cpp
connect(action, &QObject::destroyed, this, [this, id, action]() { d->forgetAction(id, action); });
connect(action, &QAction::triggered, this, [id, this]() { actionActivated(id); });
```

Both keep the ID the action was created with. After a renumber, clicks would
send the old ID (Firefox answers with an error), and destruction would forget
the wrong entry, leaving a dangling pointer in `m_actionForId`.

- `triggered`: read `DBUSMENU_PROPERTY_ID` from the action when it fires.
- `destroyed`: read the property too. Dynamic properties are still readable
  in `destroyed`, but check that under ASan. If that's in doubt, keep a
  reverse `QHash<QAction *, int>`, updated by every insert, rekey and forget.
- `x-kde-title` actions are `QWidgetAction`s with the same ID property, so
  they need the same treatment.

### 2. Add a rekey step to `slotGetLayoutFinished()`

Run it after the stale check (#431) and before the existing create/update loop,
for the parent being refreshed:

1. Find the incoming children whose IDs aren't in `m_actionForId`, and the
   menu's current actions whose IDs aren't in the incoming list (excluding
   "Loading…"). Only these can be rekeyed. Exporters with stable IDs never
   get this far, so they cost nothing extra.
2. Compare each pair's **signature**: label without mnemonic markers,
   separator or not, submenu or not, toggle type and `x-kde-title`. Use the
   mnemonic stripping that #433 added to Search.
3. *(Superseded by #445: matching now pairs the k-th occurrence of each
   signature in O(n + m), so reordered items keep their identity. See
   `AUDIT.md`.)* Align the two lists in order:
   - **Fast path:** if the signature lists are identical, as at the root in
     all 31 renumbers, pair them up in order. That's O(n) with no extra
     memory.
   - **Otherwise:** run a longest-common-subsequence on the signatures and
     pair up only matching items, one-to-one, in order. Limit it to
     `n × m ≤ 250,000` cells (for example 500 × 500), so it uses at most
     about 1 MB and finishes in about 1 ms. Above that, use a greedy in-order
     match: walk both lists, and pair the next unmatched items with equal
     signatures.
4. For each pair, **rekey** instead of recreating:
   - `m_actionForId`: remove the old ID, insert the new one. Update the
     reverse map if step 1 uses one.
   - Set `DBUSMENU_PROPERTY_ID` on the action, including the title action for
     `x-kde-title`.
   - Move the `m_ownedSubmenus` and `m_loadingActions` entries to the new ID.
   - Remove the old ID's `m_appliedLayouts` entry. The new ID starts with no
     history, so #431's stale check starts fresh for it.
5. The normal loop then finds the new ID and applies the properties (#432's
   `syncActionFromLayout()`), so changed labels or enabled states still show.
   Everything that didn't match is created and retired exactly as now.

### 3. Update the children of rekeyed submenus

`GetLayout(0)` only returns the headings (`recursionDepth` 1). The items inside
each submenu keep their old IDs until that submenu is asked for again.

- For each rekeyed action whose submenu **has already loaded**, request
  `GetLayout(newId)` through `refresh()`. Its reply runs the rekey step for
  that submenu's children, which then continues one level down. Do visible
  submenus first, and nested ones on the open path right after their parent.
- Submenus that never loaded need nothing. They load normally when opened.
- Don't send `AboutToShow` or `opened` for these refreshes. They're only for
  new IDs, and `opened` is what triggers Firefox's renumbering.
- Cost: today every renumber reloads all 8 headings (16 requests) and rebuilds
  the model and QML. This sends one `GetLayout` per loaded submenu and doesn't
  rebuild anything, so it should need fewer requests and less CPU. Measure it
  (see "Targets").
- Until a hidden submenu's refresh comes back, its items still have old IDs.
  Search on Wayland can trigger those items. The window lasts one Firefox
  round trip (1–2 ms in the logs). Accept it, but note it in the code.

### 4. Keep a submenu open while its new ID arrives

Replies for an old ID are already dropped when the ID no longer maps to the
same action (the checks in `refresh()` and `requestMenuUpdate()`). That's
correct, but a submenu waiting on that reply would keep "Loading…" forever.
Also, today an error reply for an old ID closes the submenu.

- When `AboutToShow` or `GetLayout` fails with libdbusmenu's unknown ID error
  (message contains "does not refer to a menu item") and the submenu is still
  visible, keep "Loading…" and mark the submenu as **waiting for a renumber**.
  Treat other errors as today (#424, #430).
- When a rekey moves a waiting or loading submenu to its new ID, request its
  layout again with the new ID (`refresh(newId, loading)`; step 0 confirmed `GetLayout` is enough). This
  replaces any reply that was dropped.
- If no renumber arrives in **250 ms**, behave as today: remove "Loading…" and
  hide the empty submenu. In the logs `LayoutUpdated` came within a
  millisecond, so 250 ms is plenty and still feels instant if it fails.
- Use one single-shot `QTimer` in the importer with a list of waiting IDs and
  their deadlines, not one timer per menu. Cancel the wait when the submenu
  hides or is retired.

### 5. Avoid feedback loops

- Never send `opened` because of a renumber. Send it only when the user opens
  a submenu (`slotMenuAboutToShow()`), as now.
- Don't send `opened` again for an open folder after a rekey. Step 0 showed
  the renumbered folder already has its items.
- Count requests to Firefox per user action in the tests and with
  `dbus-monitor`. They shouldn't grow with each rebuild.
- When the user closes a rekeyed submenu, `slotMenuAboutToHide()` sends
  `closed` with the new ID. Firefox never saw `opened` for that ID. That's
  harmless for libdbusmenu, but note it in the code.

### 6. The desktop menu takeover

The logs didn't capture the bar switching to the desktop menu. In both logs,
every root reply had 8 headings. After steps 1–5, check whether it still
happens. If it does, log it and look at:

- the root reply being briefly empty (`AppMenuModel` switches to the fallback
  when the application menu is empty),
- #431's stale check rejecting a reply during back-to-back rebuilds (at
  27.36 s in our log, two root `LayoutUpdated` signals arrived in the same
  millisecond),
- the importer being reset (window or service change).

## Targets

Measure these before and after the fix, with the same probe and synthetic
exporter (`dev/build/global-menu-verify-438.*` has the probe):

- **Correctness:** clicks after any number of renumbers send the current ID.
  No action stays in `m_actionForId` after it's destroyed.
- **Latency:** with an exporter that answers in 2 ms, a folder that triggered a
  renumber shows its items within 20 ms of the error, measured offscreen. The
  open heading never closes.
- **CPU:** handling one renumber (root reply plus the loaded submenus' replies)
  takes less main thread time than today's handling, including the model
  reset that stops happening. Report median and p95 over 100 renumbers.
- **Requests:** at most one `GetLayout` per loaded submenu per renumber, and no
  `AboutToShow` or `opened` caused by a renumber.
- **Memory:** no growth over 1,000 renumbers after warm-up, measured with
  `mallinfo2()` and a `QAction` instance count. Rekeying should also allocate
  less than today, because the 8 headings and their submenus aren't rebuilt.
- **Alignment cost:** a 1,000-item submenu with identical signatures takes the
  fast path in under 1 ms. Reversed or shuffled lists stay within the
  250,000-cell limit or use the greedy match, never quadratic memory.
- **Stability:** Release with `-Werror` has no warnings, and ASan/UBSan has no
  reports. That includes renumbers while a submenu is opening, closing or
  being retired, and two renumbers in the same millisecond.

## Tests

Add a fake exporter in `tests/appmenumodeltest.cpp` that behaves like Firefox:

- A root with a few headings. One heading contains a folder that's only filled
  the first time it's opened.
- On the folder's first `Event(id, "opened")`, it renumbers every item, replies
  to the old ID with libdbusmenu's error and sends `LayoutUpdated(rev + 1, 0)`.
  Later `opened` events for that folder don't renumber.
- The renumbered tree already contains the folder's items, as Firefox does
  (step 0). Add a variant where it doesn't, and check that "Loading…" still
  closes after 250 ms without sending `opened` again. Also test a folder whose
  contents change during the renumber (8 items, then 27). Also send two
  renumbers in the same millisecond.

Check, through the applet as the existing tests do:

1. The open heading popup stays visible, and `currentIndex` doesn't change.
2. There's no model reset (`modelReset` spy count 0), and no requests for the 8
   headings.
3. The folder shows its items, not an empty or closed submenu.
4. Triggering an item afterwards sends `Event(newId, "clicked")`, never an old
   ID. That includes items inside nested submenus.
5. A heading whose label changed is recreated, not rekeyed. Two items with
   the same label keep their order.
6. If an ID really disappears and no renumber follows, "Loading…" still closes
   in about 250 ms.
7. Over 10 renumbers in a row, requests stay within the "Requests" target,
   with no `opened` caused by a renumber.
8. Destroying a rekeyed action removes it from `m_actionForId` (no dangling
   pointer), checked under ASan.
9. Exporters with stable IDs behave exactly as before, so all existing tests
   (#415–#439) keep passing.

Run the new tests on the current code first to confirm they fail. Run
everything in Release (`-Werror`) and ASan/UBSan, plus the "Targets"
measurements. Then check it live with Firefox: the same Bookmarks and History
folders, with `dbus-monitor` counting renumbers, errors and requests, and the
user's review on the desktop.

## After the fix

- Copy the fix to `~/Files/Archive/projects/platinum-global-menu` (the repos
  don't sync), and update that README's Known issues and changelog.
- Consider a Mozilla bug report: opening a Bookmarks or History folder for the
  first time renumbers Firefox's whole global menu, which breaks KDE's own
  Global Menu as well. Include the counts above, but no personal bookmark
  names.
- If the change holds up, it may be worth offering to KDE (plasma-workspace's
  importer has the same problem) and to ChathurangaBW/global-menu-KDE.

## Risks

- **Wrong match:** two items with the same signature can only be paired in
  order, one-to-one. A click goes to the new ID at that position, which shows
  the same label, so it does what the user sees.
- **Popup code:** the shared popup and its moved actions are where most of
  #415–#431 were found. Rekeying keeps the same action objects, so the popup's
  borrowed actions stay valid. Don't change `AppMenuApplet` unless a test
  shows it's needed.
- **Other exporters:** exporters that reuse IDs by position, such as KDE's
  GTK menu proxy, still use #432's update path, because their IDs are found.
  Rekeying only runs for unknown IDs. Test one GTK app through the proxy
  after the fix.

## Plan audit, 2026-12-01 (Claude Code, Claude Opus 5.5)

Checked the first version of this plan against both logs (comparing item names
only as hashes) and the current code. Changes made:

1. **Added step 0.** It's unknown whether a renumbered folder already has its
   items without another `opened`, and retries failed again 41 of 68 times
   across both logs. The fix depends on the answer.
2. **Fixed the claim that only IDs change.** That's true at the root in all 31
   renumbers, but 3 submenus changed contents, so alignment below the root
   needs the longest-common-subsequence path.
3. **Added alignment limits:** a fast path for identical lists, a 250,000-cell
   limit and a greedy fallback, so a large bookmarks folder can't use
   quadratic time or memory.
4. **Narrowed error handling.** The first version suggested treating any error
   as a possible renumber, which would hold "Loading…" for every failing
   exporter. Now only libdbusmenu's unknown ID error waits, for 250 ms instead
   of 500 ms, on one shared timer.
5. **Covered dropped replies.** `refresh()` and `requestMenuUpdate()` drop
   replies for old IDs, which would leave "Loading…" up forever. A rekey now
   requests a waiting or loading submenu's layout again with its new ID.
6. **Stopped the full reload on every renumber.** Today, every renumber also
   reloads all 8 headings (16 requests) and rebuilds the model. The plan now
   says rekeying avoids both, and only loaded submenus are updated, without
   `AboutToShow` or `opened`.
7. **Added measurable targets** for correctness, latency, CPU, requests,
   memory, alignment cost and stability, plus tests for destroyed rekeyed
   actions, same-millisecond renumbers and changing submenus.
