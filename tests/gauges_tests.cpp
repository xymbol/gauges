#include <QDir>
#include <QJSEngine>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "dashboard.h"
#include "instruments.h"
#include "theme.h"
#include "translator.h"

class GaugesTests : public QObject {
    Q_OBJECT

private slots:
    // Samples once a second, as the cars send them: 0, 0, 30, 60, 90, 120 km/h. The clock
    // starts where the line from 0 to 30 crosses 1 km/h (t = 2.033) and stops where the line
    // from 90 to 120 crosses 100 (t = 5.333): 3.3 s.
    void launchInterpolatesStartAndFinish()
    {
        QTemporaryDir dir;
        Instruments in(dir.filePath("state.json"));
        QCOMPARE(in.launchState(), QString("waiting"));
        in.addSpeed(0, 0);
        QCOMPARE(in.launchState(), QString("ready"));
        in.addSpeed(1, 0);
        in.addSpeed(2, 30);
        QCOMPARE(in.launchState(), QString("running"));
        in.addSpeed(3, 60);
        in.addSpeed(4, 90);
        QCOMPARE(in.launchProgress(), 0.9);
        in.addSpeed(5, 120);
        QCOMPARE(in.launchState(), QString("done"));
        QCOMPARE(in.lastLaunch(), 3.3);
        QCOMPARE(in.bestLaunch(), 3.3);

        // The best time survives a restart.
        Instruments again(dir.filePath("state.json"));
        QCOMPARE(again.bestLaunch(), 3.3);
    }

    void launchNeedsAStopAndKeepsTheBest()
    {
        QTemporaryDir dir;
        Instruments in(dir.filePath("state.json"));
        in.addSpeed(0, 50); // moving at start: not armed
        QCOMPARE(in.launchState(), QString("waiting"));
        in.addSpeed(1, 0);
        in.addSpeed(2, 50);
        in.addSpeed(3, 100);
        // From 1 km/h (t = 1.02) to 100 (t = 3).
        QCOMPARE(in.lastLaunch(), 2.0);
        // A slower run does not replace the best.
        in.addSpeed(4, 0);
        in.addSpeed(5, 25);
        in.addSpeed(6, 50);
        in.addSpeed(7, 75);
        in.addSpeed(8, 100);
        QCOMPARE(in.lastLaunch(), 4.0);
        QCOMPARE(in.bestLaunch(), 2.0);
        // Stopping mid-run re-arms without a time.
        in.addSpeed(9, 0);
        in.addSpeed(10, 40);
        in.addSpeed(11, 0);
        QCOMPARE(in.launchState(), QString("ready"));
        QCOMPARE(in.lastLaunch(), 4.0);
    }

    void unitsSwitchTargetAndBest()
    {
        QTemporaryDir dir;
        Instruments in(dir.filePath("state.json"));
        in.addSpeed(0, 0);
        in.addSpeed(1, 50);
        in.addSpeed(2, 100);
        QCOMPARE(in.bestLaunch(), 2.0);
        in.toggleUnits();
        QCOMPARE(in.units(), QString("mph"));
        QCOMPARE(in.bestLaunch(), -1.0);
        QVERIFY(qAbs(in.targetKmh() - 96.56) < 0.01);
        // 60 mph (96.56 km/h) comes before 100 km/h: 3.02 to 4.93.
        in.addSpeed(3, 0);
        in.addSpeed(4, 50);
        in.addSpeed(5, 100);
        QCOMPARE(in.lastLaunch(), 1.9);
        Instruments again(dir.filePath("state.json"));
        QCOMPARE(again.units(), QString("mph"));
        again.toggleUnits();
        QCOMPARE(again.bestLaunch(), 2.0);
    }

    // 36 km/h to 72 km/h in a second is 10 m/s², about 1.02 g forward. A 10° turn in a
    // second at 72 km/h (20 m/s) is 20 * 0.1745 = 3.49 m/s², about 0.36 g to the right.
    void gMeterFromSpeedAndCourse()
    {
        QTemporaryDir dir;
        Instruments in(dir.filePath("state.json"));
        in.addMotion(0, 36, 90, true);
        in.addMotion(1, 72, 90, true);
        QVERIFY(qAbs(in.gLong() - 1.019) < 0.01);
        QCOMPARE(in.gLat(), 0.0);
        in.addMotion(2, 72, 100, true);
        QVERIFY(qAbs(in.gLat() - 0.356) < 0.01);
        QCOMPARE(in.gLong(), 0.0);
        // Across north: 355° to 5° is 10° right, not 350° left.
        in.addMotion(3, 72, 355, true);
        in.addMotion(4, 72, 5, true);
        QVERIFY(in.gLat() > 0.3);
        QVERIFY(in.peakG() >= 1.0);
        in.resetPeak();
        QCOMPARE(in.peakG(), 0.0);
    }

    void altitudeKeepsTheClimb()
    {
        QTemporaryDir dir;
        Instruments in(dir.filePath("state.json"));
        for (int i = 0; i <= 60; ++i)
            in.addAltitude(i, 100 + i * 0.5);
        QCOMPARE(in.altitude(), 130.0);
        QCOMPARE(in.climb(), 30.0);
    }

    // The car's speed sensor wins over GPS; GPS stands in once the sensor goes quiet.
    void backendPrefersTheCarsSpeed()
    {
        QTemporaryDir dir;
        Instruments in(dir.filePath("state.json"));
        Dashboard dash(dir.filePath("dashboard.json"), SRCDIR "gauges.json", dir.filePath("cars"));
        Backend backend(&in, &dash);
        backend.handleLine(R"({"event":"session","t":1,"state":"running","car":{"name":"CarPlay","model":"Demo 2020","manufacturer":null}})");
        QVERIFY(backend.session());
        QCOMPARE(backend.carName(), QString("Demo 2020"));
        backend.handleLine(R"({"event":"vehicle","t":10,"speed_kmh":47.2,"gear":"D"})");
        backend.handleLine(R"({"event":"location","t":10.5,"fix":true,"speed_kmh":45.0,"course_deg":338,"sats":9,"alt_m":25})");
        QCOMPARE(backend.speed(), 47.2);
        QVERIFY(backend.speedFromCar());
        QCOMPARE(backend.gear(), QString("D"));
        QCOMPARE(backend.course(), 338.0);
        QCOMPARE(in.altitude(), 25.0);
        backend.handleLine(R"({"event":"location","t":20,"fix":true,"speed_kmh":44.0})");
        QCOMPARE(backend.speed(), 44.0);
        QVERIFY(!backend.speedFromCar());
        backend.handleLine(R"({"event":"night_mode","t":21,"on":true})");
        QVERIFY(backend.night());
        backend.handleLine("not json");
        backend.handleLine(R"({"event":"session","t":22,"state":"stopped"})");
        QVERIFY(!backend.session());
    }

    void backendReadsTheSocket()
    {
        QTemporaryDir dir;
        QLocalServer server;
        const QString path = dir.filePath("events.sock");
        QVERIFY(server.listen(path));
        Instruments in(dir.filePath("state.json"));
        Dashboard dash(dir.filePath("dashboard.json"), SRCDIR "gauges.json", dir.filePath("cars"));
        Backend backend(&in, &dash);
        backend.connectSocket(path);
        QVERIFY(server.waitForNewConnection(2000));
        QLocalSocket *client = server.nextPendingConnection();
        client->write("{\"event\":\"hello\",\"t\":1}\n{\"event\":\"session\",\"t\":1,\"state\":\"running\",\"car\":{\"model\":\"Test\"}}\n{\"event\":\"vehicle\",\"t\":2,");
        client->write("\"speed_kmh\":12.5}\n");
        client->flush();
        QTRY_VERIFY(backend.connected());
        QTRY_COMPARE(backend.speed(), 12.5);
        QCOMPARE(backend.carName(), QString("Test"));
        client->disconnectFromServer();
        QTRY_VERIFY(!backend.connected());
        QVERIFY(!backend.session());
    }

    // Only gauges whose data has arrived show, in the set's order; the session's end clears
    // them; the chosen set is remembered.
    void dashboardShowsWhatTheDataAllows()
    {
        QTemporaryDir dir;
        Dashboard dash(dir.filePath("dashboard.json"), SRCDIR "gauges.json", dir.filePath("cars"));
        QCOMPARE(dash.set(), QString("auto"));
        QCOMPARE(dash.sets(), QStringList({"auto", "drive", "performance", "engine", "trip"}));
        QVERIFY(dash.gauges().isEmpty());
        dash.seen("speed.gps");
        dash.seen("course");
        QCOMPARE(dash.gauges(), QStringList({"speed", "launch", "gmeter", "heading"}));
        dash.seen("engine.rpm");
        dash.seen("engine.coolant");
        QCOMPARE(dash.gauges(), QStringList({"speed", "rpm", "launch", "gmeter", "coolant", "heading"}));
        QVERIFY(dash.canBeHero("speed"));
        QVERIFY(!dash.canBeHero("coolant"));

        dash.setSet("engine");
        QCOMPARE(dash.gauges(), QStringList({"rpm", "coolant", "speed"}));
        QVERIFY(dash.missing().contains("oil"));
        dash.clear();
        QVERIFY(dash.gauges().isEmpty());

        Dashboard again(dir.filePath("dashboard.json"), SRCDIR "gauges.json", dir.filePath("cars"));
        QCOMPARE(again.set(), QString("engine"));
        again.setSet("nonsense");
        QCOMPARE(again.set(), QString("engine"));
    }

    // Every gauge in a set exists, and every gauge says what it needs and how it looks.
    void catalogIsWhole()
    {
        QTemporaryDir dir;
        Dashboard dash(dir.filePath("dashboard.json"), SRCDIR "gauges.json", dir.filePath("cars"));
        const QStringList faces{"dial", "meter", "bar", "launch", "gmeter", "altitude", "trip", "heading", "gps"};
        for (const auto &set : dash.sets()) {
            dash.setSet(set);
            for (const auto &gauge : dash.missing()) {
                const auto spec = dash.spec(gauge);
                QVERIFY2(!spec.isEmpty(), qPrintable(set + ": " + gauge));
                QVERIFY2(faces.contains(spec.value("type").toString()), qPrintable(gauge));
                QVERIFY2(!spec.value("signals").toList().isEmpty(), qPrintable(gauge));
                if (spec.value("type") == "meter" || spec.value("type") == "bar")
                    QVERIFY2(spec.value("max").toDouble() > spec.value("min").toDouble(), qPrintable(gauge));
            }
        }
    }

    void engineEventsFeedTheDashboard()
    {
        QTemporaryDir dir;
        Instruments in(dir.filePath("state.json"));
        Dashboard dash(dir.filePath("dashboard.json"), SRCDIR "gauges.json", dir.filePath("cars"));
        Backend backend(&in, &dash);
        backend.handleLine(R"({"event":"engine","t":1,"rpm":2150,"coolant_c":89,"battery_v":14.1})");
        QCOMPARE(backend.engine().value("rpm").toDouble(), 2150.0);
        QCOMPARE(dash.gauges(), QStringList({"rpm", "coolant", "battery"}));
        backend.handleLine(R"({"event":"location","t":2,"fix":true,"lat":-34.6,"lon":-58.38,"speed_kmh":30,"course_deg":90,"alt_m":20})");
        QVERIFY(dash.gauges().contains("trip"));
        QVERIFY(dash.gauges().contains("altitude"));
        // A turbo car from carobd: boost and torque appear, near the top.
        backend.handleLine(R"({"event":"engine","t":3,"boost_kpa":-0.2,"boost_sensor_kpa":101,"torque_nm":14,"torque_ref_nm":230})");
        QCOMPARE(dash.gauges().mid(0, 3), QStringList({"speed", "rpm", "boost"}));
        QVERIFY(dash.gauges().contains("torque"));
        QCOMPARE(backend.engine().value("torque_ref_nm").toDouble(), 230.0);
    }

    // With the engine stopped, load and throttle are not live: blank, but their tiles stay.
    void engineOffBlanksLoadAndThrottle()
    {
        QTemporaryDir dir;
        Instruments in(dir.filePath("state.json"));
        Dashboard dash(dir.filePath("dashboard.json"), SRCDIR "gauges.json", dir.filePath("cars"));
        Backend backend(&in, &dash);
        backend.handleLine(R"({"event":"engine","t":1,"rpm":800,"load_pct":28,"throttle_pct":14})");
        QCOMPARE(backend.engine().value("load_pct").toDouble(), 28.0);
        backend.handleLine(R"({"event":"engine","t":2,"rpm":0,"load_pct":67,"throttle_pct":14,"coolant_c":66})");
        QVERIFY(!backend.engine().contains("load_pct"));
        QVERIFY(!backend.engine().contains("throttle_pct"));
        QCOMPARE(backend.engine().value("coolant_c").toDouble(), 66.0);
        QVERIFY(dash.gauges().contains("load"));
        QVERIFY(dash.gauges().contains("throttle"));
        backend.handleLine(R"({"event":"engine","t":3,"rpm":790,"load_pct":27,"throttle_pct":14})");
        QCOMPARE(backend.engine().value("load_pct").toDouble(), 27.0);
    }

    void staleLocationClearsMotion()
    {
        QTemporaryDir dir;
        Instruments in(dir.filePath("state.json"));
        Dashboard dash(dir.filePath("dashboard.json"), SRCDIR "gauges.json", dir.filePath("cars"));
        Backend backend(&in, &dash);
        backend.handleLine(R"({"event":"location","t":1000,"fix":true,"lat":-34.6,"lon":-58.38,"speed_kmh":30,"course_deg":90})");
        backend.handleLine(R"({"event":"location","t":1001,"fix":true,"lat":-34.6,"lon":-58.38,"speed_kmh":40,"course_deg":90})");
        QVERIFY(in.gLong() > 0);
        backend.handleLine(R"({"event":"location","t":1004,"fix":false,"speed_kmh":0.0,"stale":true})");
        QCOMPARE(in.gLong(), 0.0);
        QCOMPARE(backend.speed(), 0.0);
        backend.handleLine(R"({"event":"vehicle","t":1005,"speed_kmh":0.0,"gear":null,"stale":true})");
        QCOMPARE(backend.speed(), 0.0);
    }

    // carscreen and carobd send one stale event when their data stops; the gauges drop to
    // zero or blank instead of freezing.
    void staleEventsClearTheGauges()
    {
        QTemporaryDir dir;
        Instruments in(dir.filePath("state.json"));
        Dashboard dash(dir.filePath("dashboard.json"), SRCDIR "gauges.json", dir.filePath("cars"));
        Backend backend(&in, &dash);
        backend.handleLine(R"({"event":"vehicle","t":1,"speed_kmh":47.2,"gear":"D"})");
        backend.handleLine(R"({"event":"location","t":1,"fix":true,"speed_kmh":46,"course_deg":90})");
        backend.handleLine(R"({"event":"engine","t":1,"rpm":2150})");
        backend.handleLine(R"({"event":"vehicle","t":5,"speed_kmh":0.0,"gear":null,"stale":true})");
        QCOMPARE(backend.speed(), 0.0);
        QCOMPARE(backend.gear(), QString());
        backend.handleLine(R"({"event":"location","t":5,"source":"car","fix":false,"speed_kmh":0.0,"course_deg":null,"stale":true})");
        QVERIFY(!backend.fix());
        QCOMPARE(backend.course(), -1.0);
        backend.handleLine(R"({"event":"engine","t":5,"stale":true})");
        QVERIFY(backend.engine().isEmpty());
        // The gauges stay on screen for when the data comes back.
        QVERIFY(dash.gauges().contains("rpm"));
    }

    // A gauge in its danger zone for 2 s moves to the front, in any set, and leaves 5 s after
    // its value is back to normal.
    void alertsComeFirstAndClearSlowly()
    {
        QTemporaryDir dir;
        Dashboard dash(dir.filePath("dashboard.json"), SRCDIR "gauges.json", dir.filePath("cars"));
        dash.setSet("engine");
        for (const char *s : {"engine.rpm", "engine.coolant", "engine.oil", "engine.battery"})
            dash.seen(s);
        QCOMPARE(dash.gauges(), QStringList({"rpm", "coolant", "oil", "battery"}));
        dash.observe("battery", 11.0, 0);    // danger, but only just
        QVERIFY(dash.alerts().isEmpty());
        dash.observe("battery", 11.1, 2.5);
        QCOMPARE(dash.alerts(), QStringList({"battery"}));
        QCOMPARE(dash.gauges(), QStringList({"battery", "rpm", "coolant", "oil"}));
        dash.observe("battery", 13.9, 3);    // fine again, but not for long enough
        QCOMPARE(dash.alerts(), QStringList({"battery"}));
        dash.observe("battery", 14.0, 8.5);
        QVERIFY(dash.alerts().isEmpty());
        // A single odd reading does not raise one.
        dash.observe("coolant", 120, 10);
        dash.observe("coolant", 90, 11);
        dash.observe("coolant", 121, 12.5);
        QVERIFY(dash.alerts().isEmpty());
    }

    // Auto promotes the context's gauges after the large dial, and the context changes only
    // at clear moments.
    void contextReordersAuto()
    {
        QTemporaryDir dir;
        Dashboard dash(dir.filePath("dashboard.json"), SRCDIR "gauges.json", dir.filePath("cars"));
        for (const char *s : {"speed.car", "engine.rpm", "engine.boost", "engine.boostsensor", "engine.coolant",
                              "engine.fuel", "position"})
            dash.seen(s);
        const QStringList driving{"speed", "rpm", "boost", "launch", "coolant", "fuel", "trip"};
        QCOMPARE(dash.context(), QString("driving"));
        QCOMPARE(dash.gauges(), driving);
        dash.motion(0, 0, "P", 0, 800, -70);
        QCOMPARE(dash.context(), QString("driving"));  // not parked yet
        dash.motion(5.5, 0, "P", 0, 800, -70);
        QCOMPARE(dash.context(), QString("parked"));
        QCOMPARE(dash.gauges(), QStringList({"speed", "trip", "fuel", "coolant", "rpm", "boost", "launch"}));
        dash.motion(10, 40, "D", 85, 4800, 110);
        QCOMPARE(dash.context(), QString("spirited"));
        QCOMPARE(dash.gauges().mid(0, 3), QStringList({"speed", "rpm", "boost"}));
        dash.motion(30, 60, "D", 15, 2000, -20);
        QCOMPARE(dash.context(), QString("spirited"));  // still within 30 s of the pull
        dash.motion(41, 60, "D", 15, 2000, -20);
        QCOMPARE(dash.context(), QString("driving"));
    }

    // Boost from manifold pressure is only vacuum without a turbo: it shows once the car has
    // boosted (remembered per car, carobd's ranges count) or reports the turbo's own sensor.
    void boostWaitsForATurbo()
    {
        QTemporaryDir dir;
        Instruments in(dir.filePath("state.json"));
        Dashboard dash(dir.filePath("dashboard.json"), SRCDIR "gauges.json", dir.filePath("cars"));
        Backend backend(&in, &dash);
        backend.handleLine(R"({"event":"obd","t":1,"car":"NATURAL","ranges":{"boost_kpa":[-77,2]}})");
        backend.handleLine(R"({"event":"engine","t":1,"rpm":800,"boost_kpa":-56})");
        backend.handleLine(R"({"event":"engine","t":2,"rpm":4000,"boost_kpa":3})");
        QCOMPARE(dash.gauges(), QStringList({"rpm"}));
        backend.handleLine(R"({"event":"engine","t":3,"rpm":3000,"boost_kpa":40})");
        QCOMPARE(dash.gauges(), QStringList({"rpm", "boost"}));

        Dashboard again(dir.filePath("dashboard2.json"), SRCDIR "gauges.json", dir.filePath("cars"));
        Backend second(&in, &again);
        second.handleLine(R"({"event":"engine","t":1,"rpm":800,"boost_kpa":-56})");
        QCOMPARE(again.gauges(), QStringList({"rpm"}));
        second.handleLine(R"({"event":"obd","t":2,"car":"TURBO","ranges":{"boost_kpa":[-70,90]}})");
        QCOMPARE(again.gauges(), QStringList({"rpm", "boost"}));

        Dashboard sensor(dir.filePath("dashboard3.json"), SRCDIR "gauges.json", dir.filePath("cars"));
        Backend third(&in, &sensor);
        third.handleLine(R"({"event":"engine","t":1,"rpm":800,"boost_kpa":-56,"boost_sensor_kpa":45})");
        QCOMPARE(sensor.gauges(), QStringList({"rpm", "boost"}));
    }

    // Swapping the adapter to another vehicle: the last one's engine gauges and alerts go,
    // the car's own signals (speed, GPS) stay, and the new one's readings bring theirs back.
    void anotherVehicleStartsClean()
    {
        QTemporaryDir dir;
        Instruments in(dir.filePath("state.json"));
        Dashboard dash(dir.filePath("dashboard.json"), SRCDIR "gauges.json", dir.filePath("cars"));
        Backend backend(&in, &dash);
        backend.handleLine(R"({"event":"location","t":1,"fix":true,"lat":-34.6,"lon":-58.38,"speed_kmh":0,"course_deg":90,"alt_m":20})");
        backend.handleLine(R"({"event":"obd","t":1,"car":"TURBOCAR"})");
        backend.handleLine(R"({"event":"engine","t":1,"rpm":800,"coolant_c":120,"oil_c":95,"boost_kpa":-50,"boost_sensor_kpa":51})");
        backend.handleLine(R"({"event":"engine","t":4,"rpm":800,"coolant_c":120,"oil_c":95,"boost_kpa":-50,"boost_sensor_kpa":51})");
        QVERIFY(dash.gauges().contains("oil"));
        QVERIFY(dash.gauges().contains("boost"));
        QVERIFY(dash.alerts().contains("coolant"));

        backend.handleLine(R"({"event":"engine","t":5,"stale":true})");
        backend.handleLine(R"({"event":"obd","t":6,"car":"SCOOTER"})");
        QVERIFY(!dash.gauges().contains("oil"));
        QVERIFY(!dash.gauges().contains("rpm"));
        QVERIFY(dash.alerts().isEmpty());
        QVERIFY(dash.gauges().contains("trip"));
        backend.handleLine(R"({"event":"engine","t":6,"rpm":1900,"coolant_c":25,"boost_kpa":-54})");
        QVERIFY(dash.gauges().contains("rpm"));
        QVERIFY(!dash.gauges().contains("oil"));
        QVERIFY(!dash.gauges().contains("boost"));
    }

    // Per car: a gauge that never moves drops to the end of Auto, ranges widen to what the
    // car shows, and both survive a restart. Another car starts fresh.
    void learnsEachCar()
    {
        QTemporaryDir dir;
        {
            Dashboard dash(dir.filePath("dashboard.json"), SRCDIR "gauges.json", dir.filePath("cars"));
            dash.setCar("vin-8ADTEST");
            for (const char *s : {"speed.car", "engine.rpm", "engine.intake", "engine.boost"})
                dash.seen(s);
            for (int i = 0; i < Dashboard::FlatSamples; ++i) {
                dash.observe("intake", 30, i);
                dash.observe("rpm", 800 + i * 50, i);
            }
            dash.observe("boost", 230, 70);
            // A car reaching 220 km/h widens the speedometer to 220.
            dash.observe("speed", 220, 71);
            QCOMPARE(dash.range("speed").value("max").toDouble(), 220.0);
            QCOMPARE(dash.range("boost").value("max").toDouble(), 250.0);
            QCOMPARE(dash.range("rpm").value("max").toDouble(), 8000.0);  // inside its range: unchanged
            QVERIFY(!dash.flat("intake"));                                 // applied when parked
            dash.motion(80, 0, "P", 0, 800, 0);
            dash.motion(86, 0, "P", 0, 800, 0);
            QVERIFY(dash.flat("intake"));
            QVERIFY(!dash.flat("rpm"));
            QCOMPARE(dash.gauges().last(), QString("intake"));
            // carobd's learned ranges widen too.
            dash.learnRanges({{"coolant_c", QVariantList{20.0, 136.0}}});
            QCOMPARE(dash.range("coolant").value("max").toDouble(), 140.0);
        }
        Dashboard again(dir.filePath("dashboard.json"), SRCDIR "gauges.json", dir.filePath("cars"));
        again.setCar("vin-8ADTEST");
        QVERIFY(again.flat("intake"));
        QCOMPARE(again.range("speed").value("max").toDouble(), 220.0);
        QCOMPARE(again.speedCurve(), QString("linear"));
        again.toggleSpeedCurve();
        QCOMPARE(Dashboard(dir.filePath("dashboard.json"), SRCDIR "gauges.json", dir.filePath("cars")).speedCurve(),
                 QString("progressive"));
        QCOMPARE(again.range("boost").value("max").toDouble(), 250.0);
        again.setCar("vin-JTDOTHER");
        QVERIFY(!again.flat("intake"));
        QCOMPARE(again.range("boost").value("max").toDouble(), 200.0);
    }

    // Torque shows in lb-ft with the imperial units, as cars in the US report it.
    void unitsConvertTorque()
    {
        QFile file(SRCDIR "Units.js");
        QVERIFY(file.open(QIODevice::ReadOnly));
        QJSEngine js;
        js.evaluate(QString::fromUtf8(file.readAll()).remove(".pragma library"));
        const QJSValue spec = js.evaluate("({quantity: 'torque', min: 0, max: 300})");
        QCOMPARE(js.globalObject().property("unit").call({spec, false}).toString(), QString("Nm"));
        QCOMPARE(js.globalObject().property("unit").call({spec, true}).toString(), QString("lb-ft"));
        QCOMPARE(js.globalObject().property("convert").call({"torque", 300, false}).toNumber(), 300.0);
        QCOMPARE(qRound(js.globalObject().property("convert").call({"torque", 300, true}).toNumber()), 221);
    }

    void tripCountsMovingDistance()
    {
        QTemporaryDir dir;
        Instruments in(dir.filePath("state.json"));
        in.addPosition(0, 0, 0, 0);
        in.addPosition(1, 0.0001, 0, 40); // about 11 m
        in.addPosition(2, 0.0001, 0, 0);  // standing
        in.addPosition(3, 1.0, 0, 40);    // a jump no car makes
        QVERIFY(qAbs(in.tripMetres() - 11.1) < 0.2);
        QCOMPARE(in.maxKmh(), 40.0);
        in.resetTrip();
        QCOMPARE(in.tripMetres(), 0.0);
    }

    // The roles the car apps share, from a theme's colors.toml: Flexoki Light's real values.
    void themeReadsTheRoles()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        QFile colors(dir.path() + "/theme/colors.toml");
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write(
              "mode = \"light\"\naccent = \"#205EA6\"\nmuted = \"#B7B5AC\"\nbackground = \"#FFFCF0\"\n"
              "lighter_background = \"#E6E4D9\"\nforeground = \"#100F0F\"\nbright_foreground = \"#100F0F\"\n"
              "red = \"#D14D41\"\nyellow = \"#D0A215\"\ngreen = \"#879A39\"\nblue = \"#205EA6\"\ncyan = \"#24837B\"\n");
        colors.close();
        Theme theme(dir.path());
        QVERIFY(theme.light());
        QCOMPARE(theme.background(), QString("#FFFCF0"));
        QCOMPARE(theme.surface(), QString("#E6E4D9"));
        QCOMPARE(theme.text(), QString("#100F0F"));
        QCOMPARE(theme.track(), QString("#B7B5AC"));
        QCOMPARE(theme.cold(), QString("#24837B"));  // cyan, not the accent's blue
        QCOMPARE(theme.danger(), QString("#D14D41"));
        // A third of the way from the text to the panel.
        QCOMPARE(theme.label(), QString("#5b5a56"));
        // No Omarchy: the dark fallbacks.
        QTemporaryDir empty;
        Theme fallback(empty.path());
        QVERIFY(!fallback.light());
        QCOMPARE(fallback.background(), QString("#0e0e10"));
    }

    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
    }

    void themeReadsAccent()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        QFile colors(dir.path() + "/theme/colors.toml");
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write("accent = \"#112233\"\n");
        colors.close();
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
    }

    void translatorFallsBackToEnglish()
    {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Altitude").isNull());
    }
};

QTEST_MAIN(GaugesTests)
#include "gauges_tests.moc"
