#pragma once

#include <QObject>
#include <QPointF>
#include <QVariantList>

// The instruments, from the car's speed, course, and altitude. No I/O apart from a small
// state file (units and best times), so tests feed it samples directly.
//
// Speeds come in as km/h; QML converts for display. In mph the timer runs 0 to 60 mph, with
// its own best time.
//
// The cars report about once a second, so the 0 to 100 time is interpolated between samples
// and good to a few tenths, not hundredths.
class Instruments : public QObject {
    Q_OBJECT
    // "kmh" or "mph", remembered between runs. The cars do not say which they use.
    Q_PROPERTY(QString units READ units NOTIFY unitsChanged)
    // The timer's target in km/h: 100, or 60 mph.
    Q_PROPERTY(double targetKmh READ targetKmh NOTIFY unitsChanged)
    // "waiting" (moving; stop to arm), "ready" (stopped, armed), "running", "done".
    Q_PROPERTY(QString launchState READ launchState NOTIFY launchChanged)
    // Seconds since the start while running; the result once done.
    Q_PROPERTY(double launchElapsed READ launchElapsed NOTIFY launchChanged)
    // How far to the target, 0 to 1, while running.
    Q_PROPERTY(double launchProgress READ launchProgress NOTIFY launchChanged)
    Q_PROPERTY(double bestLaunch READ bestLaunch NOTIFY launchChanged)   // -1 when none
    Q_PROPERTY(double lastLaunch READ lastLaunch NOTIFY launchChanged)   // -1 when none
    Q_PROPERTY(double gLong READ gLong NOTIFY gChanged)
    Q_PROPERTY(double gLat READ gLat NOTIFY gChanged)
    Q_PROPERTY(double peakG READ peakG NOTIFY gChanged)
    Q_PROPERTY(QVariantList gTrail READ gTrail NOTIFY gChanged)
    Q_PROPERTY(QVariantList altitudes READ altitudes NOTIFY altitudeChanged)
    Q_PROPERTY(double altitude READ altitude NOTIFY altitudeChanged)
    Q_PROPERTY(double climb READ climb NOTIFY altitudeChanged)
    // The trip since the session started (or the last reset): metres, start time, top speed.
    Q_PROPERTY(double tripMetres READ tripMetres NOTIFY tripChanged)
    Q_PROPERTY(double tripStart READ tripStart NOTIFY tripChanged)
    Q_PROPERTY(double maxKmh READ maxKmh NOTIFY tripChanged)

public:
    // Below this the car counts as stopped; crossing it starts the clock.
    static constexpr double StartKmh = 1.0;
    static constexpr double KmhPerMph = 1.609344;
    // A run that has not reached the target by now is dropped.
    static constexpr double GiveUpSeconds = 60.0;
    static constexpr int TrailLength = 30;
    static constexpr int AltitudeSamples = 600;

    explicit Instruments(const QString &stateFile = {}, QObject *parent = nullptr);

    QString units() const { return m_units; }
    double targetKmh() const { return m_units == "mph" ? 60 * KmhPerMph : 100.0; }
    Q_INVOKABLE void toggleUnits();
    QString launchState() const { return m_launchState; }
    double launchElapsed() const { return m_launchElapsed; }
    double launchProgress() const { return m_launchProgress; }
    double bestLaunch() const { return m_best; }
    double lastLaunch() const { return m_last; }
    double gLong() const { return m_gLong; }
    double gLat() const { return m_gLat; }
    double peakG() const { return m_peakG; }
    QVariantList gTrail() const;
    QVariantList altitudes() const;
    double altitude() const { return m_altitudes.isEmpty() ? 0 : m_altitudes.last(); }
    double climb() const { return m_climb; }

    // The speed the launch timer runs on: the car's sensor when it has one, else GPS.
    void addSpeed(double t, double kmh);
    // A GPS sample: speed and course give the G-meter, altitude the profile.
    void addMotion(double t, double kmh, double courseDeg, bool hasCourse);
    void addAltitude(double t, double metres);
    // A GPS fix, for the trip's distance.
    void addPosition(double t, double lat, double lon, double kmh);
    double tripMetres() const { return m_tripMetres; }
    double tripStart() const { return m_tripStart; }
    double maxKmh() const { return m_maxKmh; }
    Q_INVOKABLE void resetTrip();
    static double distance(double lat1, double lon1, double lat2, double lon2);
    // Advances the running clock between samples.
    void tick(double now);
    void clearMotion();

    Q_INVOKABLE void resetBest();
    Q_INVOKABLE void resetPeak();

signals:
    void unitsChanged();
    void launchChanged();
    void gChanged();
    void altitudeChanged();
    void tripChanged();

private:
    void setLaunch(const QString &state);
    void save() const;

    QString m_stateFile;
    QString m_units = "kmh";
    // Best times by units, in seconds.
    double m_bestKmh = -1, m_bestMph = -1;
    QString m_launchState = "waiting";
    double m_launchElapsed = 0, m_launchProgress = 0, m_best = -1, m_last = -1;
    double m_start = 0, m_lastT = -1, m_lastKmh = 0;

    double m_gLong = 0, m_gLat = 0, m_peakG = 0;
    double m_motionT = -1, m_motionKmh = 0, m_motionCourse = 0;
    bool m_motionHasCourse = false;
    QList<QPointF> m_trail;

    double m_tripMetres = 0, m_tripStart = 0, m_maxKmh = 0;
    double m_posT = -1, m_posLat = 0, m_posLon = 0;

    QList<double> m_altitudes;
    double m_climb = 0;
};
