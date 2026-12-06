.pragma library

// Display units. Data and gauges.json are metric; imperial converts speed, temperature,
// altitude, pressure (kPa shows as bar or psi) and torque (Nm to lb-ft), and leaves the rest
// (rpm, volts, percent) as they are.

function convert(quantity, value, imperial) {
    if (value === undefined || value === null || isNaN(value))
        return NaN
    // Pressure arrives in kPa and shows in bar (metric) or psi (imperial).
    if (quantity === "pressure" && !imperial)
        return value / 100
    if (!imperial)
        return value
    switch (quantity) {
    case "speed": return value / 1.609344
    case "temperature": return value * 9 / 5 + 32
    case "altitude": return value / 0.3048
    case "pressure": return value * 0.1450377
    case "torque": return value * 0.7375621
    default: return value
    }
}

function unit(spec, imperial) {
    switch (spec.quantity) {
    case "speed": return imperial ? "mph" : "km/h"
    case "temperature": return imperial ? "°F" : "°C"
    case "altitude": return imperial ? "ft" : "m"
    case "pressure": return imperial ? "psi" : "bar"
    case "torque": return imperial ? "lb-ft" : "Nm"
    default: return spec.unit || ""
    }
}

// A spec's range and zones in display units.
function scale(spec, imperial) {
    const c = v => convert(spec.quantity, v, imperial)
    return {
        min: c(spec.min),
        max: imperial && spec.imperialMax !== undefined ? spec.imperialMax : c(spec.max),
        zones: (spec.zones || []).map(z => ({ from: c(z.from), to: c(z.to), kind: z.kind }))
    }
}

// Zone colours come from the theme's own blue (or cyan), yellow and red, so they read as cold,
// warning and danger in every theme.
function zoneColor(kind, theme) {
    return kind === "cold" ? theme.cold : kind === "warn" ? theme.warn : theme.danger
}

function zoneAt(zones, value) {
    for (const z of zones)
        if (value >= z.from && value <= z.to)
            return z.kind
    return ""
}
