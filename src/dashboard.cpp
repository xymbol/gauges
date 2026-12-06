#include "dashboard.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <cmath>

namespace {
bool inDanger(const QJsonObject &spec, double value) {
    for (const auto &z : spec.value("zones").toArray()) {
        const auto zone = z.toObject();
        if (zone.value("kind").toString() == "danger" && value >= zone.value("from").toDouble()
            && value <= zone.value("to").toDouble())
            return true;
    }
    return false;
}

// Rounds a widened range outward to a tidy step: about a tenth of the gauge's span, as 1, 2
// or 5 times a power of ten (coolant reaching 136 °C widens its gauge to 140).
double tidy(double value, double span, bool up) {
    const double rough = std::max(1e-9, span / 10.0);
    const double base = std::pow(10.0, std::floor(std::log10(rough)));
    const double m = rough / base;
    const double step = base * (m <= 1 ? 1 : m <= 2 ? 2 : m <= 5 ? 5 : 10);
    return up ? std::ceil(value / step) * step : std::floor(value / step) * step;
}
} // namespace

Dashboard::Dashboard(const QString &stateFile, const QString &catalogFile, const QString &profileDir, QObject *parent)
    : QObject(parent),
      m_stateFile(stateFile.isEmpty()
                      ? QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/gauges/dashboard.json"
                      : stateFile),
      m_profileDir(profileDir.isEmpty()
                       ? QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/gauges/cars"
                       : profileDir) {
    QFile catalog(catalogFile);
    if (!catalog.open(QIODevice::ReadOnly))
        qWarning("gauges: cannot read %s", qPrintable(catalogFile));
    const auto root = QJsonDocument::fromJson(catalog.readAll()).object();
    for (const auto &g : root.value("gauges").toArray())
        m_gauges.insert(g.toObject().value("id").toString(), g.toObject());
    for (const auto &s : root.value("sets").toArray()) {
        const auto set = s.toObject();
        m_sets.insert(set.value("id").toString(), set);
        m_setOrder.append(set.value("id").toString());
    }
    const auto contexts = root.value("contexts").toObject();
    for (auto it = contexts.begin(); it != contexts.end(); ++it) {
        QStringList promoted;
        for (const auto &g : it.value().toArray())
            promoted.append(g.toString());
        m_contexts.insert(it.key(), promoted);
    }

    QFile state(m_stateFile);
    if (state.open(QIODevice::ReadOnly)) {
        const auto saved = QJsonDocument::fromJson(state.readAll()).object();
        const QString set = saved.value("set").toString();
        if (m_sets.contains(set))
            m_set = set;
        if (saved.value("speedCurve").toString() == "progressive")
            m_speedCurve = "progressive";
    }
    if (!m_sets.contains(m_set) && !m_setOrder.isEmpty())
        m_set = m_setOrder.first();
}

Dashboard::~Dashboard() {
    saveProfile();
}

bool Dashboard::available(const QString &gauge) const {
    const auto spec = m_gauges.value(gauge);
    bool arrived = false;
    for (const auto &signal : spec.value("signals").toArray())
        arrived = arrived || m_signals.contains(signal.toString());
    if (!arrived)
        return false;
    // Some readings only mean something once the car has shown them: boost from manifold
    // pressure is only vacuum on an engine without a turbo.
    if (spec.contains("showsAbove") && !m_signals.contains(spec.value("showsWith").toString())) {
        const auto l = m_learned.value(gauge);
        return l.samples > 0 && l.max >= spec.value("showsAbove").toDouble();
    }
    return true;
}

QStringList Dashboard::gauges() const {
    QStringList shown;
    for (const auto &g : m_sets.value(m_set).value("gauges").toArray())
        if (available(g.toString()))
            shown.append(g.toString());
    if (m_set == "auto") {
        // Gauges that never move in this car go last, in their usual order.
        QStringList moving, still;
        for (const auto &g : shown)
            (m_flats.contains(g) ? still : moving).append(g);
        shown = moving + still;
        // The context's gauges follow the first one (the large dial), in the context's order.
        QStringList promoted;
        for (const auto &g : m_contexts.value(m_context))
            if (shown.mid(1).contains(g) && !m_flats.contains(g))
                promoted.append(g);
        if (!promoted.isEmpty() && !shown.isEmpty()) {
            QStringList ordered{shown.first()};
            ordered += promoted;
            for (const auto &g : shown.mid(1))
                if (!promoted.contains(g))
                    ordered.append(g);
            shown = ordered;
        }
    }
    // Alerts first, in the order they started, in every set.
    QStringList ordered;
    for (const auto &g : m_alertOrder)
        if (shown.contains(g))
            ordered.append(g);
    for (const auto &g : shown)
        if (!ordered.contains(g))
            ordered.append(g);
    return ordered;
}

QStringList Dashboard::missing() const {
    QStringList waiting;
    for (const auto &g : m_sets.value(m_set).value("gauges").toArray())
        if (!available(g.toString()))
            waiting.append(g.toString());
    return waiting;
}

QVariantMap Dashboard::spec(const QString &gauge) const {
    return m_gauges.value(gauge).toVariantMap();
}

QVariantMap Dashboard::range(const QString &gauge) const {
    const auto spec = m_gauges.value(gauge);
    double min = spec.value("min").toDouble(), max = spec.value("max").toDouble();
    const double span = max - min;
    const auto l = m_learned.value(gauge);
    if (l.samples > 0 && span > 0) {
        if (l.max > max)
            max = tidy(l.max, span, true);
        if (l.min < min)
            min = tidy(l.min, span, false);
    }
    return {{"min", min}, {"max", max}};
}

QString Dashboard::setTitle(const QString &set) const {
    return m_sets.value(set).value("title").toString(set);
}

bool Dashboard::canBeHero(const QString &gauge) const {
    return m_gauges.value(gauge).value("hero").toBool();
}

QString Dashboard::gaugeForKey(const QString &key) const {
    for (auto it = m_gauges.begin(); it != m_gauges.end(); ++it)
        if (it.value().value("key").toString() == key)
            return it.key();
    return {};
}

void Dashboard::setSet(const QString &set) {
    if (set == m_set || !m_sets.contains(set))
        return;
    m_set = set;
    save();
    emit changed();
}

void Dashboard::toggleSpeedCurve() {
    m_speedCurve = m_speedCurve == "progressive" ? "linear" : "progressive";
    save();
    emit changed();
}

void Dashboard::seen(const QString &signal) {
    if (m_signals.contains(signal))
        return;
    m_signals.insert(signal);
    emit changed();
}

void Dashboard::observe(const QString &gauge, double value, double t) {
    const auto spec = m_gauges.value(gauge);
    if (spec.isEmpty() || std::isnan(value))
        return;

    // Alerts, with time on both sides so a single odd reading neither raises nor ends one.
    bool alertsChanged = false;
    if (inDanger(spec, value)) {
        m_safeSince.remove(gauge);
        if (!m_dangerSince.contains(gauge))
            m_dangerSince.insert(gauge, t);
        if (!m_alertOrder.contains(gauge) && t - m_dangerSince.value(gauge) >= AlertAfter) {
            m_alertOrder.append(gauge);
            alertsChanged = true;
        }
    } else {
        m_dangerSince.remove(gauge);
        if (m_alertOrder.contains(gauge)) {
            if (!m_safeSince.contains(gauge))
                m_safeSince.insert(gauge, t);
            if (t - m_safeSince.value(gauge) >= AlertClearAfter) {
                m_alertOrder.removeAll(gauge);
                m_safeSince.remove(gauge);
                alertsChanged = true;
            }
        }
    }

    // Learning.
    const bool wasAvailable = available(gauge);
    auto &l = m_learned[gauge];
    l.min = l.samples ? std::min(l.min, value) : value;
    l.max = l.samples ? std::max(l.max, value) : value;
    l.samples++;
    widen(gauge, value);
    if (!m_car.isEmpty() && t - m_lastSave > 30) {
        m_lastSave = t;
        saveProfile();
    }
    if (alertsChanged || available(gauge) != wasAvailable)
        emit changed();
}

void Dashboard::widen(const QString &gauge, double value) {
    const auto spec = m_gauges.value(gauge);
    if (value > spec.value("max").toDouble() || value < spec.value("min").toDouble()) {
        const auto now = range(gauge);
        if (m_shownRanges.value(gauge) != now) {
            m_shownRanges.insert(gauge, now);
            m_rangesVersion++;
            emit rangesChanged();
        }
    }
}

void Dashboard::motion(double t, double kmh, const QString &gear, double throttlePct, double rpm, double boostKpa) {
    const bool stopped = gear == "P" || (!std::isnan(kmh) && kmh < 1.0);
    if (!stopped)
        m_stoppedSince = -1;
    else if (m_stoppedSince < 0)
        m_stoppedSince = t;
    // A hard pull: most of the throttle, high revs or real boost.
    const bool hard = (!std::isnan(throttlePct) && throttlePct >= 60) || (!std::isnan(rpm) && rpm >= 4500)
                      || (!std::isnan(boostKpa) && boostKpa >= 60);
    if (hard && !stopped)
        m_lastHard = t;

    if (m_stoppedSince >= 0 && t - m_stoppedSince >= ParkedAfter)
        setContext("parked");
    else if (m_lastHard >= 0 && t - m_lastHard < SpiritedFor && !stopped)
        setContext("spirited");
    else if (!stopped)
        setContext("driving");
}

void Dashboard::setContext(const QString &context) {
    if (context == m_context)
        return;
    m_context = context;
    // Parking is a calm moment to apply what was learned.
    if (context == "parked")
        settle();
    emit changed();
}

// Applies the learning: which gauges never move in this car.
void Dashboard::settle() {
    QSet<QString> flats;
    for (auto it = m_learned.begin(); it != m_learned.end(); ++it) {
        const auto spec = m_gauges.value(it.key());
        const double span = spec.value("max").toDouble() - spec.value("min").toDouble();
        if (it.value().samples >= FlatSamples && span > 0 && (it.value().max - it.value().min) < FlatShare * span)
            flats.insert(it.key());
    }
    m_flats = flats;
}

void Dashboard::setCar(const QString &car) {
    if (car == m_car)
        return;
    saveProfile();
    // Another vehicle on the same adapter: what the last one reported says nothing about this
    // one, so its engine gauges and alerts go, and come back as this one's readings arrive.
    if (!m_car.isEmpty()) {
        for (auto it = m_signals.begin(); it != m_signals.end();)
            it = it->startsWith("engine.") ? m_signals.erase(it) : std::next(it);
        m_dangerSince.clear();
        m_safeSince.clear();
        m_alertOrder.clear();
    }
    m_car = car;
    m_learned.clear();
    loadProfile();
    settle();
    emit changed();
    m_rangesVersion++;
    emit rangesChanged();
}

void Dashboard::learnRanges(const QVariantMap &ranges) {
    const QStringList before = gauges();
    bool widened = false;
    for (auto it = ranges.begin(); it != ranges.end(); ++it) {
        const QString gauge = gaugeForKey(it.key());
        const auto pair = it.value().toList();
        if (gauge.isEmpty() || pair.size() != 2)
            continue;
        auto &l = m_learned[gauge];
        const double lo = pair[0].toDouble(), hi = pair[1].toDouble();
        if (l.samples == 0 || lo < l.min || hi > l.max) {
            l.min = l.samples ? std::min(l.min, lo) : lo;
            l.max = l.samples ? std::max(l.max, hi) : hi;
            l.samples = std::max(l.samples, 1);
            widened = true;
        }
    }
    if (widened) {
        m_rangesVersion++;
        emit rangesChanged();
        if (gauges() != before)
            emit changed();
    }
}

void Dashboard::clear() {
    saveProfile();
    m_dangerSince.clear();
    m_safeSince.clear();
    m_alertOrder.clear();
    m_stoppedSince = m_lastHard = -1;
    m_context = "driving";
    if (m_signals.isEmpty())
        return;
    m_signals.clear();
    emit changed();
}

QString Dashboard::profilePath() const {
    QString safe;
    for (const QChar c : m_car)
        if (c.isLetterOrNumber() || c == '-')
            safe.append(c);
    return m_profileDir + "/" + (safe.isEmpty() ? "unknown" : safe) + ".json";
}

void Dashboard::loadProfile() {
    if (m_car.isEmpty())
        return;
    QFile file(profilePath());
    if (!file.open(QIODevice::ReadOnly))
        return;
    const auto gauges = QJsonDocument::fromJson(file.readAll()).object().value("gauges").toObject();
    for (auto it = gauges.begin(); it != gauges.end(); ++it) {
        const auto g = it.value().toObject();
        m_learned.insert(it.key(), {g.value("min").toDouble(), g.value("max").toDouble(), g.value("samples").toInt()});
    }
}

// Written beside the file and renamed, so a crash never leaves half a file.
void Dashboard::saveProfile() {
    if (m_car.isEmpty() || m_learned.isEmpty())
        return;
    QJsonObject gauges;
    for (auto it = m_learned.begin(); it != m_learned.end(); ++it)
        gauges.insert(it.key(), QJsonObject{{"min", it.value().min}, {"max", it.value().max}, {"samples", it.value().samples}});
    QDir().mkpath(m_profileDir);
    QSaveFile file(profilePath());
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(QJsonDocument(QJsonObject{{"car", m_car}, {"gauges", gauges}}).toJson());
    file.commit();
}

void Dashboard::save() const {
    QDir().mkpath(QFileInfo(m_stateFile).absolutePath());
    QSaveFile file(m_stateFile);
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(QJsonDocument(QJsonObject{{"set", m_set}, {"speedCurve", m_speedCurve}}).toJson(QJsonDocument::Compact));
    file.commit();
}
