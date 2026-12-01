import QtQuick
import "Units.js" as Units

// One gauge's face, picked by its type in gauges.json and fed from the backend.
Item {
    id: view
    property string gaugeId
    readonly property var spec: backend.dashboard.spec(gaugeId)
    readonly property bool imperial: backend.instruments.units === "mph"
    // A gauge's top can come from the car: torque goes up to the engine's reference torque.
    // The spec's range, widened to what this car has shown (learned per car).
    readonly property var range: {
        backend.dashboard.rangesVersion
        const learned = backend.dashboard.range(gaugeId)
        const widened = Object.assign({}, spec, { min: learned.min, max: learned.max })
        // A learned speed range replaces the spec's own mph scale.
        if (learned.max > spec.max)
            delete widened.imperialMax
        const r = Units.scale(widened, imperial)
        const top = spec.maxKey ? backend.engine[spec.maxKey] : undefined
        if (top !== undefined && top > r.min)
            r.max = Units.convert(spec.quantity, top, imperial)
        return r
    }
    readonly property string unit: Units.unit(spec, imperial)
    // The gauge's value in display units, NaN until it arrives.
    readonly property double value: {
        if (gaugeId === "speed")
            return backend.speed < 0 ? NaN : Units.convert("speed", backend.speed, imperial)
        const raw = backend.engine[spec.key]
        return raw === undefined ? NaN : Units.convert(spec.quantity, raw, imperial)
    }

    function compass(deg) {
        return ["N", "NE", "E", "SE", "S", "SW", "W", "NW"][Math.round(((deg % 360) + 360) % 360 / 45) % 8]
    }

    Loader {
        anchors.fill: parent
        sourceComponent: ({ dial: dial, meter: meter, bar: bar, launch: launch, gmeter: gmeter,
                            altitude: altitude, trip: trip, heading: heading, gps: gps })[view.spec.type] || null
    }

    Component {
        id: dial
        Dial {
            value: view.value
            min: view.range.min
            max: view.range.max
            major: view.spec.major || 20
            minor: view.spec.minor || 10
            labelDivisor: view.spec.labelDivisor || 1
            curve: view.gaugeId === "speed" ? backend.dashboard.speedCurve : (view.spec.curve || "linear")
            zones: view.range.zones
            unit: view.unit
            caption: {
                if (view.gaugeId !== "speed")
                    return backend.gear ? qsTr("gear %1").arg(backend.gear) : ""
                const parts = []
                if (backend.speed >= 0)
                    parts.push(backend.speedFromCar ? qsTr("car sensor") : qsTr("GPS"))
                if (backend.gear)
                    parts.push(qsTr("gear %1").arg(backend.gear))
                if (backend.course >= 0)
                    parts.push(view.compass(backend.course) + " " + Math.round(backend.course) + "°")
                return parts.join("   ")
            }
        }
    }
    Component {
        id: meter
        Meter {
            value: view.value
            min: view.range.min
            max: view.range.max
            zones: view.range.zones
            unit: view.unit
            decimals: (view.imperial && view.spec.imperialDecimals !== undefined ? view.spec.imperialDecimals : view.spec.decimals) || 0
        }
    }
    Component {
        id: bar
        BarGauge {
            value: view.value
            min: view.range.min
            max: view.range.max
            zones: view.range.zones
            labels: view.spec.labels || []
            unit: view.unit
            decimals: view.spec.decimals || 0
        }
    }
    Component { id: launch; LaunchTimer {} }
    Component { id: gmeter; GMeter {} }
    Component { id: altitude; AltitudeChart {} }
    Component { id: trip; TripTile {} }
    Component { id: heading; Compass { course: backend.course } }
    Component { id: gps; GpsTile {} }
}
