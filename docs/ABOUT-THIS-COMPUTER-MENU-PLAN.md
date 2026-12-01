# About This Computer menu bar

Implemented in the C++ and Qt 6 Widgets application on 2026-11-30.

| Menu | Action | Behavior |
| --- | --- | --- |
| File | Preferences | Reserve the item. Keep it disabled until there is a preference to change. |
| File | Quit | Close About This Computer through its normal shutdown path. Support the standard Quit shortcut. |
| Edit | Close Selected Application | Ask the selected application to close normally. It can prompt to save, finish work, or cancel. |
| Edit | End Task | Confirm, then forcibly terminate the selected application, including when its windows are unresponsive. |
| View | Take Screenshot | Save a PNG of the About This Computer window directly in the user's configured Pictures directory. |
| View | Hide Menu Bar | Hide the About This Computer menu bar. Ctrl+M toggles it in either direction while the window is active. |
| Help | GitHub Repository | Open the public theme repository in the default browser. |

## Menu and selection

Add a standard QMenuBar to the existing AboutWindow layout. Use the same QAction instances for the local menu and Plasma's global menu. Check that the actions follow the focused window and remain accessible by keyboard with either menu arrangement.

Register Ctrl+M on AboutWindow so it remains available when the menu bar is hidden and the application list has focus. With Plasma’s global menu enabled, scope the toggle to the menus exported by About This Computer.

The running applications table already selects by row, but selection is turned off. Enable single-row selection by mouse and keyboard. The model updates in place every two seconds, so track the selected application's ID across moves. Clear the selection when its row disappears, even if another application moves into its position. Start with both Edit actions disabled. Keep them disabled for the synthetic system row and handle About This Computer itself through File → Quit.

## Closing and ending applications

A row can combine several processes, windows and launch instances under one desktop ID. The displayed name and memory total are sufficient for display. Acting on a row requires a verified target in the current user's graphical session.

1. Prototype normal close in nested Plasma first. Use a supported window-management interface such as KDE's task model to request close on each verified window of the selected app. Test that an editor with unsaved changes actually offers Save, Discard and Cancel. If a window refuses or the app stays open in the tray, leave it running. Disable Close Selected Application when no supported close target exists.
2. Resolve End Task independently of window responsiveness. Start with app-specific scopes or verified processes belonging to the selected application. For the collector's process-based fallback, use stable process handles and verify identity, ownership and session before signaling. Exclude shared scopes, ambiguous executable matches, and unrelated helpers. Disable End Task if the target cannot be isolated.
3. Before End Task, show the application name, state that all targeted instances will end and unsaved work may be lost, and make Cancel the default. Capture the target identities before confirmation and revalidate them afterward. A new launch of the same application must survive a stale confirmation. Report partial completion or permission errors and let the regular sampler update the list.
4. Keep control-target discovery bounded. Reuse identities already available during sampling, resolve expensive details on selection or invocation, and avoid another polling timer. Keep blocking work off the GUI thread.

## Saving the screenshot

For the first version, capture the application's own client area, including its contents and any locally displayed menu bar. KWin draws the title bar and Plasma draws the global menu separately. If the title bar is wanted in the PNG, settle that before implementing capture.

After the View menu closes, queue a grab of AboutWindow at its current display scale. Resolve the destination with QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) so a renamed or relocated XDG Pictures directory works. Create the directory if needed. Use a readable timestamped filename and exclusive creation so rapid or concurrent captures each receive a separate PNG. Remove incomplete output on failure. Report the saved path on success and the directory and error on failure.

## Help

Use QDesktopServices::openUrl with the repository's fixed public URL. Show the address for copying if the desktop cannot open it. [Theme repository](https://github.com/orlfman/macos9-theme)

## Implementation and acceptance

1. Land the menu, selection, Quit and Help first. Extend the existing window tests for menu order, exact action labels, keyboard selection, model refresh and action enablement. Activate View → Hide Menu Bar, restore it with Ctrl+M from the application list, then toggle twice by keyboard. Repeat with the Plasma global menu and verify another application’s menus are unaffected.
2. Implement screenshot saving. In an isolated XDG home, verify the actual PNG dimensions and contents, custom Pictures paths with spaces, repeated saves, write failures and capture after menu dismissal. Check at native and scaled display settings.
3. Add Close Selected Application and End Task using disposable test applications in nested Plasma. Cover save/cancel, multiple windows and instances, an unresponsive app, exit and relaunch during confirmation, and two distinct apps with the same display name. Verify the unrelated process survives and that neither action ever acts on the system row.
4. Run the existing collector and window tests. Check local and exported menus, restored and minimized sampling, idle CPU and memory against the current build. Confirm File → Quit still completes during a refresh. Installer and Favorites behavior use the existing launcher.

## Implementation details

Close Selected Application uses Plasma's window task model. End Task also
checks the selected row's process membership and the current display. It can
include same-executable processes from a dedicated scope anchored by a
matching window. On systems that use process attribution, it requires an
unambiguous desktop executable or private launcher directory and a matching window. A Wayland window can establish the session when its process clears the display environment. Linux pidfds retain
each verified process identity through confirmation. New instances and
processes whose identity cannot be verified are left running.

The installer places the task plugin beside the executable. It loads when the user first selects an actionable application row. The app releases the model while hidden or when the selection clears. The menu uses the desktop's
Qt style and exports to the Plasma global menu when available.
