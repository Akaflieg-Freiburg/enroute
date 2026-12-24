# UX guidelines

Pilots use enroute in a cockpit: with one free hand, in turbulence, in bright sunlight,
and with only a glance to spare. These guidelines describe what that means for the user
interface. Please read them before you change the GUI, and refer to them when you discuss
or review such a change.

## In flight and on the ground

The rules below are strict for everything that a pilot needs in flight:

- the moving map with its buttons, the side view and the bars with flight data
- notifications and warnings
- the description of a waypoint, nearby waypoints, weather and approach charts
- simple changes to the route, such as a diversion

Planning a route, managing libraries, downloading maps and changing settings normally
happen on the ground. There, more complex interactions are fine.

## Rules

### Interaction

1. **Prefer no interaction at all.** Once a route is set, the pilot should not need to
   touch the device. Choose good defaults, and let the app adapt by itself.

2. **Everything needed in flight works with single taps.** Dragging, swiping, pinching,
   double taps and long presses are welcome as shortcuts, but never as the only way.
   Example: the map can be zoomed by pinching and with the buttons "+" and "−".

3. **Make touch targets large.** Buttons on the map use `MapButton`, whose size is four
   times the font size. Elsewhere, touch targets measure at least 48 × 48
   device-independent pixels. Keep some distance between buttons that do different things.

4. **Expect accidental touches.** A stray touch must not change anything important, and
   what it does change must be easy to restore. Example: the map leaves "Track Up" only
   after a rotation by more than 20°, and one tap brings the map back to the aircraft.

5. **Ask before you destroy or interrupt.** Deleting saved data, such as a route in the
   library, requires a confirmation. So does leaving the app in flight.

### Information

6. **Make it readable at a glance.** Show few, large values with high contrast. Text on
   the map must be readable on every background, and in night mode as well as by day.
   Respect the font size that the user has set.

7. **Do not rely on color alone.** Sunlight and color blindness make colors hard to tell
   apart. Add a symbol, a shape or a text.

8. **Keep the map free.** Every permanent element hides a part of the map. Show it only
   while it is useful, and explain in the pull request why it needs the space.

9. **Never hide missing or outdated data.** Show "-" rather than an old or guessed value.
   A pilot must be able to see that data is not available.

10. **Do not disturb the pilot in flight.** What can wait until after landing has to wait:
    messages about map updates, for instance, are held back in flight. Notifications are
    for matters that the pilot needs to know about now.

### Consistency

11. **Be predictable.** Buttons keep their place and their meaning. Use the existing
    components in `src/qml/items` before you write new ones, and use the terms, units and
    abbreviations from the wiki page
    [Language considerations](https://github.com/Akaflieg-Freiburg/enroute/wiki/Language-considerations).

12. **Prefer simple to complete.** A feature that few pilots need should not make the app
    harder to use for all others. When in doubt, leave it out.

## Checklist for pull requests

- [ ] Is this used in flight, on the ground, or both?
- [ ] Can everything that is needed in flight be done with single taps and one hand?
- [ ] What happens after an accidental touch?
- [ ] Does it work on a small phone and on a tablet, in portrait and in landscape?
- [ ] Is it readable with the smallest and the largest font size, and is the map readable
      in night mode?
- [ ] What does the user see when there is no position, no traffic data or no internet?
- [ ] Are there screenshots in the pull request?

## Known gaps

The app does not follow these rules everywhere yet. An existing exception is not a reason
to add another one.

- On the map, the description of a waypoint opens only with a double tap or a long press.
  With single taps, it takes a detour via the menu item "Nearby Waypoints".
- The map is easily rotated by accident while zooming, see
  [#619](https://github.com/Akaflieg-Freiburg/enroute/issues/619).
- There is no screen lock against accidental touches, see
  [#220](https://github.com/Akaflieg-Freiburg/enroute/issues/220).
