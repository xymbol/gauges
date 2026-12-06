# AGENTS.md

Gauges: instruments for the car screen (C++ and Qt Quick, built like Omarchy's own apps).
It reads carscreen's events socket (https://github.com/xymbol/carscreen, `libs/events/SPEC.md`
is the contract) and `engine` events from an OBD source on a second socket. Nothing here knows about CarPlay.
Read README.md first.

- `src/gauges.json`: every gauge (face type, signals, range, unit, zones) and the sets that
  order them. Add gauges here first.
- `src/dashboard.*`: which gauges show and in what order: data seen this session, the set's
  order, alerts (danger zone 2 s in, 5 s out), context (parked, driving, spirited; Auto only)
  and per-car learning (flat gauges last, ranges widened; profiles in
  `~/.local/state/gauges/cars/`). Times come from the events, so tests drive them directly.
- `src/instruments.*`: 0 to 100 timer, G-meter, altitude, trip, units, best times.
- `src/backend.*`: the sockets, event parsing, `--demo` and `--replay`.
- QML: `Main.qml` (layout and set bar), `GaugeView.qml` (picks a face), faces `Dial`,
  `Meter`, `BarGauge`, `Compass`, `TripTile`, `GpsTile`, `LaunchTimer`, `GMeter`,
  `AltitudeChart`; `Units.js` converts for mph, °F, feet and lb-ft.
- `Dial` and `Meter` draw in two canvases: `face` (track, zones, ticks, labels; repainted
  only on size, range or theme changes) and the moving `arc`/`needle`, drawn from `shown`.
  `shown` sweeps linearly to each new value over the gap since the previous one (150 to
  1000 ms); the number shows `figure`, the latest value at most every 330 ms. NaN skips the
  animation.

Motion decisions (tested in the car): the linear sweep lags about one reading, which felt
laggy at 2.6 readings a second and right at carobd's 5; an ease-out capped at 250 ms felt
jumpy and was reverted. Faster readings are the fix for lag, not shorter animations. Five
number changes a second were unreadable, hence `figure`. Do not round rpm to 50 or 100
(Peugeot-style); slow the number down instead (2 a second is the next step). Keep the UI
flat and neutral. No check engine tile or icon: built and dropped, since the car's own dash
shows the light and codes mean nothing while driving.

`bin/build`, `bin/test` (offscreen). Check layout changes by rendering offscreen: a harness
that loads `qrc:/Main.qml` with `QT_QPA_PLATFORM=offscreen`, runs the demo and saves
`grabWindow()` at 1060x480 and 1280x720, two car screen sizes. Keep the harness outside the
repo: a `.pro` listing `src/*.cpp` except `main.cpp`, plus `src/resources.qrc`. To check
motion, log a dial's `value`, `shown` and `figure` every 50 ms from the harness; find it by
walking `contentItem()->childItems()`, since `findChildren` misses Repeater tiles.
`bin/install` needs sudo (pacman).

Engine data: carobd (https://github.com/xymbol/carobd) publishes the `engine` events on
`$XDG_RUNTIME_DIR/carscreen/obd.sock`. Provisional: the 6,500 rpm redline (no source reports
it). Known rough edges: small dials in the tiles at 1280x720 are cramped; the narrow layout
leaves space under the dial.

Never commit recorded drives or real coordinates. Commit titles 50 characters at most, no em
or en dashes; trailers read `Co-authored-by:`.

App names are one lowercase word (`carscreen`, `cartop`, `gauges`, `carview`, `carobd`). They
take a capital only where the position needs one: `#` headings, app launchers and window
titles, and the start of a sentence. The capital is title case, first letter only:
`Cartop`.
