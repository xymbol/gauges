#pragma once

#include <QElapsedTimer>
#include <QJsonObject>
#include <QLocalSocket>
#include <QObject>
#include <QVariantMap>
#include <QTimer>

#include "dashboard.h"
#include "instruments.h"

// The car, as carscreen's events socket describes it (carscreen libs/events/SPEC.md): one
// JSON object per line. Engine data comes the same way from an OBD source on its own socket,
// as `engine` events. Also plays a made-up drive (--demo) or a recorded file (--replay).
//
// Every field that arrives is reported to the Dashboard as a signal, so it can show the
// gauges the data allows.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(Instruments *instruments READ instruments CONSTANT)
    Q_PROPERTY(Dashboard *dashboard READ dashboard CONSTANT)
    // The OBD source's latest values: rpm, coolant_c, load_pct, throttle_pct, battery_v,
    // fuel_pct, intake_c, oil_c. Missing keys were never reported.
    Q_PROPERTY(QVariantMap engine READ engine NOTIFY engineChanged)
    Q_PROPERTY(bool obdConnected READ obdConnected NOTIFY carChanged)
    // "socket", "demo" or "replay".
    Q_PROPERTY(QString mode READ mode CONSTANT)
    Q_PROPERTY(bool connected READ connected NOTIFY carChanged)
    Q_PROPERTY(bool session READ session NOTIFY carChanged)
    Q_PROPERTY(QString carName READ carName NOTIFY carChanged)
    Q_PROPERTY(bool night READ night NOTIFY carChanged)
    Q_PROPERTY(double speed READ speed NOTIFY motionChanged)        // km/h, -1 when unknown
    Q_PROPERTY(bool speedFromCar READ speedFromCar NOTIFY motionChanged)
    Q_PROPERTY(QString gear READ gear NOTIFY motionChanged)
    Q_PROPERTY(double course READ course NOTIFY motionChanged)      // degrees, -1 when unknown
    Q_PROPERTY(bool fix READ fix NOTIFY motionChanged)
    Q_PROPERTY(int satellites READ satellites NOTIFY motionChanged)

public:
    explicit Backend(Instruments *instruments, Dashboard *dashboard, QObject *parent = nullptr);

    // Connects to carscreen's socket, and to the OBD source's when given, and keeps trying
    // while they are not there.
    void connectSocket(const QString &path, const QString &obdPath = {});
    // A made-up drive; with `obd`, made-up engine data too.
    void startDemo(bool obd = true);
    bool startReplay(const QString &path, double speed = 1.0);

    // One event line, as the socket sends it. Public for tests.
    void handleLine(const QByteArray &line);

    static QString defaultSocket();
    static QString defaultObdSocket();
    Dashboard *dashboard() const { return m_dashboard; }
    QVariantMap engine() const { return m_engine; }
    bool obdConnected() const { return m_obdConnected; }

    Instruments *instruments() const { return m_instruments; }
    QString mode() const { return m_mode; }
    bool connected() const { return m_connected; }
    bool session() const { return m_session; }
    QString carName() const { return m_carName; }
    bool night() const { return m_night; }
    double speed() const { return m_speed; }
    bool speedFromCar() const { return m_speedFromCar; }
    QString gear() const { return m_gear; }
    double course() const { return m_course; }
    bool fix() const { return m_fix; }
    int satellites() const { return m_satellites; }

signals:
    void carChanged();
    void motionChanged();
    void engineChanged();

private:
    void handle(const QJsonObject &event);
    void watch(QLocalSocket &socket, QByteArray &buffer, bool *connectedFlag);
    void demoStep();
    void replayStep();
    static double now();

    Instruments *m_instruments;
    Dashboard *m_dashboard;
    QLocalSocket m_obdSocket;
    QByteArray m_obdBuffer;
    QString m_obdPath;
    bool m_obdConnected = false, m_demoObd = true;
    QVariantMap m_engine;
    double m_demoCoolant = 45;
    QString m_mode = "socket";
    QString m_path;
    QLocalSocket m_socket;
    QTimer m_retry, m_tick, m_feed;
    QByteArray m_buffer;

    bool m_connected = false, m_session = false, m_night = false;
    QString m_carName;
    double m_speed = -1, m_course = -1;
    bool m_speedFromCar = false, m_fix = false;
    int m_satellites = 0;
    QString m_gear;
    // When the car's own speed sensor last spoke; GPS speed stands in when it is quiet.
    double m_carSpeedAt = -100;

    // Demo and replay.
    double m_demoT = 0, m_demoKmh = 0, m_demoCourse = 84, m_demoAlt = 25;
    QList<QJsonObject> m_replay;
    int m_replayIndex = 0;
    double m_replaySpeed = 1;
};
