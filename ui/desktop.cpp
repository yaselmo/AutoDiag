#include "desktop.hpp"

#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSerialPortInfo>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <algorithm>
#include <sstream>

using namespace autodiag;

namespace {

QString text(std::string_view value) {
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

QString scanText(const Scan& scan) {
    if (scan.timestamp.empty()) return QStringLiteral("Awaiting scan");
    std::ostringstream output;
    auto codes = scan;
    codes.details.clear();
    printScan(output, codes);
    return text(output.str());
}

}  // namespace

Desktop::Desktop(QObject* parent) : QObject(parent) {
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &Desktop::refresh);
    timer->start(200);
    refreshPorts();
    refresh();
}

QString Desktop::sessionDirectory() const {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/sessions";
}

void Desktop::refreshPorts() {
    QStringList ports;
    for (const auto& port : QSerialPortInfo::availablePorts()) {
        ports << port.systemLocation();
    }
    for (const auto& path : QDir("/dev").entryList({"rfcomm*"}, QDir::System)) {
        ports << "/dev/" + path;
    }
    ports.removeDuplicates();
    ports.sort();
    if (ports != ports_) {
        ports_ = ports;
        emit portsChanged();
    }
}

void Desktop::connectVehicle(const QString& port, int baud, int timeout, int interval, bool legacy) {
    localError_.clear();
    if (port.trimmed().isEmpty() || (baud != 9600 && baud != 38400 && baud != 115200) ||
        timeout < 1 || timeout > 60000 || interval < 1 || interval > 60000) {
        localError_ = "Enter a serial path and valid baud, timeout and interval.";
        refresh();
        return;
    }
    MonitorSettings settings;
    settings.port = port.trimmed().toStdString();
    settings.baud = baud;
    settings.timeoutMs = timeout;
    settings.intervalMs = interval;
    settings.legacyDtc = legacy;
    monitor_.start(settings);
    refresh();
}

void Desktop::demo() {
    localError_.clear();
    MonitorSettings settings;
    settings.demo = true;
    settings.intervalMs = 450;
    monitor_.start(settings);
    refresh();
}

void Desktop::disconnectVehicle() { monitor_.stop(); refresh(); }
void Desktop::rescan() { monitor_.rescan(); }
void Desktop::setGm(bool gm) { gm_ = gm; refresh(); }

void Desktop::startRecording(const QString& directory) {
    localError_.clear();
    if (directory.trimmed().isEmpty() || !QDir().mkpath(directory)) {
        localError_ = "Could not create the recording directory.";
        refresh();
        return;
    }
    auto stamp = text(utcTimestamp()).replace(':', '-');
    if (monitor_.view().connection == Connection::Demo) stamp.prepend("demo-");
    const auto prefix = QDir(directory).filePath(stamp);
    monitor_.record((prefix + ".csv").toStdString(), (prefix + "-report.txt").toStdString());
}

void Desktop::stopRecording() { monitor_.stopRecording(); }

QVariantList Desktop::sessions(const QString& directory) const {
    QVariantList result;
    const QDir folder(directory);
    for (const auto& name : folder.entryList({"*-report.txt", "*.csv"}, QDir::Files, QDir::Name | QDir::Reversed)) {
        result.push_back(QVariantMap{{"name", name}, {"file", folder.filePath(name)}});
    }
    return result;
}

QString Desktop::review(const QString& file) const {
    QFile input(file);
    if (!input.open(QIODevice::ReadOnly)) return input.errorString();
    constexpr qint64 maxPreview = 65536;
    auto preview = QString::fromUtf8(input.read(maxPreview));
    if (!input.atEnd()) preview += "\n[Preview limited to 64 KiB]";
    return preview;
}

void Desktop::refresh() {
    const auto view = monitor_.view();
    QVariantList inputs, graphs;
    for (std::size_t i = 0; i < sensors.size(); ++i) {
        const auto status = sensorState(view, i);
        const auto value = status == "Live" || status == "Stale" ? view.previous[i] : std::nullopt;
        QString display = value ? QString::number(*value, 'f', i >= 13 && i <= 20 ? 3 : 1)
                                  + " " + text(sensors[i].unit) : QStringLiteral("—");
        inputs.push_back(QVariantMap{{"label", text(sensors[i].label)}, {"value", display},
            {"number", value.value_or(0)}, {"status", text(status)},
            {"reason", view.last ? text(view.last->readings[i].error) : QString{}}});
        QVariantList series;
        for (const auto& row : view.history) {
            series.push_back(row[i] ? QVariant(*row[i]) : QVariant{});
        }
        graphs.push_back(QVariant(series));
    }
    const auto& scan = view.diagnostics;
    QVariantMap next{
        {"connection", text(connectionText(view.connection))},
        {"active", view.connection == Connection::Connected || view.connection == Connection::Demo},
        {"busy", view.connection == Connection::Connecting},
        {"error", localError_.isEmpty() ? text(view.error) : localError_},
        {"sensors", inputs}, {"graphs", graphs}, {"recording", view.recording},
        {"output", text(view.outputStatus)}, {"confirmed", scanText(scan.confirmed)},
        {"pending", scanText(scan.pending)}, {"permanent", scanText(scan.permanent)},
        {"freeze", text(scan.freeze.text)}, {"readiness", text(scan.readiness)},
        {"trace", text(view.trace)}, {"sampleCount", static_cast<int>(view.history.size())},
        {"guidance", text(diagnosticGuidance(scan, view.last, gm_ ? VehicleFamily::GM : VehicleFamily::Unspecified))}
    };
    if (next != data_) {
        data_ = std::move(next);
        emit changed();
    }
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName("AutoDiag");
    app.setApplicationName("AutoDiag");
    QQuickStyle::setStyle("Fusion");
    QCommandLineParser parser;
    parser.setApplicationDescription("Read-only OBD-II diagnostics");
    parser.addHelpOption();
    parser.addOptions({
        {"demo", "Start a simulated session"},
        {"port", "Connect to a serial adapter at startup", "path"},
        {"baud", "Serial baud rate", "rate", "38400"},
        {"legacy-dtc", "Use the packaged emulator's Mode 03 layout"},
        {"self-test", "Exercise UI startup, sampling and recording without interaction"},
        {"capture", "Save a dashboard screenshot and exit once data is displayed", "path"}
    });
    parser.process(app);
    Desktop desktop;
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{"backend", QVariant::fromValue(&desktop)}});
    engine.load(QUrl("qrc:/ui/Main.qml"));
    if (engine.rootObjects().isEmpty()) return 1;
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().front());
    if (!window) return 1;
    if (parser.isSet("demo")) {
        desktop.demo();
    } else if (parser.isSet("port")) {
        desktop.connectVehicle(parser.value("port"), parser.value("baud").toInt(),
                               3000, 1000, parser.isSet("legacy-dtc"));
    }
    QTemporaryDir testDirectory;
    QTimer check;
    int testStep = 0;
    int testPage = 0;
    if (parser.isSet("self-test") || parser.isSet("capture")) {
        QObject::connect(&check, &QTimer::timeout, &app, [&] {
            const auto data = desktop.data();
            if (!data.value("error").toString().isEmpty()) {
                qCritical("%s", qPrintable(data.value("error").toString()));
                app.exit(1);
                return;
            }
            if (data.value("sampleCount").toInt() == 0) return;
            if (parser.isSet("capture")) {
                app.exit(window->grabWindow().save(parser.value("capture")) ? 0 : 1);
                return;
            }
            if (testPage < 10) {
                window->setProperty("page", testPage++);
                return;
            }
            switch (testStep) {
            case 0:
                if (!testDirectory.isValid() || !data.value("confirmed").toString().contains("P0171")) {
                    app.exit(1);
                    break;
                }
                desktop.startRecording(testDirectory.path());
                ++testStep;
                break;
            case 1:
                if (data.value("recording").toBool() && data.value("sampleCount").toInt() >= 3) {
                    desktop.stopRecording();
                    ++testStep;
                }
                break;
            case 2:
                if (!data.value("recording").toBool()) {
                    const auto files = desktop.sessions(testDirectory.path());
                    bool saved = files.size() == 2;
                    for (const auto& file : files) {
                        const auto path = file.toMap().value("file").toString();
                        const auto report = desktop.review(path);
                        saved &= path.endsWith(".csv") ? report.count('\n') >= 2 : report.contains("P0171");
                    }
                    desktop.disconnectVehicle();
                    app.exit(saved ? 0 : 1);
                }
                break;
            }
        });
        check.start(250);
        QTimer::singleShot(30000, &app, [&] { app.exit(1); });
    }
    return app.exec();
}
