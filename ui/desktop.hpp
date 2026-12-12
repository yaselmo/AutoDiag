#pragma once

#include "autodiag/monitor.hpp"

#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>

class Desktop final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap data READ data NOTIFY changed)
    Q_PROPERTY(QStringList ports READ ports NOTIFY portsChanged)
    Q_PROPERTY(QString sessionDirectory READ sessionDirectory CONSTANT)

public:
    explicit Desktop(QObject* parent = nullptr);
    QVariantMap data() const { return data_; }
    QStringList ports() const { return ports_; }
    QString sessionDirectory() const;

    Q_INVOKABLE void refreshPorts();
    Q_INVOKABLE void connectVehicle(const QString& port, int baud, int timeout, int interval,
                                   bool legacy = false);
    Q_INVOKABLE void demo();
    Q_INVOKABLE void disconnectVehicle();
    Q_INVOKABLE void rescan();
    Q_INVOKABLE void startRecording(const QString& directory);
    Q_INVOKABLE void stopRecording();
    Q_INVOKABLE QVariantList sessions(const QString& directory) const;
    Q_INVOKABLE QVariantList sessionGroups(const QString& directory) const;
    Q_INVOKABLE QString localPath(const QUrl& url) const;
    Q_INVOKABLE QUrl directoryUrl(const QString& path) const;
    Q_INVOKABLE void exportFile(const QString& file, const QUrl& destination);
    Q_INVOKABLE void exportTrace(const QUrl& destination);
    Q_INVOKABLE void clearError();
    Q_INVOKABLE QString review(const QString& file) const;
    Q_INVOKABLE void setGm(bool gm);
    void refresh();

signals:
    void changed();
    void portsChanged();

private:
    autodiag::Monitor monitor_;
    QVariantMap data_;
    QStringList ports_;
    bool gm_ = false;
    QString localError_;
};
