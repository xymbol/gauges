#pragma once

#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QProcess>
#include <QTimer>

// The Omarchy theme, live. Besides the accent and window rounding, the colour roles the car
// apps (gauges, carview; cartop reads the same file) share, so they look alike in every
// theme: from ~/.local/state/omarchy/current/theme/colors.toml, with dark fallbacks.
//
//   background  the screen          surface  panels         text   values
//   label       titles and labels   track    unfilled arcs, bars, minor ticks
//   cold, warn, danger, ok          zones and states        light  a light theme
//
// Keep this file the same in every car app.
class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString accent READ accent NOTIFY changed)
    Q_PROPERTY(QString background READ background NOTIFY changed)
    Q_PROPERTY(QString surface READ surface NOTIFY changed)
    Q_PROPERTY(QString text READ text NOTIFY changed)
    Q_PROPERTY(QString label READ label NOTIFY changed)
    Q_PROPERTY(QString track READ track NOTIFY changed)
    Q_PROPERTY(QString cold READ cold NOTIFY changed)
    Q_PROPERTY(QString warn READ warn NOTIFY changed)
    Q_PROPERTY(QString danger READ danger NOTIFY changed)
    Q_PROPERTY(QString ok READ ok NOTIFY changed)
    Q_PROPERTY(bool light READ light NOTIFY changed)
    Q_PROPERTY(QString accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(int radius READ radius NOTIFY changed)

public:
    explicit Theme(const QString &currentDirectory = {}, QObject *parent = nullptr, const QString &hyprctl = {});
    ~Theme() override;

    QString accent() const { return m_accent; }
    QString background() const { return role("background", "#0e0e10"); }
    QString surface() const { return role("lighter_background", "#17171b"); }
    QString text() const { return role("bright_foreground", "#f2f2f2"); }
    QString label() const;
    QString track() const { return role("muted", "#2e2e36"); }
    QString cold() const { return role("cyan", role("blue", "#4c8dff")); }
    QString warn() const { return role("yellow", "#ffb020"); }
    QString danger() const { return role("red", "#ff5050"); }
    QString ok() const { return role("green", "#5fd068"); }
    bool light() const { return m_colors.value("mode") == "light"; }

    // Every `key = "value"` line of a colors.toml.
    static QHash<QString, QString> readColors(const QString &path);
    QString accentForeground() const;
    int radius() const { return m_radius; }

    static QString readAccent(const QString &path);

signals:
    void changed();

private:
    QString role(const QString &key, const QString &fallback) const { return m_colors.value(key, fallback); }
    void reload();
    void refreshRounding();

    QString m_directory;
    QString m_accent = "#FFD60A";
    QHash<QString, QString> m_colors;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QString m_hyprctl;
    int m_radius = 0;
    QProcess m_roundingProcess;
    QTimer m_roundingPoll, m_roundingTimeout;
};
