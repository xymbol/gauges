# Gauges

![Gauges in demo mode at the 1060x480 of a car screen](docs/screenshot.png)

Instruments for the car screen, from the car's own data and an OBD adapter: speed, rpm,
temperatures, battery, fuel, a 0 to 100 km/h timer, a G-meter, the trip and more, arranged
by what the car actually reports. It runs on the car screen through
[carscreen](https://github.com/xymbol/carscreen), which publishes the car's GPS, speed sensor, gear and night mode
on a local socket (carscreen `libs/events/SPEC.md`). Gauges never speaks CarPlay itself.

## Run

```sh
bin/build
build/gauges --demo                     # a made-up drive with engine data, no car needed
build/gauges --demo --no-obd            # the same without OBD: engine gauges drop out
build/gauges                            # carscreen's socket; waits for a car session
build/gauges --replay drive.jsonl --speed 4
build/gauges --fullscreen
```

In the car, carscreen must be running with its events socket (and the car's GPS) on. Open
gauges on the car screen (the CARPLAY-1 workspace) and press `F`.

## Gauges and sets

Every gauge is defined in `src/gauges.json`: its face (`dial`, `meter`, `bar`, or a special
one), the data it needs, its range, unit and coloured zones. A set lists gauges by relevance.
Only gauges whose data has arrived this session are shown, the first dial takes the large
slot, and the rest fill a grid sized to the screen; what does not fit is counted as "+n more".

| Set | Key | Order |
| --- | --- | --- |
| Auto | `A` | everything available: speed, rpm, 0 to 100, G-meter, coolant, fuel, oil, trip, heading, altitude, battery, load, throttle, intake, GPS |
| Drive | `1` | speed, fuel, coolant, trip, heading, altitude, battery |
| Performance | `2` | speed, rpm, 0 to 100, G-meter, throttle, load, oil, coolant |
| Engine | `3` | rpm, coolant, oil, battery, load, throttle, intake, fuel, speed |
| Trip | `4` | speed, trip, altitude, heading, GPS, fuel |

### What changes the order

The order stays put while driving, apart from three things:

- **Alerts.** A gauge in its red zone for 2 s (coolant overheating, a low battery, low fuel)
  moves to the front of the tiles in every set, with a red frame, until it has been back to
  normal for 5 s. The large dial stays.
- **The situation, in Auto.** Parked (5 s stopped or in P) brings trip, fuel, battery,
  coolant and oil forward; a hard pull (most of the throttle, over 4,500 rpm or real boost)
  brings rpm, boost, torque, the G-meter and the 0 to 100 timer forward for 30 s. The lists
  are `contexts` in `src/gauges.json`.
- **Learning, per car, in Auto.** Each car (by VIN from carobd, otherwise the model carscreen
  reports) has a profile in `~/.local/state/gauges/cars/`. A gauge that has never moved in
  that car drops to the end; it is applied when the car parks, never mid-drive. A gauge's
  scale widens to what the car has shown, rounded to a tidy step (230 kPa of boost widens the
  boost gauge to 2.5 bar), and carobd's learned ranges count too. Boost shows once the car
  has boosted, or reports its turbo's own sensor, so an engine without a turbo never shows it. Moving
  the adapter to another vehicle clears the engine gauges, which come back with its readings.

Car data (speed sensor, gear, GPS, heading, altitude) comes from carscreen. Engine data comes
from [carobd](https://github.com/xymbol/carobd) as `engine` events on its own socket (`--obd-socket`, default
`$XDG_RUNTIME_DIR/carscreen/obd.sock`); engine gauges work without a car session:

```json
{"event":"engine","t":1795912345.2,"rpm":2150,"coolant_c":89,"oil_c":95,"load_pct":34,
 "throttle_pct":18,"battery_v":14.1,"fuel_pct":62,"intake_c":28}
```

Every field is optional. Oil pressure is not a standard OBD reading, so there is no gauge for
it yet. With the engine stopped (0 rpm) load and throttle show blank: the car still
reports them, but they are not live.

The cars report about once a second, so the 0 to 100 time is interpolated between samples
and good to a few tenths. Neither the cars nor OBD say which units the driver uses, so km/h
or mph is a setting (`U`); with mph, temperatures show in °F, altitude in feet and torque in lb-ft. Units,
best times and the chosen set are remembered in `~/.local/state/gauges/`.

## Look

Gauges, carview and cartop share one look, taken live from the Omarchy theme
(`~/.local/state/omarchy/current/theme/colors.toml`), so a theme switch (or night sync)
restyles all of them at once:

| Role | From the theme | Used for |
| --- | --- | --- |
| background | `background` | the screen |
| surface | `lighter_background` | panels |
| text | `bright_foreground` | values |
| label | `foreground`, a third of the way to the panel | titles and labels |
| track | `muted` | unfilled arcs and bars, minor ticks |
| accent | `accent` | needles, filled arcs, units, the current set |
| cold, warn, danger, ok | `cyan` (or `blue`), `yellow`, `red`, `green` | zones and alerts |

Arcs and needles sweep to each new reading over the time since the one before, so they
move steadily instead of jumping, about one reading behind. The numbers change at most
three times a second, to the latest reading, so they stay readable.

A light theme (`mode = "light"`) makes the whole app light. `src/theme.{h,cpp}` is the same
file in gauges and carview; keep them in step.

The speedometer can be progressive (`S`, remembered): better reading at the speeds driven
most, room for high speeds after that, and the number in the middle as before. A speed sits
at (speed / top)^0.6 of the arc, so 50 km/h is at 46 % instead of 28 %. Labels go every
10 km/h where there is room and are never more than 20 km/h apart (30 above 200), as UN
Regulation 39 asks of speedometers; it allows uneven spacing outright
(https://eur-lex.europa.eu/eli/reg/2018/1857/oj/eng, 5.2). The rationale is in VDO's patent
for a non-linear speedometer: most driving is at 20 to 50 mph, and an even scale gives the
low speeds less resolution (https://patents.google.com/patent/US5696704). Makers mostly use
two straight segments instead of a curve (Saab put 0 to 140 km/h in about 58 % of the arc);
the curve lands in the same range. Any dial can use it with `"curve": "progressive"` in
`src/gauges.json`. A car that goes faster than the dial widens it (220 km/h makes it 0 to
220), learned per car.

## Keys

| Key | Does |
| --- | --- |
| `A`, `1` to `4` | Auto, Drive, Performance, Engine, Trip (or tap the set at the bottom) |
| `U` | Switch between km/h and mph |
| `S` | Linear or progressive speedometer (low speeds spread out, high ones squeezed) |
| `Space` | Clear the G-meter peak and trail (or tap the G-meter) |
| `T` | Start the trip over |
| `F` | Full screen |
| `Shift+B` | Forget the best time (asks first) |
| `?` | Show or hide the keys (`Esc` closes them) |
| `Q` | Quit |

## Develop

`bin/test` runs the tests offscreen. `bin/install` builds the package and installs it, so
gauges shows up in the app launcher.

## License

MIT, see LICENSE. The theme and translator code and the project layout follow Omacut and
Monologue (MIT, David Heinemeier Hansson).
