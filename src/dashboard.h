#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QVariantMap>

// Which gauges to show, in order. Gauges and sets are defined in gauges.json: each gauge has
// a type (its face), the signals it needs, a range, a unit and zones; each set lists gauges
// by relevance. Only gauges whose data has arrived this session are shown.
//
// The order changes for three reasons only, so the screen stays calm while driving:
//
// - Alerts: a gauge in a danger zone for 2 s moves to the front, in every set, and stays
//   there until it has been out of the zone for 5 s.
// - Context (Auto only): parked, driving or spirited, from speed, gear, throttle, rpm and
//   boost. Each promotes the gauges gauges.json lists for it. The context changes only at
//   clear moments: parked after 5 s stopped, spirited from a hard pull until 30 s after it.
// - Learning (Auto only): per car, gauges whose values never move drop to the end, and a
//   gauge's range widens to cover what the car has shown. Kept between sessions, applied when
//   the session starts and whenever the car parks.
//
// Signals are names such as "speed.car" or "engine.rpm" (see Backend). Once seen, a signal
// stays available until the session ends, so a gap in the data does not reshuffle the screen.
class Dashboard : public QObject {
    Q_OBJECT
    // A set id from gauges.json; remembered between runs.
    Q_PROPERTY(QString set READ set NOTIFY changed)
    Q_PROPERTY(QStringList sets READ sets CONSTANT)
    // The set's gauges whose data is available, in the order to show them.
    Q_PROPERTY(QStringList gauges READ gauges NOTIFY changed)
    // The set's gauges still waiting for data.
    Q_PROPERTY(QStringList missing READ missing NOTIFY changed)
    Q_PROPERTY(QStringList alerts READ alerts NOTIFY changed)
    // "parked", "driving" or "spirited".
    Q_PROPERTY(QString context READ context NOTIFY changed)
    // Bumped when a learned range widens, for bindings that read range().
    Q_PROPERTY(int rangesVersion READ rangesVersion NOTIFY rangesChanged)
    // The car the learning is for (a VIN from carobd, or carscreen's model), empty if none.
    Q_PROPERTY(QString car READ car NOTIFY changed)
    // The speedometer's curve, "linear" or "progressive"; remembered between runs.
    Q_PROPERTY(QString speedCurve READ speedCurve NOTIFY changed)

public:
    // Seconds in a danger zone before an alert, and out of it before the alert ends.
    static constexpr double AlertAfter = 2.0;
    static constexpr double AlertClearAfter = 5.0;
    static constexpr double ParkedAfter = 5.0;
    static constexpr double SpiritedFor = 30.0;
    // Samples before a gauge can count as never moving, and how little it must move: a
    // share of its gauge's span.
    static constexpr int FlatSamples = 60;
    static constexpr double FlatShare = 0.03;

    // `profileDir` holds the per-car learning (tests pass a temp directory).
    explicit Dashboard(const QString &stateFile = {}, const QString &catalogFile = ":/gauges.json",
                       const QString &profileDir = {}, QObject *parent = nullptr);
    ~Dashboard() override;

    QString set() const { return m_set; }
    QStringList sets() const { return m_setOrder; }
    QStringList gauges() const;
    QStringList missing() const;
    QStringList alerts() const { return m_alertOrder; }
    QString context() const { return m_context; }
    int rangesVersion() const { return m_rangesVersion; }
    QString car() const { return m_car; }
    QString speedCurve() const { return m_speedCurve; }
    Q_INVOKABLE void toggleSpeedCurve();
    bool available(const QString &gauge) const;
    bool flat(const QString &gauge) const { return m_flats.contains(gauge); }

    // A gauge's definition from gauges.json, for its face.
    Q_INVOKABLE QVariantMap spec(const QString &gauge) const;
    // The gauge's range in metric, widened to what this car has shown: {min, max}.
    Q_INVOKABLE QVariantMap range(const QString &gauge) const;
    Q_INVOKABLE QString setTitle(const QString &set) const;
    Q_INVOKABLE bool canBeHero(const QString &gauge) const;
    Q_INVOKABLE void setSet(const QString &set);
    // The gauge that shows an engine field ("coolant" for coolant_c), empty if none.
    QString gaugeForKey(const QString &key) const;

    // A signal has arrived.
    void seen(const QString &signal);
    // A gauge's value (metric) at time t (seconds): alerts and learning.
    void observe(const QString &gauge, double value, double t);
    // The car's motion at time t, for the context. NaN for what is not known.
    void motion(double t, double kmh, const QString &gear, double throttlePct, double rpm, double boostKpa);
    // Which car this is: learning loads its profile. Empty for none.
    void setCar(const QString &car);
    // Ranges another source learned (carobd): {engine key: [min, max]}.
    void learnRanges(const QVariantMap &ranges);
    // The session ended: start over with no signals, and keep what was learned.
    void clear();

signals:
    void changed();
    void rangesChanged();

private:
    struct Learned {
        double min = 0, max = 0;
        int samples = 0;
    };
    void save() const;
    void saveProfile();
    void loadProfile();
    void settle();
    void widen(const QString &gauge, double value);
    void setContext(const QString &context);
    QString profilePath() const;

    QString m_stateFile, m_profileDir;
    QHash<QString, QJsonObject> m_gauges;
    QHash<QString, QJsonObject> m_sets;
    QHash<QString, QStringList> m_contexts;
    QStringList m_setOrder;
    QString m_set = "auto";
    QString m_speedCurve = "linear";
    QSet<QString> m_signals;

    // Alerts: when each gauge entered and left its danger zone.
    QHash<QString, double> m_dangerSince, m_safeSince;
    QStringList m_alertOrder;

    // Context.
    QString m_context = "driving";
    double m_stoppedSince = -1, m_lastHard = -1;

    // Learning, per car.
    QString m_car;
    QHash<QString, Learned> m_learned;
    QSet<QString> m_flats;
    // The tidied range each widened gauge last showed, so only a real change is news.
    QHash<QString, QVariantMap> m_shownRanges;
    int m_rangesVersion = 0;
    double m_lastSave = 0;
};
