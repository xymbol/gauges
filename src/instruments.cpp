#include "instruments.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <cmath>

namespace {
constexpr double Gravity = 9.81;

// The time at which a straight line through (t0, v0) and (t1, v1) reaches v.
double crossing(double t0, double v0, double t1, double v1, double v) {
    if (v1 == v0)
        return t1;
    return t0 + (t1 - t0) * (v - v0) / (v1 - v0);
}
} // namespace

Instruments::Instruments(const QString &stateFile, QObject *parent)
    : QObject(parent),
      m_stateFile(stateFile.isEmpty()
                      ? QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/gauges/state.json"
                      : stateFile) {
    QFile file(m_stateFile);
    if (file.open(QIODevice::ReadOnly)) {
        const auto state = QJsonDocument::fromJson(file.readAll()).object();
        m_units = state.value("units").toString() == "mph" ? "mph" : "kmh";
        m_bestKmh = state.value("bestKmh").toDouble(-1);
        m_bestMph = state.value("bestMph").toDouble(-1);
    }
    m_best = m_units == "mph" ? m_bestMph : m_bestKmh;
}

void Instruments::toggleUnits() {
    m_units = m_units == "mph" ? "kmh" : "mph";
    m_best = m_units == "mph" ? m_bestMph : m_bestKmh;
    m_last = -1;
    // A run under way was timed against the other target; start over.
    if (m_launchState == "running" || m_launchState == "done") {
        m_launchElapsed = 0;
        m_launchProgress = 0;
        m_launchState = m_lastKmh < StartKmh ? "ready" : "waiting";
    }
    save();
    emit unitsChanged();
    emit launchChanged();
}

void Instruments::setLaunch(const QString &state) {
    m_launchState = state;
    emit launchChanged();
}

void Instruments::addSpeed(double t, double kmh) {
    const double prevT = m_lastT, prevKmh = m_lastKmh;
    m_lastT = t;
    m_lastKmh = kmh;
    const bool still = kmh < StartKmh;

    if (m_launchState == "waiting" || m_launchState == "done") {
        if (still) {
            m_launchProgress = 0;
            setLaunch("ready");
        }
        return;
    }
    if (m_launchState == "ready") {
        if (still || prevT < 0)
            return;
        m_start = prevKmh < StartKmh ? crossing(prevT, prevKmh, t, kmh, StartKmh) : t;
        m_launchElapsed = t - m_start;
        m_launchProgress = std::min(1.0, kmh / targetKmh());
        setLaunch("running");
        // A single jump past 100 finishes the run on the same sample.
    }
    if (m_launchState == "running") {
        if (still) {
            m_launchElapsed = 0;
            m_launchProgress = 0;
            setLaunch("ready");
            return;
        }
        const double target = targetKmh();
        if (kmh >= target) {
            const double finish = prevKmh < target ? crossing(prevT, prevKmh, t, kmh, target) : t;
            m_last = std::round((finish - m_start) * 10.0) / 10.0;
            m_launchElapsed = m_last;
            m_launchProgress = 1;
            if (m_best < 0 || m_last < m_best) {
                m_best = m_last;
                (m_units == "mph" ? m_bestMph : m_bestKmh) = m_best;
                save();
            }
            setLaunch("done");
            return;
        }
        if (t - m_start > GiveUpSeconds) {
            m_launchProgress = 0;
            setLaunch("waiting");
            return;
        }
        m_launchElapsed = t - m_start;
        m_launchProgress = kmh / target;
        emit launchChanged();
    }
}

void Instruments::tick(double now) {
    if (m_launchState != "running")
        return;
    m_launchElapsed = std::max(m_launchElapsed, now - m_start);
    emit launchChanged();
}

void Instruments::clearMotion() {
    m_motionT = -1;
    m_gLong = 0;
    m_gLat = 0;
    emit gChanged();
}

void Instruments::addMotion(double t, double kmh, double courseDeg, bool hasCourse) {
    const double dt = t - m_motionT;
    if (m_motionT >= 0 && dt > 0.05 && dt <= 3.0) {
        const double v0 = m_motionKmh / 3.6, v1 = kmh / 3.6;
        m_gLong = (v1 - v0) / dt / Gravity;
        // Turning needs a course on both samples and some speed; standing still, the GPS
        // course wanders.
        if (hasCourse && m_motionHasCourse && kmh > 10.0 && m_motionKmh > 10.0) {
            double turn = std::fmod(courseDeg - m_motionCourse + 540.0, 360.0) - 180.0;
            const double omega = turn * M_PI / 180.0 / dt;
            m_gLat = (v0 + v1) / 2.0 * omega / Gravity;
        } else {
            m_gLat = 0;
        }
        m_peakG = std::max(m_peakG, std::hypot(m_gLong, m_gLat));
        m_trail.append(QPointF(m_gLat, m_gLong));
        while (m_trail.size() > TrailLength)
            m_trail.removeFirst();
        emit gChanged();
    }
    m_motionT = t;
    m_motionKmh = kmh;
    m_motionCourse = courseDeg;
    m_motionHasCourse = hasCourse;
}

void Instruments::addAltitude(double, double metres) {
    m_altitudes.append(metres);
    while (m_altitudes.size() > AltitudeSamples)
        m_altitudes.removeFirst();
    // Climb over the last minute of samples, in metres.
    const int back = std::min<int>(60, m_altitudes.size() - 1);
    m_climb = back > 0 ? metres - m_altitudes.at(m_altitudes.size() - 1 - back) : 0;
    emit altitudeChanged();
}

// Metres between two points on a round Earth.
double Instruments::distance(double lat1, double lon1, double lat2, double lon2) {
    const double rad = M_PI / 180.0;
    const double dLat = (lat2 - lat1) * rad, dLon = (lon2 - lon1) * rad;
    const double a = std::pow(std::sin(dLat / 2), 2)
                     + std::cos(lat1 * rad) * std::cos(lat2 * rad) * std::pow(std::sin(dLon / 2), 2);
    return 2 * 6371000.0 * std::asin(std::sqrt(a));
}

void Instruments::addPosition(double t, double lat, double lon, double kmh) {
    if (m_tripStart == 0)
        m_tripStart = t;
    if (m_posT >= 0) {
        const double metres = distance(m_posLat, m_posLon, lat, lon);
        const double seconds = std::max(0.001, t - m_posT);
        // Under 300 km/h, and not GPS wander while standing still.
        if (metres / seconds < 83.0 && kmh > 1.0)
            m_tripMetres += metres;
    }
    m_posT = t;
    m_posLat = lat;
    m_posLon = lon;
    m_maxKmh = std::max(m_maxKmh, kmh);
    emit tripChanged();
}

void Instruments::resetTrip() {
    m_tripMetres = 0;
    m_maxKmh = 0;
    m_tripStart = m_posT >= 0 ? m_posT : 0;
    emit tripChanged();
}

QVariantList Instruments::gTrail() const {
    QVariantList list;
    for (const auto &p : m_trail)
        list.append(p);
    return list;
}

QVariantList Instruments::altitudes() const {
    QVariantList list;
    for (double a : m_altitudes)
        list.append(a);
    return list;
}

void Instruments::resetBest() {
    m_best = -1;
    (m_units == "mph" ? m_bestMph : m_bestKmh) = -1;
    save();
    emit launchChanged();
}

void Instruments::resetPeak() {
    m_peakG = 0;
    m_trail.clear();
    emit gChanged();
}

// Written beside the file and renamed, so a crash never leaves half a file.
void Instruments::save() const {
    QDir().mkpath(QFileInfo(m_stateFile).absolutePath());
    QSaveFile file(m_stateFile);
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(QJsonDocument(QJsonObject{{"units", m_units}, {"bestKmh", m_bestKmh}, {"bestMph", m_bestMph}})
                   .toJson(QJsonDocument::Compact));
    file.commit();
}
