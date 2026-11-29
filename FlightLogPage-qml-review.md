# Review: FlightLogPage.qml

Reviewed file: [src/qml/pages/FlightLogPage.qml](src/qml/pages/FlightLogPage.qml), branch `feature/cleanup` at `9c69743d1`, 2026-11-27.

## Summary

The page is clean at the type level: the project's `all_qmllint` target reports no warnings for it, and every call into C++ matches its signature. The problems are behavioural. Four of them affect selection mode and swipe-to-delete and are worth fixing before the flight log is enabled in default builds (F-01 to F-04).

| ID | Finding | Severity | Verified by | Status |
|----|---------|----------|-------------|--------|
| F-01 | Long press selects the flight, release deselects it again | High | Reproduced in an offscreen test | **Done** |
| F-02 | Empty selection in selection mode exports the whole log | High | Code read | Done |
| F-03 | Row stays swiped open after "No" in the remove dialog | High | Code read, sibling pages | Done |
| F-04 | "Save as…" leaves selection mode before the save has a result | Medium | Code read | Done |
| F-05 | System Back pops the page in selection mode | Medium | Code read | Done |
| F-06 | Success toasts are unconditional although the operations can fail | Medium | Analysis trace | Done |
| F-06a | Side findings of F-06: error text, editor loses input, failed takeoff save | Medium | Found while fixing F-06 | Done |
| F-07 | "Show live flight trace" shows off while the map still draws the trace | Medium | Code read | Done |
| F-08 | Detection is off by default, but the page behaves as if it were on | Medium | Code read | Done |
| F-09 | Hard-coded colours ignore the theme | Medium | Code read | Done |
| F-10 | Counted strings without plural handling | Low | Analysis trace | Done |
| F-11 | Long comments break mid-word; time line has loose ends | Low | Code read | Done |
| F-12 | Ten copy-pasted export handlers that have drifted | Low | Partly code read | Done |
| F-13 | ScrollIndicator override | Low | Code read | Done |
| F-14 | Row has no `clicked()` contract and no primary action | Low | Code read | Done |
| F-15 | Dead code | Low | Analysis trace | Done |
| F-16 | Missing `readonly` on platform flags | Low | Analysis trace | Done |
| F-17 | iOS: after a resume on a new tile-server port, the map keeps a style that points at the old port. **iOS test list also covers the FilterField Enter key (F-14).** | Medium | Code read | **Done**, tested on iOS Simulator |

"Code read" means I checked the decisive lines myself. "Analysis trace" means the finding rests on a traced reading of the project and Qt 6.12.1 sources that I did not repeat. The app itself was not launched for this review.

Four further points need a run to settle and are listed under [To verify](#to-verify). Points that were checked and found correct are under [Checked and cleared](#checked-and-cleared).

---

## Findings

### F-01 Long press selects the flight, release deselects it again — done

- **Where**: [FlightLogPage.qml:550-566](src/qml/pages/FlightLogPage.qml#L550-L566)
- **What happens**: Long-pressing a row enters selection mode with nothing selected. The header reads "Select flights" and the phone vibrates twice. Inside selection mode a long press does nothing.
- **Why**: The row has both `onClicked` (toggle when in selection mode) and a child `TapHandler.onLongPressed` (enter selection mode, then toggle). The `TapHandler` only takes a passive grab, and a `SwipeDelegate` suppresses `clicked` after a hold only when its own `pressAndHold` signal is connected. So the long press toggles the flight on, and the click on release toggles it off.
- **Evidence**: A standalone Qt Quick Test mirroring the delegate (see [Appendix](#appendix-reproducing-f-01)) ends with an empty selection after press, 1.1 s wait and release, for mouse and for touch.
- **Status**: Done. Fixed on 2026-11-27.
- **Fix**: The `TapHandler` is replaced by the delegate's own `onPressAndHold`. Once that signal is connected, the button marks the press as held and skips `clicked` on release, so there is one recogniser and no state to keep in sync.
  - The hold interval is the platform style hint: 800 ms in Qt 6.12.1, with no Android or iOS override. That is the same as the former `longPressThreshold: 0.8`.
  - A long press in selection mode toggles the row, the same as a tap.
- **Tested** in an offscreen Qt Quick Test mirroring the row (not in the app), with mouse and touch:
  - Long press outside selection mode: enters selection mode, flight selected, no click.
  - Tap in selection mode: toggles once per tap.
  - Long press in selection mode: toggles once.
  - Tap outside selection mode: click only, nothing selected.
  - Slow swipe lasting longer than 800 ms: swipe completes, no long press, no click.
- **Still open**: F-02 stays reachable by deselecting the last row or by filtering.

### F-02 Empty selection in selection mode exports the whole log — done

- **Where**: [FlightLogPage.qml:181-238](src/qml/pages/FlightLogPage.qml#L181-L238); comment at [61-65](src/qml/pages/FlightLogPage.qml#L61-L65)
- **What happens**: The four header export items ("Share/Export as ForeFlight CSV…", "… Flightlog JSON…", and the two Android "Save as…" items) pass `page.selectedUuids` and are enabled by `FlightLog.count > 0` only. With nothing selected they send every flight, including flights hidden by the filter, toast "Flight log shared" and leave selection mode.
- **How the state is reached**:
  - Formerly on every long press; that path is closed by the F-01 fix.
  - Deselecting the last selected row.
  - Typing a filter that hides the selected rows: the `Connections` at [66-83](src/qml/pages/FlightLogPage.qml#L66-L83) then empties the selection silently.
- **Why**: `flightsForUuids` returns all flights for an empty list ([FlightLog.cpp:658-662](src/flightlog/FlightLog.cpp#L658-L662)). The "Remove Selected Flights…" item at [310](src/qml/pages/FlightLogPage.qml#L310) guards this state correctly; the export items do not.
- **Also**: The comment at 61-65 says the export and remove actions always operate on the flights on screen. That is not true for export, in or out of selection mode.
- **Also**: A non-empty selection is exported in the order the flights were ticked, not in log order.
- **Status**: Done. Fixed on 2026-11-28.
- **Fix**:
  - A page property `hasActionTarget` (non-empty selection in selection mode, non-empty log otherwise) now enables the four export items and "Remove Selected Flights…" / "Clear Flight Log".
  - The comment now says that export and clear operate on the whole log, regardless of the filter, outside selection mode.
  - `flightsForUuids` walks the log and keeps the flights whose UUID is in the selection, so exports are in log order. This also replaces the quadratic lookup with a linear one.
- **Tested**: Build and `all_qmllint` with `-DFLIGHTLOG=ON`. Not run in the app.
- **Still open**: Should "Export" outside selection mode follow the filter? It currently exports the whole log, and the comment documents that.

### F-03 Row stays swiped open after "No" in the remove dialog — done

- **Where**: [FlightLogPage.qml:568-572](src/qml/pages/FlightLogPage.qml#L568-L572), empty handler at [811-812](src/qml/pages/FlightLogPage.qml#L811-L812)
- **What happens**: After a full swipe and "No", the row shows only the trash icon until the user swipes it back by hand. A tap on the stuck row does not emit `clicked`, so in selection mode it cannot be toggled.
- **Why**: `swipe.onCompleted` opens the dialog but never closes the swipe. `SwipeToDeleteDelegate` has no auto-close.
- **Evidence**: All three sibling pages call `iDel.swipe.close()` right after opening the dialog, e.g. [AircraftLibrary.qml:102-108](src/qml/pages/AircraftLibrary.qml#L102-L108) with the comment "Otherwise it stays, so return it to its normal position".
- **Status**: Done. Fixed on 2026-11-28.
- **Fix**: `swipe.onCompleted` calls `iDel.swipe.close()` right after opening the dialog, with the same comment as the sibling pages. Closing at once, rather than in `onRejected`, keeps the shared dialog free of a reference to a delegate that may be recycled while it is open.
- **Tested** on the Android emulator (API 36, x86_64, Debug build with `-DFLIGHTLOG=ON`), with three flights:
  - Full swipe, then "No": the row is back in its normal position while the dialog is still open, and stays there.
  - In selection mode, full swipe, then "No", then a tap on the row: the row is selected.
  - Full swipe, then "Yes": the flight is removed from the list and the database, the toast shows, and the row that moves up is not swiped.
  - No QML warnings in logcat.

### F-04 "Save as…" leaves selection mode before the save has a result — done

- **Where**: [FlightLogPage.qml:224-225](src/qml/pages/FlightLogPage.qml#L224-L225), [240-241](src/qml/pages/FlightLogPage.qml#L240-L241)
- **What happens**: On Android, cancelling the system file dialog or a write failure loses the selection, which then has to be rebuilt. The Share handlers on the same page keep the selection on abort and on error.
- **Why**: `FileExchange.saveContent` returns `void` and is asynchronous on Android; the result arrives through `saveContentResult` ([FileExchange_Abstract.h:126-140](src/platform/FileExchange_Abstract.h#L126-L140)). The page calls `exitSelectionMode()` on the next line. The only consumer of the result is `ImportManager.qml`, which knows nothing about the page.
- **Status**: Done. Fixed on 2026-11-28.
- **Fix**: The two header "Save as…" items set `page.savePending` and no longer call `exitSelectionMode()`. A page-level `Connections` on `FileExchange.saveContentResult` clears the flag and leaves selection mode only for an empty (success) result. Abort and errors keep the selection. `ImportManager.qml` still shows the toast or error dialog.
  - The flag is set before `saveContent()`, because two errors are emitted synchronously from inside it.
  - The flag keeps the page from reacting to saves started elsewhere in the app; the signal is shared.
  - The per-flight "Save as…" items are unchanged: their menu is hidden in selection mode.
- **Tested** on the Android emulator (API 36, x86_64, Debug build with `-DFLIGHTLOG=ON`), with two of three flights selected:
  - "Save as Flightlog JSON…", then Back in the system file dialog: toast "Aborted", both flights still selected.
  - "Save as ForeFlight CSV…", then Save: toast "File saved", selection mode ends. The file holds the two selected flights in log order, not in the order they were ticked (confirms the F-02 change).
  - No QML warnings in logcat.
  - Not tested: the synchronous error paths ("Another file save operation is already in progress", "Unable to open the system file dialog"); they cannot be triggered from the UI.

### F-05 System Back pops the page in selection mode — done

- **Where**: [FlightLogPage.qml:100-107](src/qml/pages/FlightLogPage.qml#L100-L107)
- **What happens**: The header arrow leaves selection mode. The Android back key or gesture closes the page instead and discards the selection. Escape on desktop does not leave selection mode either.
- **Why**: [main.qml:917-930](src/qml/main.qml#L917-L930) pops the StackView unconditionally, and this page has no `Keys` handler.
- **Tried, does not work** (2026-11-28): a page-level `Keys.onReleased` that accepts Back and Escape in selection mode. On the Android emulator (API 36, back gesture), Back in selection mode still popped the page.
  - **Cause**: the page never has active focus when it was opened from the drawer. `StackView` focuses the pushed page, but the drawer, closing right after, restores focus to the item that had it before it opened: the drawer button on the map page. Back then travels map page → StackView, and the handler in `main.qml` pops. Temporary logging showed `activeFocusItem` = `MapButton` and no call of the page handler.
  - The same applies to every page opened from the drawer, including the WebView back handling in [Manual.qml:113](src/qml/pages/Manual.qml#L113).
  - Side finding: `adb shell input keyevent 4` reaches `MobileAdaptor.onBackInvoked` twice on API 36 (pop, then quit at depth 1). The back gesture and the 3-button navigation bar deliver once. Test Back with those, not with `input keyevent`.
- **Status**: Done. Fixed on 2026-11-28.
- **Fix**: A page hook instead of a page key handler.
  - `FlightLogPage` defines `function handleBack(): bool`. In selection mode it leaves selection mode and returns true; otherwise it returns false.
  - `main.qml` asks the current page first, through `stackView.currentPageHandlesBack()`: in the StackView's `Keys.onReleased` for Back and Escape, and in the Android `onClosing` fallback. It pops only if the page did not handle the key. Escape never pops.
  - This works wherever focus is, so it also answers the question below for this page.
- **Tested** on the Android emulator (API 36, x86_64, Debug build with `-DFLIGHTLOG=ON`), with the back gesture:
  - Selection mode, Back: selection mode ends, the page stays. Back again: back to the map, the app keeps running.
  - Selection mode with the filter field focused and the keyboard open: the first Back closes the keyboard and keeps the selection; the second leaves selection mode.
  - Settings page (no hook), Back: back to the map.
  - No QML warnings in logcat.
  - **Tested on macOS** (2026-11-29; offscreen, Qt test-mode data, three flights, real key and mouse events): with the map focused, as after closing the drawer, open the page, long-press a row (selection mode, one row selected), Escape → selection mode ends, the page stays. Same with the filter field focused, and after closing the flight editor with Escape. A second Escape outside selection mode does nothing.
- **Still open**: [Manual.qml:113](src/qml/pages/Manual.qml#L113) has the same focus problem for its WebView "go back" and could move to `handleBack()`.
- **To discuss**: The `onClosing` fallback in `main.qml` bypasses page-level key handlers when the window rather than the StackView has focus. Is a page-level "can go back" hook worth adding for both paths?

### F-06 Success toasts are unconditional although the operations can fail — done

- **Where**: [790-793](src/qml/pages/FlightLogPage.qml#L790-L793), [807-810](src/qml/pages/FlightLogPage.qml#L807-L810), [822-825](src/qml/pages/FlightLogPage.qml#L822-L825), [835-839](src/qml/pages/FlightLogPage.qml#L835-L839), [863-867](src/qml/pages/FlightLogPage.qml#L863-L867), [875-878](src/qml/pages/FlightLogPage.qml#L875-L878)
- **What happens**: When a storage write fails, the user sees "Flights removed" (or "Flight added", "Flight updated", "Track deleted", "Flight log cleared") together with the app-wide error dialog, while the list is unchanged. For the multi-remove the selection is discarded as well. "Show on Map" does nothing, with no feedback, when the track file is unreadable.
- **Why**: The mutating invokables are `void` and return early on failure, e.g. [FlightLog.cpp:369-371](src/flightlog/FlightLog.cpp#L369-L371). `addFlight` also returns silently on a duplicate UUID.
- **Status**: Done. Fixed on 2026-11-28.
- **Fix**:
  - `addFlight`, `removeFlight`, `removeFlights`, `clearFlights`, `updateFlight`, `removeTrack` and `showTrack` return `bool`: true if the change was made (for `showTrack`: the track is displayed). Storage failures still emit `saveError()`, so `main.qml` keeps showing the error dialog with the reason; a `bool` is enough for the page.
  - The page toasts, and leaves selection mode after a multi-remove, only on true. On failure the selection is kept.
  - "Show on Map" toasts "Track data could not be read." on false, the string the per-flight "Save to IGC…" already uses.
  - Not `[[nodiscard]]`: `DemoRunner` and the flight detector call `addFlight()` and ignore the result.
- **Tested** on the Android emulator (API 36, x86_64, Debug build with `-DFLIGHTLOG=ON`). Storage failures were provoked by making the app's `files` directory read-only (`chmod 555`), so that SQLite cannot create its journal:
  - Swipe-remove, "Remove Selected Flights…", "Clear Flight Log", "Delete IGC Track…", editing a flight, "Add Flight": each shows the error dialog and no success toast; the list, the track file and (for the multi-remove) the selection are unchanged.
  - Editing without changes succeeds and toasts "Flight updated" even with the directory read-only: SQLite does not write a page whose content is unchanged. The stored flight matches the list, so the toast is correct.
  - Writable again: "Flight removed" and "Track deleted" are toasted, the track file is deleted.
  - "Show on Map" with the track file unreadable (`chmod 000`): toast "Track data could not be read."; with it readable: the track is shown, no toast.
  - No QML warnings in logcat.
- **Side findings**: all three fixed on 2026-11-28, see the next section.

### F-06a Side findings of F-06 — done

- **Status**: Done. Fixed on 2026-11-28.
- **Error dialog text** ([main.qml:1127](src/qml/main.qml#L1127)). The dialog said "Recent changes will be lost when the app closes" for every flight log error, which was not true for any of them.
  - The code that knows what happened now writes the whole message. The dialog keeps its title "Flight log error" and shows only the message.
  - [FlightLogStorage.cpp](src/flightlog/FlightLogStorage.cpp): the write operations (`upsert`, `upsertMany`, `remove`, `removeMany`, `removeAll`) report through a new `reportWriteError()`: "The change could not be saved, so the flight log was not changed. Reason: …". When the database cannot be opened: "The flight log could not be opened. Changes to the flight log cannot be saved." When it cannot be read: "The flight log could not be read." The message on a reset of a damaged file is unchanged.
  - [FlightLog.cpp](src/flightlog/FlightLog.cpp): the track error says "The GPS track of the flight from %1 could not be saved. The flight is in the log without a track."
  - The docs of `saveError()` in both classes say that the message can be shown as it is.
- **Editor closes on failure** ([FlightLogEntryEditor.qml](src/qml/dialogs/FlightLogEntryEditor.qml)).
  - OK now has the apply role (`DialogButtonBox.ApplyRole`): it emits `applied()` and leaves the dialog open. The page's `onApplied` handlers save the flight and call `accept()` only on success. On failure the dialog stays open with the user's input, so the user can try again or cancel.
  - A retry of "Add Flight" works because the failed add never entered the list, so the flight's UUID is still free.
  - The haptic feedback of `CenteringDialog` now comes on a successful save, not on the tap.
- **Takeoff that cannot be saved** ([FlightLog.cpp](src/flightlog/FlightLog.cpp), `onTakeoffDetected` / `onLandingDetected`).
  - At takeoff, FlightLog also keeps a copy of the new flight (`m_takeoffFlight`). At landing, if the flight in progress is not in the list and the copy's UUID is `m_currentFlightUuid`, the landing completes the copy and tries `addFlight()` again. If storage works by then, the whole flight is saved.
  - The landing now saves first and updates the list second, like the other operations. Before, it replaced the list entry first and ignored a failed save; this was the one case where the old dialog text was true.
  - `m_recorder->clearTrack()` now runs for every flight in progress. Before, a flight missing from the list skipped it, and the recorded track was carried into the next flight.
  - If the save at landing fails, the list entry keeps its takeoff data, the error dialog appears, and the landing notification still shows the time. The IGC file stays on disk without a reference.
- **Tested** on the Android emulator (API 36, x86_64, Debug build with `-DFLIGHTLOG=ON`). Storage failures were provoked with `chmod 555` on the app's `files` directory, as for F-06. Takeoffs were simulated with `adb emu geo fix` at Georgetown Exec (KGTU, "USA South" map): first a fix on the ground at 70 kn, then fixes climbing more than 200 ft.
  - Edit a flight, read-only, OK: the editor stays open with the input ("KEDC" as arrival), and the error dialog with the new text is on top. Writable again, OK: the editor closes, "Flight updated" is toasted, the change is stored.
  - Add Flight, the same: the editor stays open on failure; after the retry, "Flight added", and the flight is in the database.
  - Takeoff while read-only: the error dialog appears and the flight is not in the list. Writable again, "End Flight": the complete flight (departure, takeoff 09:16:57, landing, GPS track) is in the list and the database, and the IGC file exists.
  - Takeoff while writable, landing while read-only: the error dialog appears, the list entry and the database keep the takeoff data only, and the IGC file remains in `tracks/`.
  - No QML warnings in logcat.

### F-07 "Show live flight trace" shows off while the map still draws the trace — done

- **Where**: [FlightLogPage.qml:166-175](src/qml/pages/FlightLogPage.qml#L166-L175)
- **What happens**: In flight with recording on and the trace shown, unticking "Record GPS track" turns the third item unchecked and disabled. The map keeps drawing the frozen partial trace until landing, and the user cannot hide it: the item is disabled, and "Hide Track from Map" only applies to saved tracks.
- **Why**: The menu models a chain (detection → recording → live trace) through `enabled` and `checked`. C++ implements only the first link: `displayedTrackPath()` tests `showCurrentFlightTrace()` alone ([FlightLog.cpp:776-790](src/flightlog/FlightLog.cpp#L776-L790)), and `setTrackRecording` only writes the setting ([FlightLog.cpp:271-278](src/flightlog/FlightLog.cpp#L271-L278)).
- **To discuss**: Which side should be authoritative? Either C++ honours the chain (no live path while recording is off, or the in-memory track is discarded when recording is switched off), or the menu item depends only on what C++ actually tests.
- **Status**: Done. Fixed on 2026-11-28.
- **Fix**: C++ follows the menu's chain.
  - `displayedTrackPath()` returns the live track only if `trackRecording() && showCurrentFlightTrace()`. A saved track selected with "Show on Map" is not affected.
  - The forwarded `trackRecordingChanged` also emits `displayedTrackPathChanged()`, so the map updates when recording is switched.
  - The in-memory track is kept, not discarded: a mis-tap in flight is undone by ticking recording again. As before, the track is saved at landing only if recording is on then. If recording was off for part of the flight, the saved track jumps straight across that stretch; the IGC points carry timestamps.
  - The detection link needed no change: switching detection off already clears the track.
  - The menu in `FlightLogPage.qml` is unchanged; its `checked` and `enabled` states now match what C++ shows.
- **Tested** on the Android emulator (API 36, x86_64, Debug build with `-DFLIGHTLOG=ON`), with flights simulated by `adb emu geo fix` from KGTU as for F-06a:
  - In flight, unticking "Record GPS track": the menu shows recording off and the trace option disabled and unchecked; the trace disappears from the map and stays hidden while flying on.
  - Ticking it again: the earlier part of the trace reappears, and the trace continues from the current position.
  - Landing with recording on: the IGC file has the points before the pause and after it, none of the three positions flown while recording was off.
  - Landing with recording off: the flight is saved without a track, and no IGC file is written.
  - With recording off, "Show on Map" of a saved flight still draws its track.
  - No QML warnings in logcat.
- **Side finding** (fixed on 2026-11-28): closing the header ⋮ menu with the Android back gesture (`input swipe 2 y 500 y 250`) selects the flight row the gesture starts on and enters selection mode.
  - **Sequence**, from temporary logging on the emulator: the gesture's touch press reaches the row through the open menu (the menu is not modal), and the row reports `pressed`. Android cancels the touch about 20–30 ms later, and Qt removes the row's grab (`qt.pointer.grab`: row → null). The Back key closes the menu, so the page stays. About 800 ms after the press, the row emits `pressAndHold`, and `onPressAndHold` selects it. The row never emits `canceled`.
  - **Root cause: a Qt bug.** `QQuickSwipeDelegate::mouseUngrabEvent()` (qquickswipedelegate.cpp:1319 in Qt 6.12.1) overrides `QQuickControl::mouseUngrabEvent()`, which calls `handleUngrab()`. The override only calls `setPressed(false)`: it neither stops the press-and-hold timer nor emits `canceled()`. `QQuickAbstractButton::timerEvent()` then emits `pressAndHold()` without checking `pressed`. Every SwipeDelegate that loses its grab within the hold interval is affected; the touch cancel of the back gesture is one way to get there. No matching Qt bug report was found.
  - **Why only with the menu**: without it, the same stale `pressAndHold` happens too, but the Back key pops the page, which is gone by then. In selection mode the checkbox column moves the row away from the screen edge, so the edge press lands on the checkbox; not reproduced there.
  - **Fix**: `onPressAndHold` returns unless `iDel.pressed`, with a comment that names the Qt bug. A real long press is still pressed when the timer fires; the stale one is not, because the ungrab has called `setPressed(false)`.
  - **Tested** on the Android emulator: the back gesture over the row with the ⋮ menu open, three times, closes the menu and selects nothing. A real long press (`input swipe x y x y 1200`) still enters selection mode with the row selected, and the row stays selected after release (F-01). Taps in selection mode toggle the row. The back gesture over the row without a menu closes the page as before. No QML warnings in logcat.

### F-08 Detection is off by default, but the page behaves as if it were on — done

- **Where**: [FlightLogPage.qml:425-427](src/qml/pages/FlightLogPage.qml#L425-L427), [745-753](src/qml/pages/FlightLogPage.qml#L745-L753)
- **What happens**:
  - The empty-list text says flights "will be automatically recorded when takeoff and landing are detected". A first-time user is told flights will appear by themselves, and nothing on the page indicates that detection is off.
  - "Add Flight" prefills the arrival airfield "if not in flight", tested as `detectionState === Idle`. With detection off the detector is never fed and stays Idle, so adding a flight shortly after takeoff prefills the arrival with the departure field. The editor does not warn about it.
- **Why**: `autoFlightDetection` defaults to `false` ([GlobalSettings.cpp:82](src/GlobalSettings.cpp#L82)), and the detector is skipped while it is off ([FlightLog.cpp:1021-1027](src/flightlog/FlightLog.cpp#L1021-L1027)).
- **Proposed fix**: Make the empty-state text depend on the setting (say that detection can be switched on in the menu, or offer a button). For the prefill, also require `Navigator.flightStatus !== Navigator.Flight`; the reason given at the edit button for not using `flightStatus` does not apply to a prefill heuristic.
- **Status**: Done. Fixed on 2026-11-28.
- **Fix**:
  - The empty-list text depends on `GlobalSettings.autoFlightDetection`. While detection is off, it says to add flights with the button below, and that automatic recording can be turned on with "Automatic flight detection" in the menu at the top right. While it is on, the text is unchanged. Text only, no button: turning detection on asks for permissions, which belongs with the setting.
  - The proposed `Navigator.flightStatus` test does not work for the default setup: `flightStatus` is `Unknown` while the aircraft has no minimum speed ([Navigator.cpp:193-197](src/navigation/Navigator.cpp#L193-L197)), and none is configured by default. Instead, `FlightLog.currentAirfield()` (new) returns `nearestAirfield()` only if the detector is idle and the ground speed is unknown or below `AirplaneFlightDetector::takeoffSpeed()`: the aircraft's minimum speed, or 50 km/h. `takeoffSpeed()` is the former private `aircraftMinimumSpeed()`, now public and static. The "Add Flight" handler uses `currentAirfield()` for the arrival and, without a last arrival, for the departure.
- **Tested** on the Android emulator (API 36, x86_64, Debug build with `-DFLIGHTLOG=ON`), with no aircraft configured (no minimum speed) and an empty flight log:
  - Detection off: the new empty-list text. Turning detection on in the menu switches to the old text immediately.
  - Detection off, on the ground at KGTU (`geo fix`, 0 kn): "Add Flight" prefills departure and arrival with KGTU, as before.
  - Detection off, in the air near KGTU at 90 kn: departure and arrival stay empty (before: KGTU).
  - Detection on, in flight after a detected takeoff: the arrival stays empty.
  - No QML warnings in logcat.

### F-09 Hard-coded colours ignore the theme — done

- **Where**: [FlightLogPage.qml:343-347](src/qml/pages/FlightLogPage.qml#L343-L347), [482-488](src/qml/pages/FlightLogPage.qml#L482-L488)
- **What happens**:
  - The "has track" indicator is a plain `Image` of a black SVG at 0.55 opacity. In night mode it is black on a dark background.
  - The status line uses literal `#4CAF50` / `#2196F3` / `#FF9800` at 0.8 opacity and a fixed 14 px. On the light background the contrast is estimated at about 2.2:1 to 3.1:1 before the opacity reduction. This is the line a pilot reads in daylight.
- **Proposed fix**: Use the project's [Icon.qml](src/qml/items/Icon.qml), which tints with `Material.foreground`, for the indicator. Take the status colours from the Material palette, drop the extra opacity, and size the font relative to the control font as the rest of the page does.
- **Status**: Done. Fixed on 2026-11-28.
- **Fix**:
  - Status line: one Material palette colour per state, with a shade per theme. Light: Deep Orange 900 (takeoff phase), Green 800 (in flight), Blue 800 (landing phase); dark: Orange 300, Green 300, Blue 300. Contrast to the page background (`#FFFBFE` / `#1C1B1F`): 5.0–5.6:1 light, 7.7–9.9:1 dark; before, with the 0.8 opacity, 1.8–2.4:1 light and 4.0–5.5:1 dark. Plain Orange stays below 4.5:1 on white in every shade (900: 3.7:1), hence Deep Orange in the light theme.
  - `opacity: 0.8` and `font.pixelSize: 14` are removed: the line uses the app font, which follows the font-size setting. With the larger font the takeoff text no longer fits one line, so the label wraps (`wrapMode: Text.Wrap`); before, it ran over its margins to the screen edges.
  - Track indicator: `Icon` (tinted with `Material.foreground`) instead of a black `Image`, same size, `opacity: 0.6` like the secondary text of the row. Before, it measured 1.1:1 in night mode.
  - The page imports `QtQuick.Controls.Material`, like the other pages, for `Material.color()` and `Material.theme`.
- **Tested** on the Android emulator (API 36, x86_64, Debug build with `-DFLIGHTLOG=ON`), with flights simulated by `adb emu geo fix` from KGTU:
  - Day mode, font 14: the takeoff-phase, in-flight and landing-phase lines read clearly in deep orange, green and blue; the track icon of the new flight looks as before.
  - Night mode, font 20: the three lines in light orange, green and blue; the track icon is light grey (before: black on dark). The takeoff text wraps to two lines within the margins.
  - No QML warnings in logcat.

### F-10 Counted strings without plural handling — done

- **Where**: [122](src/qml/pages/FlightLogPage.qml#L122) ("%1 selected"), [288](src/qml/pages/FlightLogPage.qml#L288) ("%1 flight(s) imported"), [837](src/qml/pages/FlightLogPage.qml#L837) ("Flights removed")
- **What happens**: The strings inflect by count, and the shipped translations show the workarounds, e.g. "%1 Flug/Flüge importiert" in German and a Polish form that is wrong for 1 and for 2-4.
- **Proposed fix**: `qsTr("%n …", "", count)` with numerus translations. The import toast is duplicated in `ImportManager.qml` under a second context and should share one source.
- **To discuss**: There is no `%n` form anywhere in the project yet, so this would be the first use and needs numerus forms in all six languages.
- **Status**: Done. Fixed on 2026-11-28, together with the same problem elsewhere in the project.
- **Approach**: No `%n`. English has no `.ts` file, so `%n` would need a new `enroute_en.ts` with English numerus forms, and the translators would fill in numerus forms for the first time. Instead the strings are worded so that the count does not change the words:
  - With a number: label form ("Flights imported: 3"), which is correct for any count in all six languages.
  - Without a number: a singular and a plural string, chosen by the count. Without a numeral, every one of the six languages needs only these two forms.
- **Fix**:
  - [FlightLogPage.qml](src/qml/pages/FlightLogPage.qml): header "%1 selected" → "Selected: %1". Menu item, dialog title, dialog text and toast of the multi-remove: singular for one selected flight ("Remove Selected Flight…", "Remove Selected Flight?", "…the selected flight record…", "Flight removed"), plural otherwise. The toast takes the count before `removeFlights()`, since the selection loses removed flights.
  - "%1 flight(s) imported" was defined twice, in FlightLogPage.qml and [ImportManager.qml](src/qml/items/ImportManager.qml). Both now show `FlightLog.importedFlightsMessage(count)` (new, [FlightLog.cpp](src/flightlog/FlightLog.cpp)): "Flights imported: %1", or for 0 the existing "No new flights to import — already in the log". One source string in one context.
  - [VACLibrary.cpp:214](src/geomaps/VACLibrary.cpp#L214): "Only %1 out of %2 charts were successfully imported." → "Some charts could not be imported. Charts imported: %1 of %2." Also "TripKip" → "TripKit" there and in "No charts imported".
  - [Decoder.cpp](src/weather/Decoder.cpp): "… is %1 minutes." → "Duration of sunshine on the previous calendar day: %1 min"; "… is %1 inches" → "Largest hailstone size: %1 in" (the size can be a fraction); "Density altitude is %1 feet" → "Density altitude: %1 ft", as the app writes altitudes elsewhere.
  - Translator comments (`//:`) on "Selected: %1" and "Flights imported: %1".
  - Not changed: "Waypoints imported" ([ImportManager.qml:471](src/qml/items/ImportManager.qml#L471)); the number of imported waypoints is not known there, because the import can skip duplicates.
- **Checked and fine**: "cloud(s)" in Decoder.cpp (the report gives no number), "%1 min" / "%1:%2 h" in Clock.cpp (abbreviations), the day marker "+1 Sat 22 Nov" in FlightLogEntryEditor.qml, "Landings: %1" (label form), index numbers such as "Waypoint %1" or "Error in line %1", fixed counts such as "3 hours ago".
- **Translations**: the `.ts` files in enrouteText are not touched. A scratch `lupdate` run extracts all new strings, with the two translator comments; after the next real `lupdate` they are unfinished, and the old "%1 flight(s) imported" and "%1 selected" become obsolete.
- **Tested** on the Android emulator (API 36, x86_64, Debug build with `-DFLIGHTLOG=ON`), in English:
  - Import from the menu (Android file picker, then `ImportManager.qml`): a file with two new flights → "Flights imported: 2"; a file with one → "Flights imported: 1"; the first file again → "No new flights to import — already in the log".
  - One flight selected: "Selected: 1", "Remove Selected Flight…", "Remove Selected Flight?" with "…the selected flight record…", toast "Flight removed".
  - Two flights selected: "Selected: 2", "Remove Selected Flights…", the plural dialog, toast "Flights removed".
  - No QML warnings in logcat.
  - Not tested at runtime: the Decoder strings (rare METAR groups). The desktop import is tested, see F-12.

### F-11 Long comments break mid-word; time line has loose ends — done

- **Where**: [542-544](src/qml/pages/FlightLogPage.qml#L542-L544), [493-516](src/qml/pages/FlightLogPage.qml#L493-L516)
- **What happens**:
  - The summary line replaces every space with a no-break space, including in the free-text comment and pilot name. A field wider than the row (about 35-40 characters on a 360 px phone) has no break opportunity, so `Text.Wrap` breaks it at an arbitrary character. The label has no line cap, so a long comment adds unbounded lines.
  - A landing on an earlier UTC day than the takeoff (possible through JSON import) gets no marker; the editor shows "−1".
  - The comment "as the flight editor does" is inaccurate: the editor shows "+1", the list "⁺¹".
- **Proposed fix**: Apply the no-break treatment only to the short computed fields (callsign, duration, distance, landings), and cap the label with `maximumLineCount` plus `elide`.
- **To discuss**: Move both strings into `Flight`, next to `calculatedValues`, and use them from the page and the editor? That would also settle one day-offset notation.
- **Status**: Done. Fixed on 2026-11-28, in [FlightLogPage.qml](src/qml/pages/FlightLogPage.qml) only.
- **Fix**:
  - Summary line: only the short fields that the app computes (callsign, "Duration: …", "Distance: …", "Landings: …") get no-break spaces; pilot name and comment keep their spaces and wrap between words. Runs of white space in the free text, including line breaks from a JSON import, become one space. `maximumLineCount: 3` with `elide: Text.ElideRight`; the comment comes last, so it is the part that is cut off. The code comment describes this.
  - Time line: every day offset other than 0 is marked, "⁺¹" for a later and "⁻¹" (U+207B) for an earlier UTC day. The code comment no longer claims the editor uses the same notation; it says the editor shows the count with the date ("+1 Sat 22 Nov").
  - Not moved into `Flight`: the list shows only the landing in compact form, the editor marks four fields relative to the takeoff, with a long and a short form chosen by the available width, while the user types. A shared function would need parameters for all of that; the only common logic is the three-line day-offset computation.
- **Tested** on the Android emulator (API 36, x86_64, Debug build with `-DFLIGHTLOG=ON`), portrait, font 14, with flights imported from JSON:
  - A flight with callsign, three landings, a pilot name and a 200-character comment containing a line break: the row has three summary lines, wraps between words, and ends in "gusty cr…"; "Duration: 1:15", "Distance: 18 nm" and "Landings: 3" are not split.
  - A comment "Line one\nLine two" is shown as "Line one Line two" on one line.
  - Landing the next UTC day: "23:30 – 00:30⁺¹"; landing a day before the takeoff: "10:00 – 11:00⁻¹".
  - A short comment that does not fit one line ("Imported with landing before takeoff") wraps between words.
  - No QML warnings in logcat.
- **Side finding** (not fixed): a flight log JSON written on a single line (e.g. `json.dump()` without indentation) is not recognised as a flight log. `FileExchange_Abstract::processFileOpenRequest()` checks CUP waypoint files (MIME types `text/csv`, `text/plain`) before flight logs, and the import ends in "Error reading waypoints from file …". The same content with line breaks, as the app's own export writes it, is recognised. Not investigated further.

### F-12 Ten copy-pasted export handlers that have drifted — done

- **Where**: header menu [183-242](src/qml/pages/FlightLogPage.qml#L183-L242), row menu [624-701](src/qml/pages/FlightLogPage.qml#L624-L701), error dialog [777](src/qml/pages/FlightLogPage.qml#L777)
- **What happens**: The same block (export, empty check, share, abort check, error dialog, toast) appears ten times. Besides F-04, the copies differ or share these defects:
  - All pass `"text/*"`, which is not a MIME type. Sibling pages pass exact types such as `"application/geo+json"`.
  - Import failures appear in `shareErrorDialog` under the title "Error Sharing Data…".
  - `qsTr("FlightLog")` is the file-name stem, so exports get translated file names, and every single-flight IGC export gets the same generic name.
  - Three spellings of one term ("Flight Log", "Flightlog", "FlightLog"), and "Share to IGC…" next to "Share as …". Translators read "to IGC" as a destination ("Mit IGC teilen…").
  - "Clear Flight Log" lacks the ellipsis that its twin "Remove Selected Flights…" has.
  - Sentence case and Title Case mixed in the same menu.
- **Proposed fix**: One page-level function taking data, suffix, MIME type and success message, called from all ten places. Fix the strings in the same pass.
- **To discuss**: Which spelling, and Title Case or sentence case for menu entries? A fixed untranslated file-name stem, or a per-flight name built from date and airfields?
- **Status**: Done. Fixed on 2026-11-28.
- **Fix**:
  - One code path: `shareData(data, format, fileName, emptyText)` and `saveData(data, format, fileName, emptyText, exitSelectionOnSuccess)` on the page, with a table `exportFormats` for MIME type and suffix. Each of the ten menu entries keeps the line that produces the data and its success toast. `saveData` sets `savePending` (F-04) before `saveContent()`, and only for the header menu.
  - MIME types: `text/csv`, `application/json`, and `text/plain` for IGC (Qt knows no IGC type; IGC is plain ASCII), instead of `"text/*"`.
  - File names, translated as on the sibling pages: `qsTr("Flight Log")` for the header menu; for one flight the new `Flight::suggestedFilename()` ([Flight.cpp](src/flightlog/Flight.cpp)), "2026-11-25 KGTU-KEDC" from the takeoff date and the airfields, without the characters `/ \ : * ? " < > |`, falling back to "Flight".
  - Strings: "Flight Log JSON" everywhere (menu entries, file filter); "Share/Export/Save IGC Track…" instead of "… to IGC…", matching "Delete IGC Track…"; "Clear Flight Log…" with ellipsis. The error dialog (`errorDialog`, was `shareErrorDialog`) gets its title per use: "Error Sharing Data", "Error Exporting Data", "Error Saving Data", "Error Importing Data" (desktop import dialog); no ellipsis in the title.
  - Menu capitalisation, now stated in a comment at the header menu: actions in Title Case, the three checkable settings in sentence case; an ellipsis marks an action that opens a dialog or a file picker.
  - Follow-up, same day, at the user's request: the export entries are grouped in submenus, as in FlightRouteEditor and FlightRouteLibrary. Header and row menu each have "Share…" (desktop: "Export…") and "Save…" (Android only; removed elsewhere with `removeMenu()`, as on the sibling pages), with entries "… to ForeFlight CSV file", "… to Flight Log JSON file" and, in the row menu, "… to IGC file" (disabled without a track). The row menu shrinks from nine entries to five, the header menu from four export entries to two. Each submenu entry closes the outer menu first, as on the sibling pages. The capitalisation comment at the header menu now also covers submenu entries.
  - The row menu now sets `cascade: true`, like the header menu. Without it, the submenu replaces the menu and does not take the Android Back key: on the emulator, Back with the row's "Share…" submenu open closed the Flight Log page. With cascading, Back closes the submenu, a second Back the menu.
  - Tested on the emulator: both menus show "Share…" and "Save…"; header "Share…" → "… to Flight Log JSON file" shares "Flight Log.json" and closes both menus; row "Save…" → "… to IGC file" suggests "2026-11-21 FGHT.igc"; row "Share…" → "… to ForeFlight CSV file" shares "2026-11-21 FGHT.csv"; "… to IGC file" is disabled after the track is deleted; Back closes the cascading submenus one level at a time, in both menus. No QML warnings in logcat.
  - Side finding: the row menu of [FlightRouteLibrary.qml](src/qml/pages/FlightRouteLibrary.qml#L248) had the same non-cascading submenus. **Done (2026-11-28):** a search of all QML files found no other menu with submenus that lacks `cascade: true` (FlightRouteEditor, WaypointLibraryPage and the FlightLogPage header menu already cascade; the menus in dialogs, the drawer, MFM, MapSet and the other pages have no submenus, and no submenus are added at run time). `cptMenu` in FlightRouteLibrary now sets `cascade: true`. Emulator test with a temporary route: without the fix, Back with "Share…" open closed the library and returned to the map; with it, Back closes the submenu, then the menu, then the page. Share → "… to GeoJSON file" opens the share sheet and closes both menus; "Open in Other App…" → "… in GeoJSON format" closes both menus too; "Save…" behaves like "Share…". No QML warnings.
  - Side finding: the app cache on the emulator held 23 files `enroute flight navigation.XXXXXX`, about 26 KB each, one per launch. (An earlier count of 53 included other entries of the cache folder.) They are the map style files from `QTemporaryFile` in [GeoMapProvider.cpp](src/geomaps/GeoMapProvider.cpp), which is deleted only when GeoMapProvider is destroyed. Android usually kills the app without running destructors, so they piled up. **Done (2026-11-28):** the style files now live in `<CacheLocation>/mapStyles/` (template `style.XXXXXX.json`). The GeoMapProvider constructor empties that directory and, on Android only, removes the leftovers of earlier versions from the temp directory (`<applicationName>.??????`). Also fixed: when the tile server changed its URL (iOS, after resuming with the old port taken), the handler emitted `styleFileURLChanged()` without deleting the style file, so the map kept a style that pointed at the old port; it now deletes the file first (not testable on Android or desktop). Emulator test: the first start removed all 23 leftovers and wrote one style file; switching night mode on and off replaced it each time (always exactly one file; the map turned dark and back); after a force-stop the file stayed, and the next start replaced it with a single new one. The map showed after each start; no app warnings in the log.
  - Side finding: the cache folder also held 27 empty socket files `localhost.enroute-tiles-<pid>`. The tile server's socket name contained the process ID, so `QLocalServer::removeServer()` at start-up only removed a socket of the same PID, and every killed app left its socket behind. **Done (2026-11-28):** the socket name is now the fixed `localhost.enroute-tiles` ([TileServer.h](src/geomaps/TileServer.h)); Android runs an app in a single process, so there are no parallel instances to keep apart, and the existing `removeServer()` call now removes the socket of a killed run. The TileServer constructor also removes the leftovers of earlier versions (`localhost.enroute-tiles-*`, listed with `QDir::System`, as sockets are not regular files). The name still starts with `localhost.`, which the proxy-crash fix needs. Emulator test: the first start removed all 27 leftovers and left one socket `localhost.enroute-tiles`; after a force-stop the socket file stayed, and the next start replaced it (socket created one second after the new process started) and served the map; zooming in loaded new detail tiles; night mode on and off worked. No tile-server warnings in the log.
- **Tested** on the Android emulator (API 36, x86_64, Debug build with `-DFLIGHTLOG=ON`), with the flight FGHT and a test IGC track attached to it:
  - Header and row menu show the new texts.
  - Header "Share as ForeFlight CSV…": share sheet with "Flight Log.csv". Row "Share IGC Track…": share sheet with "2026-11-21 FGHT.igc"; it lists more targets (Chrome, Messages, Bluetooth) than the CSV share (Quick Share, Drive, Gmail), consistent with `text/plain` versus `text/csv`. The type in the intent itself was not logged.
  - Row "Save as Flight Log JSON…": the create-file dialog suggests "2026-11-21 FGHT.json" with the JSON icon; the saved file holds the export.
  - Header "Save as ForeFlight CSV…" in selection mode: suggests "Flight Log.csv"; after saving, the page leaves selection mode; after cancelling, it stays in selection mode (F-04).
  - "Share IGC Track…" with the track file unreadable (`chmod 000`): dialog "Error Sharing Data" / "Track data could not be read.".
  - No QML warnings in logcat.
  - **Tested on macOS** (2026-11-29; offscreen, Qt test-mode data): export via `shareData()` with the Qt file dialog — cancel shows no error; a read-only folder gives "Error Exporting Data" with file name and reason; empty data gives the same title; JSON and CSV files are written. Import through the FileDialog's `accepted()` handler (the native macOS panel itself cannot be scripted): a broken file gives "Error Importing Data"; flights already in the log are not added again; removed flights come back, also from a path with spaces and umlauts.
- **Note**: `FileExchange_Android::contentToTempFile()` applies `QString::arg()` to the file name. A "%1" in a free-text airfield name would be replaced by a timestamp in the shared file name. Pre-existing, and harmless otherwise.

### F-13 ScrollIndicator override — done

- **Where**: [FlightLogPage.qml:410](src/qml/pages/FlightLogPage.qml#L410)
- **What happens**: The line replaces the indicator that `DecoratedListView` installs with `visible: !isDesktop`. On desktop the list shows both the scrollbar and a touch-style indicator.
- **Evidence**: [DecoratedListView.qml:158-167](src/qml/items/DecoratedListView.qml#L158-L167): "lists using DecoratedListView should NOT set their own".
- **Proposed fix**: Delete the line.
- **Done (2026-11-28)**: the line is deleted (it had moved to line 519). Test: offscreen desktop run with isolated data folders, 40 flights and a temporary QML driver hook in `main.cpp` (removed afterwards); the driver opened the page, flicked the list and listed the list's scroll children. Before: the ScrollBar (x 1326, 16 px) and the page's ScrollIndicator (x 1334, 8 px) were both visible and active while flicking; the screenshot showed a darker strip inside the scrollbar handle. DecoratedListView's own indicator was detached (x 0, invisible). After: only the ScrollBar is visible; DecoratedListView's indicator is attached but hidden on desktop; the strip is gone. The touch side was not run: `isDesktop` is read-only, and on Android/iOS the page now uses DecoratedListView's indicator as all other pages do. Build and `all_qmllint` clean.

### F-14 Row has no `clicked()` contract and no primary action — done

- **Where**: [434-440](src/qml/pages/FlightLogPage.qml#L434-L440), [550-555](src/qml/pages/FlightLogPage.qml#L550-L555)
- **What happens**: Outside selection mode a tap on a row vibrates and does nothing. The delegate root does not expose `signal clicked()` as the sibling delegates do, so Return/Enter in `DecoratedListView` and Return in the filter field are silent no-ops on this page.
- **To discuss**: Should a tap open the editor (under the same condition as the edit button)? If not, drop the vibration for the no-op.
- **Done (2026-11-28)**: a tap opens the editor, like the pencil button. New page property `canEditFlights` (detector idle; the comment explaining why moved there from the edit button) and function `editFlight(flight)`, used by both the pencil button and the row. Row tap: in selection mode toggle the selection (as before); otherwise open the editor if `canEditFlights`; otherwise (flight being recorded) do nothing and do not vibrate. The row root has `signal clicked()` / `onClicked: iDel.clicked()` as in FlightRouteLibrary, and the filter field has `listView: flightList`. The pencil button stays.
- **Emulator test**: tap on a row opens "Edit Flight" with that flight; in selection mode taps toggle the selection and open no editor; with detection on and the detector in flight (fake GPS at 90 kn), the pencil buttons are hidden and taps on both rows do nothing; after "End Flight" the pencil buttons return and a tap opens the editor again. No QML warnings. Database, settings, notification permission and tracks restored afterwards.
- **Desktop keyboard test** (offscreen, isolated data, three flights, temporary driver hook in `main.cpp` that sends real key events; removed afterwards): Return in the filter with "EDNY" opens the editor for EDNY → EDTF; Return on the highlighted row 1 opens EDDS → EDTF; Down then Enter opens row 2 (EDNY → EDTF); with "ZZZZ" (no match) Return does nothing.
- **Side finding**: on Android, Enter on the on-screen keyboard in a filter field did not trigger `FilterField.onAccepted`, on any page (Weather too), so "Return opens the first match" worked with a hardware keyboard only. Cause (confirmed with temporary logging): with the default Enter key type, Qt on Android switches a text field to "Next" whenever a tab-focusable item follows below (`QQuickTextInput::inputMethodQuery`, QTBUG-61652), and `QtInputConnection.sendKeyEvent()` then turns Enter into Tab. The field lost focus to the next control (on this page, the first row's pencil button). **Done (2026-11-28):** [FilterField.qml](src/qml/items/FilterField.qml) sets `EnterKey.type: filterField.listView !== null ? Qt.EnterKeyGo : Qt.EnterKeyDone`, with a comment. Emulator test, tapping the keyboard's own action key: Weather "KGTU" shows "Go" and opens the station's weather; Flight Log "FGHT" shows "Go" and opens the editor; in the editor, Departure still shows "Next" and moves to Arrival; the Maps filter in Map and Data Library (no `listView`) shows "Done", closes the keyboard and neither moves focus nor starts a download. No QML warnings. Observation: when the opened dialog closes, focus returns to the filter field and the keyboard reappears (standard popup focus restore). Not tested: iOS (the type sets the Return key label there); **the iOS test is listed under F-17, item 4**.

### F-15 Dead code — done

- Four empty `onRejected` handlers: [794](src/qml/pages/FlightLogPage.qml#L794), [811](src/qml/pages/FlightLogPage.qml#L811), [840](src/qml/pages/FlightLogPage.qml#L840), [854](src/qml/pages/FlightLogPage.qml#L854). `clearDialog` has none, which shows they are not needed.
- Ids never referenced: `lbl`, `backButton`, `detectionStatusLabel`, `editButton`, `cptMenuButton`.
- `cascade: true` on a menu without submenus ([143](src/qml/pages/FlightLogPage.qml#L143)).
- **Done (2026-11-28)**: removed the four empty `onRejected` handlers (`removeTrackDialog`, `removeDialog`, `removeSelectedDialog`, `endFlightDialog`; CenteringDialog's own `onRejected` still vibrates, as both handlers run) and the five unused ids (`backButton`, `lbl`, `detectionStatusLabel`, `editButton`, `cptMenuButton`); 18 lines removed, none added. The `onRejected` of the file dialog stays: that dialog is no CenteringDialog and needs its own vibration. The `cascade: true` point was resolved by F-12: the header menu now has submenus and needs it. Sibling pages with similar unused ids were not touched.
- **Test**: build and `all_qmllint` clean. Emulator: swipe → "Remove Flight?" → No: dialog closes, row back in place, flight kept; selection mode → "Remove Selected Flight…" → No: dialog closes, selection mode and selection kept; pencil button opens the editor; ⋮ opens the row menu. No QML warnings; database unchanged; in the settings only the map position the app saves at each start changed.

### F-16 Missing `readonly` on platform flags — done

- **Where**: [FlightLogPage.qml:37-39](src/qml/pages/FlightLogPage.qml#L37-L39)
- `isAndroid`, `isIos` and `isAndroidOrIos` are bound once and never assigned. The sibling pages carry the same non-readonly pattern, so this is a codebase-wide nit rather than a defect of this page.
- **Done (2026-11-29)**: the flags now live once in the [Global](src/qml/items/Global.qml) singleton, as `readonly` properties `isAndroid`, `isIos`, `isAndroidOrIos` and `isDesktop`. The five pages that declared their own copies (FlightLogPage, FlightRouteLibrary, FlightRouteEditor, WaypointLibraryPage, DataManagerPage) lost their declarations and use `Global.isAndroid` etc. [DecoratedListView](src/qml/items/DecoratedListView.qml) keeps its read-only `isDesktop` property, now bound to `Global.isDesktop`. Not changed: the inline `Qt.platform.os` comparisons elsewhere (main.qml, WaypointEditor, Global's own `openManual()` and others); they could move to the flags in a separate, mechanical step.
- **Test**: build and `all_qmllint` clean. Emulator: Flight Log header and row menus show "Share…" and "Save…" (the `Global.isAndroid` removal of "Save…" did not trigger); row "Share…" → "… to ForeFlight CSV file" opens the share sheet with "2026-11-21 FGHT.csv"; the route editor and the waypoint library show "Save…"; "Import…" in the route library and in the Map and Data Library opens the Android file picker (the `Global.isAndroid` branch). No QML warnings in the app's log. Not tested at run time: desktop and iOS; there the flags are false and the code paths are unchanged. The share toast was not captured (it expired behind the share sheet).
- **Side finding**: `openManual()` in [Global.qml](src/qml/items/Global.qml) tested `Qt.application.version < "6.7.0"`. That is the app's version (3.5.16), not Qt's; as a string comparison it was always true, also when the line came in (June 2024, app 2.x), so on Android the manual always opened in the in-app viewer. Read as a Qt-version test it would always be false, since the project requires Qt 6.9. **Done (2026-11-29):** the test is now `global.isAndroidOrIos`, which keeps the shipped behaviour: Android and iOS use the in-app viewer (Manual.qml), as does "Read manual" in the main menu; the desktop uses the external browser. The comment above the function says so. Test: build and `all_qmllint` clean. Emulator: the Settings help button opens the in-app manual at "Settings"; Back returns to Settings; "Connect to a traffic receiver…" opens it at "Sense and Avoid"; the app stays in front throughout. No QML warnings. Desktop not run (path unchanged; it would open the real browser).

### F-17 iOS: after a resume on a new tile-server port, the map keeps a style that points at the old port — done, tested on iOS Simulator

Found on 2026-11-28 while fixing the leftover style files (side finding under F-12). The finding is not in FlightLogPage.qml.

- **Where**: [GeoMapProvider.cpp:97](src/geomaps/GeoMapProvider.cpp#L97) (handler), [TileServer.cpp:281-313](src/geomaps/TileServer.cpp#L281-L313) (`TileServer::restart()`), [MFM.qml:105](src/qml/items/MFM.qml#L105) (`maplibre.map.styles` bound to `GeoMapProvider.styleFileURL`).
- **What happens**:
  1. On iOS the tile server listens on TCP at `127.0.0.1:<port>`. When the app returns from suspension, `TileServer::restart()` reopens the server on the same port. If that port is taken, it picks a new one and emits `serverUrlChanged()`.
  2. The map style file contains the server URL with the port. The handler in GeoMapProvider emitted `styleFileURLChanged()`, but did not delete the current style file.
  3. So `styleFileURL()` returned the same file, under the same name, still holding the old port. The QML binding received an unchanged string, and the map did not reload.
  4. Expected effect: the base map (and terrain) stay blank, or stop loading new tiles, until the style is regenerated for another reason (night mode, map update) or the app restarts. The aviation layers do not depend on the tile server and should still show.
- **Evidence**: code read only. Not reproduced: the port change only happens on iOS, and only if another process takes the port during suspension. I could not test on iOS.
- **Fix (applied 2026-11-28)**: the handler deletes the style file first, as the night-mode handler does: `[this]() {delete m_styleFile; emit styleFileURLChanged();}`. The next `styleFileURL()` call then writes a new file with the new port, under a new name, so the map reloads its style. The same mechanism was tested on Android for night mode.
- **To test on macOS / iOS**:
  1. **macOS desktop build** (same code, no restart): the map shows; the style file is in `~/Library/Caches/<organisation>/<application>/mapStyles/`, one file at a time; switching night mode replaces it.
  2. **iOS, forced port change**: add a temporary debug change to `TileServer::restart()` that always calls `listen()` without a port and sets `serverPortChanged = true`. Start the app, send it to the background long enough to be suspended, return. Expected: the base map still shows, and zooming in loads new tiles. To see the original problem, also revert the GeoMapProvider handler to `[this]() {emit styleFileURLChanged();}`: the base map should then stop loading tiles after the resume. Remove the debug change afterwards.
  3. **iOS, normal resume** (no debug change): suspend and resume a few times; the base map keeps loading tiles.
  4. **iOS, Enter key in filter fields** (not part of F-17, but iOS-only and still open; from the side finding under F-14, `EnterKey.type` in [FilterField.qml](src/qml/items/FilterField.qml), tested on Android only):
     - Weather: type "KGTU" in the filter. The keyboard's Return key should read "Go"; tapping it opens the station's weather.
     - Flight Log: type part of an airfield code. Return reads "Go" and opens the flight editor for the first match.
     - Map and Data Library, Maps tab: type "Ken". Return reads "Done" and only closes the keyboard; no download starts.
     - Flight editor: Departure → Return still moves on (or closes the keyboard) as before the change.
     - FilterField inherits the iOS input-method event filter of TextInputField (QTBUG-80790); check that it does not swallow Return. If Return does nothing on iOS, compare with a build without the `EnterKey.type` line to see whether the line or the filter is at fault.
- **Tested (2026-11-29)**: iOS Simulator (iPhone 18 Pro, Qt 6.12.1, Debug, `-DFLIGHTLOG=ON`) with the installed Germany/France maps, and the macOS desktop. Temporary in-app harness (removed afterwards); suspension by bringing Settings to the front for 25 s (application state Suspended, then Active), then the map moved to a new place.
  1. macOS, real launch: the map shows; one file in `~/Library/Caches/<org>/<app>/mapStyles/`; night mode on and off each replace it (new name, old file gone); the folder is empty after quitting.
  2. iOS, forced port change: each resume gives a new port and a new style file; only one file remains; the base map loads at the new place. With the old handler, the style keeps the old port after the resume, and the aviation layers (airspaces, airfields) disappear; the base map showed only where MapLibre had cached tiles. So the symptom differs from step 4 of the description, and the fix is confirmed.
  3. iOS, normal resume, three times: port and style file unchanged, the base map loads at each new place.
  4. iOS, Enter key (via `insertText:` on the first responder, which is what UIKit does when the key is tapped): Weather "L" + Return (key shows →, "Go") opens the METAR dialog of the first station; Flight Log "EDN" + Return opens the editor for EDNY; Maps tab "Ken" + Return (key shows ✓, "Done") closes the keyboard, no download. Flight editor: Return (›, "Next") moves Departure → Arrival → Off-block, typing "1150" advances to Takeoff, Return moves on to On-block, whose key is ✓ and closes the keyboard. The focused field always stayed above the keyboard. The input-method filter of TextInputField does not swallow Return.
  5. iOS, first start: the map shows; the style file is in `Library/Caches/<org>/<app>/mapStyles/`.
- **Side finding (iOS)**: the editor's time fields bring up the full letter keyboard with word suggestions. Qt's iOS plugin ignores `Qt.ImhTime` (qiostextresponder.mm maps only Url, Email, Digits, Dialable, Latin, PreferNumbers/FormattedNumbers, DecimalNumbers). `Qt.ImhPreferNumbers` would give the numbers-and-punctuation keyboard (digits, colon, Return); `Qt.ImhNoPredictiveText` would drop the suggestions. **Fixed (2026-11-29)**: new `Global.timeInputHint` in [Global.qml](src/qml/items/Global.qml), used by the editor's TimeField: `ImhTime | ImhPreferNumbers | ImhNoPredictiveText` on iOS, `ImhTime | ImhNoPredictiveText` elsewhere. Not on Android, because Qt's Android plugin (QtEditText.java) checks ImhPreferNumbers before ImhTime and would give a number pad without a colon; ImhNoPredictiveText has no effect on Android's date/time input type. Simulator: the time fields now show the numbers-and-punctuation keyboard with colon, Next (›) and Done (✓), no suggestion bar; typing "1150" still advances, Return still moves on. `all_qmllint` clean, smoke test passes.
- **Related iOS notes**:
  - The style files now live in `<CacheLocation>/mapStyles/` on all platforms, and the directory is emptied at each start. On iOS this is `Library/Caches` inside the app container; check that the map shows on the first start.
  - Style files left by earlier versions in the iOS temporary directory are not removed (that clean-up is Android-only). iOS purges the temporary directory itself, so this needs no action.

---

## To verify

These were suspicions that needed a run to settle. All four were run on 2026-11-29.

| ID | Suspicion | Result |
|----|-----------|--------|
| V-01 | The per-row menu is a large part of each delegate and may cost frames while flicking a long log. | **Confirmed, fixed.** The menu made up about 85 % of the delegate's creation cost; it is now created on first use. |
| V-02 | The status label can neither wrap nor elide; French and Italian "Takeoff detected…" may not fit at 360 px. | **Settled.** The label wraps (`wrapMode: Text.Wrap`, added 2026-11-28); the French text fits on one line at 360 dp. |
| V-03 | `"text/*"` goes unchanged into the Android create-document intent used by "Save…". | **Partly confirmed, fixed.** "Save…" passes concrete types (F-12); CSV and JSON kept their names, but IGC files got a `.txt` suffix. Android now derives the type from the suffix. |
| V-04 | Status label, End Flight button and filter field leave about 40 px for the list on a 360 px-high landscape phone in flight. | **Confirmed, worse than estimated; improved.** No room for the list at all while in flight; "End Flight" moved into the footer, so the current flight's row now shows. |

### V-01 Per-row menu cost — confirmed

- **Method**: offscreen desktop run (Debug build, isolated data folders, temporary driver hook in `main.cpp`, removed afterwards). 300 generated flights, two thirds with a landing time, a quarter with comments. The driver scrolls the list from top to bottom one screen at a time (`contentY` step + `forceLayout()`), so every row is created and destroyed once, and times the whole pass. Three variants, interleaved, five rounds each: A the page as built (qrc, AOT-compiled); B an unchanged copy loaded from a file; C the same copy with the row menu (`cptMenu` and its two submenus) removed.
- **Result** (median of five, 300 rows, list 662 px high):

  | Variant | Time | Per row |
  |---|---|---|
  | A page as built | 1287 ms | 4.3 ms |
  | B copy, with menu | 1253 ms | 4.2 ms |
  | C copy, without menu | 188 ms | 0.6 ms |

  The menu costs about 3.5 ms per row on a desktop CPU. Phones are several times slower, so a flick that brings in one new row per frame likely spends most or all of the 16.7 ms frame budget on the menu alone. AOT compilation does not help (A ≈ B): the cost is object creation, not JavaScript. On the desktop the "Save…" submenu is also created and then removed again in `Component.onCompleted`; on Android it stays.
- **Fix direction**: create the menu only when it is opened: one page-level menu that gets the flight as a property (as `removeDialog` and `removeTrackDialog` do), or a `Loader` per row that is activated by the ⋯ button. Variant C is the floor either approach can reach.
- **Done (2026-11-29)**: the row menu sits in a `Loader` (`rowMenuLoader`, `active: false`) inside the ⋯ button; the button activates it and opens the menu. The menu's content is unchanged and still refers to `flightRow` and `page`; once loaded, it lives as long as its row. Same measurement, same session: new page 186 ms for 300 rows (0.62 ms per row), old copy with menu 1258 ms, old copy without menu 183 ms, so the new page is at the floor. Emulator: the menu opens at the ⋯ button as before; "Share…" opens its submenu; Back closes the submenu, then the menu; "… to IGC file" is disabled for a flight without track and works for one with track; "Hide from Map" shows for the displayed track. No QML warnings. Not run: desktop (where `Component.onCompleted` removes "Save…"; the code is unchanged).
- **Same pattern elsewhere — done (2026-11-29)**: a new shared component [MenuToolButton.qml](src/qml/items/MenuToolButton.qml) (the ⋯ `ToolButton` with a `menu` property of type `Component`, loaded by a `Loader` on the first click) replaces the per-row menus in eight places: FlightLogPage (instead of its own Loader), FlightRouteLibrary, WaypointLibraryPage, AircraftLibrary, DataManagerPage (VAC tab), ConnectionManager, FlightRouteEditor (route waypoints) and [MapSet.qml](src/qml/items/MapSet.qml) (Maps and Data tabs, first-run dialog). At each site `ToolButton` became `MenuToolButton`, `icon.source` and `onClicked` (vibrate + `open()`) were removed and `AutoSizingMenu {` became `menu: AutoSizingMenu {`; the menu bodies are unchanged (FlightLogPage's menu body is line-for-line identical to the one before the Loader). MapSet.qml got `pragma ComponentBehavior: Bound`, which all the other files already had: without it, qmllint flags the menu's use of the file's ids (`element`) from inside the inline component. Measured offscreen (desktop, same session, five rounds, medians), before → after: waypoint library with 500 waypoints 443 → 136 ms (0.89 → 0.27 ms per row); Maps tab with the 105 rows from the real maps.json 173 → 60 ms (1.65 → 0.57 ms per row). Desktop offscreen check: on FlightLogPage, FlightRouteLibrary, WaypointLibraryPage and DataManagerPage the menu is not created before the click, then opens with the expected entries ("Save…" removed in the Flight Log and route library rows). Emulator: Maps tab: ⋯ only on the installed map, "Info" shows its description; route editor waypoint menu: correct enabled states ("Move Down" off on the last waypoint, "Add to waypoint library" off for a navaid, set in `onAboutToShow`), "Move Up" moves it; route library: "Share…", "Save…", "Open in Other App…" present, submenu and Back one level at a time, "Rename…" gets the route's name; waypoint library: "Remove…" removes the test waypoint; aircraft library: "Rename…" gets the aircraft's name; connection manager: ⋯ disabled for the built-in connections, "Remove…" on a test UDP connection removes it (the first attempt did not: the tap fell while the list was being refreshed by reconnects; the second showed the toast and removed it; not investigated whether this happens with the old code too); Flight Log: unchanged. No QML warnings. Not tested: VAC tab (no VACs on the emulator), first-run dialog, iOS. Build and `all_qmllint` clean. All test data was removed and the app files compared equal to the backup.

### V-02 Status label in French at 360 px — settled

- The label has `wrapMode: Text.Wrap` since 2026-11-28, so it can no longer overflow.
- Emulator, density set so that the screen is 360 dp wide, app locale French, default font size: "✈ Décollage détecté — confirmation de l'altitude..." fits on one line, about 16 dp from the right edge. "En vol — enregistrement..." and "Atterrissage détecté — confirmation..." fit easily. Larger font sizes wrap instead of clipping. Italian was not run; its takeoff string is slightly shorter than the French one.
- No action needed.

### V-03 MIME types in "Save…" — IGC gets `.txt`

- `exportFormats` (since F-12) passes `text/csv`, `application/json` and `text/plain` (IGC) to `FileExchange.saveContent()`.
- Emulator, row menu "Save…" into Downloads: "… to ForeFlight CSV file" → `2026-11-29 KGTU-KGTU.csv`; "… to Flight Log JSON file" → `2026-11-29 KGTU-KGTU.json`; "… to IGC file" → **`2026-11-29 KGTU-KGTU.igc.txt`**, and a second save → `2026-11-29 KGTU-KGTU.igc (1).txt`. The content is the IGC track. Android's document provider appends the extension of the MIME type when the suggested name's extension does not map back to that type; `.igc` has no registered type.
- **Fix direction**: save IGC with `application/octet-stream` (for which Android keeps the given extension), and keep `text/plain` for sharing, where it gives more share targets (see F-12). Other pages that save IGC or other unregistered formats may have the same problem.
- **Done (2026-11-29)**, centrally: [FileExchange_Android.cpp](src/platform/FileExchange_Android.cpp) `saveContent()` ignores the `mimeType` parameter and passes the type that Android's `MimeTypeMap` associates with `fileNameSuffix`, or `application/octet-stream` if Android knows none. This also covers FPL and PLN in the route editor, which pass `application/xml` and were expected to get `.xml` appended (not verified before the fix). The parameter documentation in [FileExchange_Abstract.h](src/platform/FileExchange_Abstract.h) says so. Sharing is unchanged. Emulator, into Downloads: flight log IGC → `2026-11-29 KGTU-KGTU.igc`, a second save → `2026-11-29 KGTU-KGTU (1).igc`, CSV → `.csv`, JSON → `.json`; route editor GeoJSON → `EDTF (FREIBURG I_) - KRH (KARLSRUHE) (1).geojson` (the original was already there), GPX → `.gpx`, FPL → `.fpl`, PLN → `.pln`. The IGC file holds the track. Not run: the waypoint library's GeoJSON/GPX saves (same code path) and InfoPage's text save.

### V-04 Landscape at 360 dp in flight — confirmed

- Emulator, density set so that landscape is 800 × 360 dp, detector in flight (fake GPS), French:
  - **In flight**: header and status bar take 84 dp, status label + End Flight button + filter field 166 dp, the footer with "Add flight" (including the gesture bar inset) 105 dp. The list gets about 5 dp: **no row is visible**.
  - **Idle**: the filter field ends at 183 dp; the list gets about 72 dp, room for one row at most (rows are about 55 dp with two lines, 73 dp with three); the first, three-line row was cut off at the bottom.
- The footer is a large part of the problem (105 dp for one button), alongside the stacked status widgets.
- **Fix direction**: put label and End Flight button in one row, or let them and the filter field scroll away as the list's header; in landscape, a slimmer footer.
- **Done (2026-11-29)**: "End Flight" moved from above the list into the page footer, next to "Add Flight", visible under the same condition as before. The two buttons sit in a `RowLayout` between two spacers; each has `Layout.fillWidth` with `Layout.maximumWidth: Math.ceil(implicitWidth)`, so they keep their full width when there is room and shrink (eliding their text) when there is not. Two traps found on the way: without spacers the RowLayout fills the footer and "Add Flight" sat at the left; with `maximumWidth: implicitWidth` the layout rounded the width down to whole pixels and elided "Add Flight" to "Add Flig…" by a fraction of a pixel (reproduced with a standalone QML test, which also showed that buttons without `fillWidth` overflow instead of shrinking). Emulator: landscape 800 × 360 dp in flight, French: the list now gets about 72 dp and shows the current flight's row (newest first); portrait 360 dp in flight: "Ajouter vol" + "Fin du vol" and "Flug hinzufügen" + "Flugende" fit side by side; "Flugende" in the footer opens the confirmation and ends the flight, after which the footer shows "Flug hinzufügen" centered; idle footers at 360 dp and at normal width look as before. Not changed: the filter field and status label stay above the list; Footer.qml (shared by eight pages) is untouched.

### Side findings from these runs

- **Header menu runs off the screen at 360 dp** (French): [AutoSizingMenu.qml](src/qml/items/AutoSizingMenu.qml) sets `width` to the widest entry's `implicitWidth`, without a cap at the window width. "Afficher en direct le suivi des vols sur la carte" is cut at the right edge, and the submenu arrows of "Share…" and "Save…" are off screen. Affects every AutoSizingMenu with long entries on narrow screens. **Done (2026-11-29):** the width is capped at `Global.appWindow.width - leftMargin - rightMargin`, with a comment. Emulator at 360 dp: in French the header menu now fits, "Afficher en direct le suivi des vol…" is elided and the submenu arrows show; in English nothing is elided; at normal width (411 dp) the menu is unchanged; in German "Flugspur live in der Karte anzeig…" is elided.
- **Observation, not investigated**: when the app is force-stopped during a flight, the open flight stays in the log without landing time, and the restarted detector starts a new flight. Possibly intended (the app was killed); noted for completeness.
- **Untranslated strings**: the menu entries added in F-12 ("Share…", "Save…", "Import Flight Log JSON…", "Clear Flight Log…") and "Duration:" in the row's third line still show in English in the French UI. Expected until the next translation update.

After each emulator session all data was restored and checked (database, settings, tracks, current route, notification permission, Downloads and their media entries, app locale, display density, rotation); the emulator is shut down.

----|-----------|---------------|
| V-01 | The per-row menu with nine entries ([604-724](src/qml/pages/FlightLogPage.qml#L604-L724)) is roughly half of each delegate's objects; three entries are Android-only but created everywhere. It may cost frames while flicking a long log. | qmlprofiler with a few hundred flights. If it shows, use one page-level menu, as the dialogs already do. |
| V-02 | The status label ([332-363](src/qml/pages/FlightLogPage.qml#L332-L363)) can neither wrap nor elide. The French and Italian "Takeoff detected…" strings are estimated at 325-350 px against about 332 px available on a 360 px screen. | Run in French at 360 px in TakeoffPhase. Adding `wrapMode: Text.WordWrap` is harmless either way. |
| V-03 | `"text/*"` goes unchanged into the Android create-document intent used by "Save as…", which expects a concrete type. | Save CSV, JSON and IGC into Downloads on the emulator and check name and extension. Settled anyway if F-12 switches to concrete types. |
| V-04 | Status label, End Flight button and filter field take about 160 px above the list. On a 360 px-high landscape phone an estimated 40 px remain for the list while in flight. | Run at 760x360 with the detector in flight. |

---

## Lint

The style linter of the Qt review skill reports 58 hits in 9 rule groups. None is a defect.

| Rule | Hits | Assessment |
|------|------|------------|
| JS-1 `var` instead of `let`/`const` | 33 | Worth converting when the handlers are touched; most disappear with F-12. |
| ORD-1 attribute ordering | 12 | Cosmetic; sibling pages use the same order. |
| BND-2 imperative `highlighted = false`, `shareErrorDialog.text = …` | 8 | No binding exists on either property. Intentional. |
| STY-3 `anchors.*` dot notation | 2 | Cosmetic. |
| BND-1 `property var selectedUuids` ([43](src/qml/pages/FlightLogPage.qml#L43)) | 1 | `property list<string>` would type it. |
| IMP-3 unqualified `QtQuick.Controls` import | 1 | Needed anyway if F-09 uses the Material palette. |
| STY-1 `id: page` rather than `id: root` | 1 | Project convention. Ignore. |
| PRF-3 `clip: true` on the ListView | 1 | Acceptable. |
| PRF-5 `Text.RichText` | 1 | App-wide convention. Ignore. |

---

## Checked and cleared

- **Row height**: The delegate binds `height: iDel.height` on a `RowLayout` that itself sizes `iDel`. One analysis pass claimed the row could not grow when the third line wraps. An offscreen test refutes this: the row grew from 160 to 180 px when the text re-wrapped. Binding to `implicitHeight` would be more direct but is not a defect.
- **Empty state**: The list and the empty-state label both fill the height, but they do not split the space. In the test the list got 9 px and the label the rest.
- **Selection sync**: `UuidRole`, `flight.uuidString` and `displayedTrackUuid` all use the brace-less UUID format. Every way a row leaves the proxy (filter change, remove, clear, a data change that fails the filter) reaches one of the two `Connections` handlers.
- **C++ boundary**: All call signatures and argument orders match, including the ten-argument `createFlight`. `importFromJSON` handles the `file://` URL from the file dialog.
- **`checked` bindings**: The checkable menu items and the CheckBox keep their bindings when the control toggles itself.
- **Edit-button comment** ([578-585](src/qml/pages/FlightLogPage.qml#L578-L585)): Its claims hold. The button is hidden for all rows while a flight is in progress, which is more restrictive than necessary but not wrong.
- **FileDialog inside a MenuItem**, **`Global.dialogLoader` usage**: Both follow the established pattern of the sibling pages.

---

## Appendix: reproducing F-01

This reproduces the behaviour before the fix. Save as `tst_longpress.qml` and run with `QT_QPA_PLATFORM=offscreen qmltestrunner -input tst_longpress.qml`. The test fails as written. Replacing the `TapHandler` with `onPressAndHold` on the `SwipeDelegate`, as the fix does, makes it pass.

```qml
import QtQuick
import QtQuick.Controls.Material
import QtTest

Item {
    id: page
    width: 400; height: 600

    property bool selectionMode: false
    property var selectedUuids: []

    function toggleSelection(uuid) {
        const arr = page.selectedUuids.slice()
        const pos = arr.indexOf(uuid)
        if (pos >= 0) arr.splice(pos, 1); else arr.push(uuid)
        page.selectedUuids = arr
    }

    SwipeDelegate {
        id: iDel
        width: parent.width
        text: "flight"
        swipe.enabled: true
        swipe.right: Item { anchors.fill: parent }

        onClicked: if (page.selectionMode) page.toggleSelection("a")

        TapHandler {
            longPressThreshold: 0.8
            onLongPressed: {
                page.selectionMode = true
                page.toggleSelection("a")
            }
        }
    }

    TestCase {
        name: "LongPress"
        when: windowShown

        function test_longPress() {
            mousePress(iDel, 50, 20)
            wait(1100)
            compare(page.selectedUuids.length, 1)   // selected by the long press
            mouseRelease(iDel, 50, 20)
            compare(page.selectedUuids.length, 1)   // fails: the click deselected it
        }
    }
}
```
