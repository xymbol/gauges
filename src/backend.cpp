#include "backend.h"

#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QtNumeric>
#include <cmath>
#include <unistd.h>

namespace {
// The car's speed sensor wins over GPS while it has spoken in this many seconds.
constexpr double CarSpeedFresh = 3.0;
} // namespace

Backend::Backend(Instruments *instruments, Dashboard *dashboard, QObject *parent)
    : QObject(parent), m_instruments(instruments), m_dashboard(dashboard) {
    m_retry.setInterval(2000);
    connect(&m_retry, &QTimer::timeout, this, [this] {
        if (m_socket.state() == QLocalSocket::UnconnectedState)
            m_socket.connectToServer(m_path);
        if (!m_obdPath.isEmpty() && m_obdSocket.state() == QLocalSocket::UnconnectedState)
            m_obdSocket.connectToServer(m_obdPath);
    });
    watch(m_socket, m_buffer, &m_connected);
    watch(m_obdSocket, m_obdBuffer, &m_obdConnected);
    connect(&m_obdSocket, &QLocalSocket::disconnected, this, [this] {
        m_engine.clear();
        emit engineChanged();
    });
    connect(&m_socket, &QLocalSocket::disconnected, this, [this] {
        m_session = false;
        m_dashboard->clear();
        emit carChanged();
    });
    // The 0 to 100 clock runs between the once-a-second samples.
    m_tick.setInterval(100);
    connect(&m_tick, &QTimer::timeout, this, [this] { m_instruments->tick(now()); });
    m_tick.start();
}

void Backend::watch(QLocalSocket &socket, QByteArray &buffer, bool *connectedFlag) {
    connect(&socket, &QLocalSocket::connected, this, [this, connectedFlag] {
        *connectedFlag = true;
        emit carChanged();
    });
    connect(&socket, &QLocalSocket::disconnected, this, [this, &buffer, connectedFlag] {
        *connectedFlag = false;
        buffer.clear();
        emit carChanged();
    });
    connect(&socket, &QLocalSocket::readyRead, this, [this, &socket, &buffer] {
        buffer += socket.readAll();
        qsizetype end;
        while ((end = buffer.indexOf('\n')) >= 0) {
            handleLine(buffer.left(end));
            buffer.remove(0, end + 1);
        }
    });
}

static QString runtimeDir() {
    QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    return runtime.isEmpty() ? QString("/run/user/%1").arg(getuid()) : runtime;
}

QString Backend::defaultSocket() {
    return runtimeDir() + "/carscreen/events.sock";
}

// Provisional: where an OBD source would publish `engine` events; none exists yet.
QString Backend::defaultObdSocket() {
    return runtimeDir() + "/carscreen/obd.sock";
}

double Backend::now() {
    return QDateTime::currentMSecsSinceEpoch() / 1000.0;
}

void Backend::connectSocket(const QString &path, const QString &obdPath) {
    m_mode = "socket";
    m_path = path;
    m_obdPath = obdPath;
    m_socket.connectToServer(m_path);
    if (!m_obdPath.isEmpty())
        m_obdSocket.connectToServer(m_obdPath);
    m_retry.start();
}

void Backend::handleLine(const QByteArray &line) {
    const auto document = QJsonDocument::fromJson(line);
    if (document.isObject())
        handle(document.object());
}

void Backend::handle(const QJsonObject &e) {
    const QString kind = e.value("event").toString();
    const double t = e.value("t").toDouble(now());
    if (kind == "obd") {
        // carobd names the car by its VIN and shares the ranges it has learned for it.
        const QString car = e.value("car").toString();
        if (!car.isEmpty() && car != "unknown")
            m_dashboard->setCar("vin-" + car);
        m_dashboard->learnRanges(e.value("ranges").toObject().toVariantMap());
    } else if (kind == "session") {
        m_session = e.value("state").toString() == "running";
        if (!m_session)
            m_dashboard->clear();
        const auto car = e.value("car").toObject();
        m_carName.clear();
        for (const char *key : {"manufacturer", "model", "name"}) {
            const QString value = car.value(key).toString();
            if (!value.isEmpty()) {
                m_carName = value;
                break;
            }
        }
        // Without carobd's VIN, the model carscreen reports names the car for learning.
        if (m_session && !m_carName.isEmpty() && !m_dashboard->car().startsWith("vin-"))
            m_dashboard->setCar("model-" + m_carName);
        emit carChanged();
    } else if (kind == "night_mode") {
        m_night = e.value("on").toBool();
        emit carChanged();
    } else if (kind == "engine" && e.value("stale").toBool()) {
        // The OBD adapter went away: blank the engine gauges rather than freeze them.
        m_engine.clear();
        emit engineChanged();
    } else if (kind == "vehicle") {
        const auto kmh = e.value("speed_kmh");
        if (kmh.isDouble()) {
            m_dashboard->seen("speed.car");
            m_carSpeedAt = t;
            m_speed = kmh.toDouble();
            m_speedFromCar = true;
            m_instruments->addSpeed(t, m_speed);
        }
        m_gear = e.value("gear").toString();
        emit motionChanged();
    } else if (kind == "location") {
        // carscreen sends a stale location after 3 s without samples (libs/events).
        if (e.value("stale").toBool())
            m_instruments->clearMotion();
        m_fix = e.value("fix").toBool();
        m_satellites = e.value("sats").toInt();
        const auto kmh = e.value("speed_kmh"), course = e.value("course_deg"), alt = e.value("alt_m");
        m_course = course.isDouble() ? course.toDouble() : -1;
        m_dashboard->seen("fix");
        if (course.isDouble())
            m_dashboard->seen("course");
        const auto lat = e.value("lat"), lon = e.value("lon");
        if (m_fix && lat.isDouble() && lon.isDouble()) {
            m_dashboard->seen("position");
            m_instruments->addPosition(t, lat.toDouble(), lon.toDouble(), kmh.toDouble());
        }
        if (kmh.isDouble()) {
            m_dashboard->seen("speed.gps");
            m_instruments->addMotion(t, kmh.toDouble(), course.toDouble(), course.isDouble());
            if (t - m_carSpeedAt > CarSpeedFresh) {
                m_speed = kmh.toDouble();
                m_speedFromCar = false;
                m_instruments->addSpeed(t, m_speed);
            }
        }
        if (alt.isDouble()) {
            m_dashboard->seen("altitude");
            m_instruments->addAltitude(t, alt.toDouble());
        }
        emit motionChanged();
    } else if (kind == "engine") {
        // The signal names drop the unit: engine.coolant for coolant_c.
        static const QList<QPair<QString, QString>> fields{
            {"rpm", "rpm"}, {"coolant_c", "coolant"}, {"load_pct", "load"}, {"throttle_pct", "throttle"},
            {"battery_v", "battery"}, {"fuel_pct", "fuel"}, {"intake_c", "intake"},
            {"oil_c", "oil"}, {"boost_kpa", "boost"}, {"boost_sensor_kpa", "boostsensor"}, {"torque_nm", "torque"},
            {"torque_ref_nm", "torqueref"}};
        // With the engine stopped the ECU still reports load and throttle, but they are not
        // live (load follows the unpumped manifold, about 67 %): blank them, keep the tiles.
        const bool stopped = e.value("rpm").isDouble() && e.value("rpm").toDouble() == 0;
        for (const auto &[key, signal] : fields) {
            const auto value = e.value(key);
            if (stopped && (key == "load_pct" || key == "throttle_pct")) {
                if (value.isDouble())
                    m_dashboard->seen("engine." + signal);
                m_engine.remove(key);
                continue;
            }
            if (value.isDouble()) {
                m_engine.insert(key, value.toDouble());
                m_dashboard->seen("engine." + signal);
                const QString gauge = m_dashboard->gaugeForKey(key);
                if (!gauge.isEmpty())
                    m_dashboard->observe(gauge, value.toDouble(), t);
            }
        }
        emit engineChanged();
    }
    // Speed for alerts and learning, and the car's motion for the context.
    if (kind == "vehicle" || kind == "location" || kind == "engine") {
        if (kind != "engine" && m_speed >= 0)
            m_dashboard->observe("speed", m_speed, t);
        const auto engine = [this](const char *key) { return m_engine.value(key, qQNaN()).toDouble(); };
        m_dashboard->motion(t, m_speed >= 0 ? m_speed : qQNaN(), m_gear, engine("throttle_pct"), engine("rpm"),
                            engine("boost_kpa"));
    }
}

// A made-up drive, five samples a second: a 0 to 100 run, cruising with bends, braking, a
// stop, over and over.
void Backend::startDemo(bool obd) {
    m_mode = "demo";
    m_demoObd = obd;
    m_connected = true;
    handle({{"event", "session"}, {"t", now()}, {"state", "running"},
            {"car", QJsonObject{{"model", "Demo car"}}}});
    handle({{"event", "night_mode"}, {"t", now()}, {"on", false}});
    m_feed.setInterval(200);
    connect(&m_feed, &QTimer::timeout, this, &Backend::demoStep);
    m_feed.start();
}

void Backend::demoStep() {
    const double dt = 0.2;
    m_demoT += dt;
    const double phase = std::fmod(m_demoT, 70.0);
    double accel; // m/s²
    if (phase < 5)
        accel = m_demoKmh > 0 ? -3 : 0;            // stopped
    else if (phase < 15)
        accel = m_demoKmh < 112 ? 3.4 : 0;         // a launch, about 8 s to 100
    else if (phase < 40)
        accel = (90 - m_demoKmh) * 0.2;            // settle to 90
    else if (phase < 55)
        accel = (60 - m_demoKmh) * 0.3;            // slow for the bends
    else
        accel = m_demoKmh > 0 ? -4 : 0;            // brake to a stop
    m_demoKmh = std::max(0.0, m_demoKmh + accel * 3.6 * dt);
    const double turnRate = phase >= 40 && phase < 55 ? 12 * std::sin((phase - 40) / 2.0) : 0; // °/s
    m_demoCourse = std::fmod(m_demoCourse + turnRate * dt + 360, 360);
    m_demoAlt += std::sin(m_demoT / 9.0) * 0.15;

    const double t = now();
    handle({{"event", "vehicle"}, {"t", t}, {"speed_kmh", std::round(m_demoKmh * 10) / 10},
            {"gear", m_demoKmh > 0 ? "D" : "P"}});
    // Somewhere made up, moving with the course.
    static double lat = -34.6037, lon = -58.3816;
    const double metres = m_demoKmh / 3.6 * dt, rad = m_demoCourse * M_PI / 180;
    lat += metres * std::cos(rad) / 111320.0;
    lon += metres * std::sin(rad) / (111320.0 * std::cos(lat * M_PI / 180));
    handle({{"event", "location"}, {"t", t}, {"fix", true}, {"sats", 9}, {"lat", lat}, {"lon", lon},
            {"speed_kmh", std::round(m_demoKmh * 10) / 10}, {"course_deg", m_demoCourse},
            {"alt_m", m_demoAlt}});
    if (m_demoObd) {
        // A five-speed box, idling at 800 rpm.
        static const double rpmPerKmh[] = {0, 120, 75, 52, 40, 32};
        const int gear = m_demoKmh < 1 ? 0 : m_demoKmh < 25 ? 1 : m_demoKmh < 40 ? 2 : m_demoKmh < 58 ? 3
                       : m_demoKmh < 75 ? 4 : 5;
        const double rpm = gear ? std::max(900.0, m_demoKmh * rpmPerKmh[gear]) : 800;
        m_demoCoolant = std::min(90.0, m_demoCoolant + 0.05);
        handle({{"event", "engine"}, {"t", t}, {"rpm", std::round(rpm)}, {"coolant_c", std::round(m_demoCoolant)},
                {"load_pct", std::round(std::clamp(25 + accel * 15, 10.0, 95.0))},
                {"throttle_pct", std::round(std::clamp(accel * 20, 0.0, 100.0))},
                {"battery_v", 14.1}, {"fuel_pct", std::round((62 - m_demoT / 600) * 10) / 10}, {"intake_c", 28},
                {"oil_c", std::round(std::max(40.0, m_demoCoolant + 8 - 30 * std::exp(-m_demoT / 120)))},
                // A small turbo: vacuum off throttle, boost under power.
                {"boost_kpa", std::round(std::clamp(-60 + accel * 50, -70.0, 120.0))},
                {"torque_nm", std::round(std::clamp(30 + accel * 55, 0.0, 230.0))}, {"torque_ref_nm", 230}});
    }
}

// Plays a recorded events file at its own pace, times `speed`, over and over; times are moved
// to now so the instruments see a live drive.
bool Backend::startReplay(const QString &path, double speed) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    while (!file.atEnd()) {
        const auto document = QJsonDocument::fromJson(file.readLine());
        if (document.isObject())
            m_replay.append(document.object());
    }
    if (m_replay.isEmpty())
        return false;
    m_mode = "replay";
    m_connected = true;
    m_replaySpeed = speed > 0 ? speed : 1;
    m_feed.setSingleShot(true);
    connect(&m_feed, &QTimer::timeout, this, &Backend::replayStep);
    m_feed.start(0);
    return true;
}

void Backend::replayStep() {
    auto event = m_replay.at(m_replayIndex);
    const double t = event.value("t").toDouble();
    event.insert("t", now());
    handle(event);
    m_replayIndex = (m_replayIndex + 1) % m_replay.size();
    const double next = m_replay.at(m_replayIndex).value("t").toDouble();
    const double wait = m_replayIndex == 0 ? 1.0 : std::clamp((next - t) / m_replaySpeed, 0.0, 10.0);
    m_feed.start(int(wait * 1000));
}
