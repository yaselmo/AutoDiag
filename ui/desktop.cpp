#include "desktop.hpp"

#include <QCommandLineParser>
#include <QDir>
#include <QQmlError>
#include <QDateTime>
#include <QRegularExpression>
#include <QSaveFile>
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

using namespace autodiag;

namespace {

QString text(std::string_view value) {
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

QString unit(std::size_t i) {
    return sensors[i].unit == "C" ? QStringLiteral("°C") : text(sensors[i].unit);
}

QString number(double value, std::size_t i) {
    const int decimals = i >= 13 && i <= 20 ? 3 : i == 7 || i == 23 ||
        (i >= 9 && i <= 12) ? 1 : 0;
    return QString::number(value, 'f', decimals);
}

QVariantList faults(const DiagnosticSnapshot& snapshot, const QString& guidance, VehicleFamily family) {
    QVariantList result;
    for (const auto& [scan, status] : {std::pair{&snapshot.confirmed, "Confirmed"},
                                     {&snapshot.pending, "Pending"},
                                     {&snapshot.permanent, "Permanent"}}) {
        for (const auto& code : scan->codes) {
            const auto* guide = faultGuide(code, family);
            const auto marker = "\n" + text(code) + " inspection guidance\n";
            const auto start = guidance.indexOf(marker) + marker.size();
            const auto end = guidance.indexOf("\n\n", start);
            QStringList evidence;
            for (auto line : guidance.mid(start, end < 0 ? -1 : end - start).split('\n')) {
                if (line.startsWith("Evidence: ")) evidence << line.mid(10);
            }
            result.push_back(QVariantMap{{"code", text(code)}, {"status", status},
                {"description", text(describeDtc(code))}, {"evidence", evidence.join('\n')},
                {"priority", guide ? text(guide->severity) : QStringLiteral("Unassigned")},
                {"explanation", guide ? text(guide->explanation) : QString{}},
                {"causes", guide ? text(guide->causes) : QStringLiteral("Consult vehicle-specific service information.")},
                {"symptoms", guide ? text(guide->symptoms) : QString{}},
                {"inspection", guide ? text(guide->inspection) : QStringLiteral("Check the manufacturer’s diagnostic procedure.")}});
        }
    }
    return result;
}

QVariantMap readiness(const QString& source) {
    QVariantList rows;
    QStringList controllers;
    int complete = 0, incomplete = 0, unsupported = 0;
    for (const auto& raw : source.split('\n', Qt::SkipEmptyParts)) {
        const auto line = raw.trimmed();
        const auto split = line.lastIndexOf(": ");
        const auto status = split < 0 ? QString{} : line.mid(split + 2);
        if (status == "complete" || status == "incomplete" || status == "unsupported") {
            complete += status == "complete";
            incomplete += status == "incomplete";
            unsupported += status == "unsupported";
            if (controllers.isEmpty()) controllers << QStringLiteral("ECU");
            rows.push_back(QVariantMap{{"label", line.left(split)}, {"status", status},
                                       {"ecu", controllers.size()}});
        } else {
            controllers << line;
        }
    }
    return {{"rows", rows}, {"controllers", controllers}, {"complete", complete},
            {"incomplete", incomplete}, {"unsupported", unsupported}};
}

QVariantMap freezeFrame(const FreezeFrame& frame) {
    QVariantList rows, codes;
    for (const auto& code : frame.codes) {
        codes.push_back(QVariantMap{{"code", text(code)}, {"description", text(describeDtc(code))}});
    }
    const std::array values{frame.rpm, frame.speed, frame.coolant};
    const auto lines = text(frame.text).split('\n');
    for (std::size_t i = 0; i < values.size(); ++i) {
        const auto label = text(sensors[i].label);
        const auto prefix = i == 2 ? QStringLiteral("Coolant: ") : label + ": ";
        QString status = QStringLiteral("Unavailable");
        for (const auto& line : lines) {
            if (line.startsWith(prefix) && !values[i]) status = line.mid(prefix.size());
        }
        rows.push_back(QVariantMap{{"label", label}, {"unit", unit(i)},
            {"value", values[i] ? number(*values[i], i) : QStringLiteral("—")},
            {"status", values[i] ? QStringLiteral("Captured") : status}});
    }
    const auto status = text(frame.text).section('\n', 0, 0);
    return {{"codes", codes}, {"rows", rows}, {"status", status},
            {"available", !frame.text.empty() && !status.startsWith("Unsupported:") &&
                !status.startsWith("Unavailable:")}};
}

std::pair<QDateTime, QDateTime> csvBounds(const QString& path) {
    QFile csv(path);
    if (!csv.open(QIODevice::ReadOnly) || !csv.readLine().startsWith("timestamp_utc,")) return {};
    const auto first = csv.readLine();
    if (first.isEmpty()) return {};
    if (!csv.seek(std::max<qint64>(0, csv.size() - 8192))) return {};
    const auto tail = csv.readAll().trimmed();
    const auto last = tail.mid(tail.lastIndexOf('\n') + 1);
    const auto timestamp = [](const QByteArray& row) {
        return QDateTime::fromString(QString::fromUtf8(row.split(',').front()), Qt::ISODateWithMs);
    };
    return {timestamp(first), timestamp(last)};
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
    if (monitor_.view().demo) stamp.prepend("demo-");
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

QVariantList Desktop::sessionGroups(const QString& directory) const {
    QVariantList result;
    QMap<QString, QVariantMap> groups;
    for (const auto& item : sessions(directory)) {
        const auto file = item.toMap();
        const auto name = file.value("name").toString();
        const bool csv = name.endsWith(".csv");
        const auto key = name.chopped(csv ? 4 : 11);
        auto& group = groups[key];
        group[csv ? "csv" : "report"] = file.value("file");
    }
    static const QRegularExpression stamp(R"(^(\d{4}-\d\d-\d\dT\d\d)-(\d\d)-(\d\d)(\.\d+Z)$)");
    static const QRegularExpression duration(R"(^Session duration: ([0-9.]+) s$)", QRegularExpression::MultilineOption);
    static const QRegularExpression samples(R"(^Samples: (\d+)$)", QRegularExpression::MultilineOption);
    for (auto it = groups.constEnd(); it != groups.constBegin();) {
        --it;
        auto group = it.value();
        const bool demo = it.key().startsWith("demo-");
        const auto raw = demo ? it.key().mid(5) : it.key();
        const auto match = stamp.match(raw);
        auto date = match.hasMatch() ? QDateTime::fromString(match.captured(1) + ":" +
            match.captured(2) + ":" + match.captured(3) + match.captured(4), Qt::ISODateWithMs) : QDateTime{};
        group["demo"] = demo;
        group["csv"] = group.value("csv", QString{});
        group["report"] = group.value("report", QString{});
        const auto preview = group.value("report").toString().isEmpty() ? QString{} : review(group.value("report").toString());
        group["duration"] = duration.match(preview).captured(1);
        group["samples"] = samples.match(preview).captured(1);
        if ((!date.isValid() || group.value("duration").toString().isEmpty()) &&
                !group.value("csv").toString().isEmpty()) {
            const auto [first, last] = csvBounds(group.value("csv").toString());
            if (first.isValid() && last.isValid() && first <= last) {
                if (!date.isValid()) date = first;
                if (group.value("duration").toString().isEmpty())
                    group["duration"] = QString::number(first.msecsTo(last) / 1000.0);
            }
        }
        group["label"] = date.isValid() ? date.toUTC().toString("dd MMM yyyy · HH:mm:ss 'UTC'") : it.key();
        const auto existingFile = group.value("csv").toString().isEmpty() ? group.value("report").toString() :
            group.value("csv").toString();
        group["timestamp"] = date.isValid() ? date.toMSecsSinceEpoch() :
            QFileInfo(existingFile).lastModified().toMSecsSinceEpoch();
        result.push_back(group);
    }
    std::stable_sort(result.begin(), result.end(), [](const QVariant& a, const QVariant& b) {
        return a.toMap().value("timestamp").toLongLong() > b.toMap().value("timestamp").toLongLong();
    });
    return result;
}

QString Desktop::localPath(const QUrl& url) const { return url.toLocalFile(); }
QUrl Desktop::directoryUrl(const QString& path) const { return QUrl::fromLocalFile(path); }
void Desktop::clearError() { localError_.clear(); refresh(); }

void Desktop::exportFile(const QString& file, const QUrl& destination) {
    QFile input(file);
    QSaveFile output(destination.toLocalFile());
    localError_.clear();
    if (QFileInfo(file) == QFileInfo(destination.toLocalFile())) return;
    if (!input.open(QIODevice::ReadOnly)) localError_ = input.errorString();
    else if (!output.open(QIODevice::WriteOnly)) localError_ = output.errorString();
    else {
        while (!input.atEnd()) {
            const auto block = input.read(65536);
            if (block.isEmpty() || output.write(block) != block.size()) {
                localError_ = block.isEmpty() ? input.errorString() : output.errorString();
                break;
            }
        }
        if (localError_.isEmpty() && !output.commit()) localError_ = output.errorString();
    }
    refresh();
}

void Desktop::exportTrace(const QUrl& destination) {
    QSaveFile output(destination.toLocalFile());
    const auto view = monitor_.view();
    const auto trace = (view.demo ? std::string("DEMO · simulated session\n") : std::string{}) + view.trace;
    localError_.clear();
    const auto size = static_cast<qint64>(trace.size());
    if (!output.open(QIODevice::WriteOnly) || output.write(trace.data(), size) != size || !output.commit())
        localError_ = output.errorString();
    refresh();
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
    QVariantList inputs, graphs, times;
    for (const auto time : view.historyTimes) {
        times.push_back(std::chrono::duration<double>(time.time_since_epoch()).count());
    }
    for (std::size_t i = 0; i < sensors.size(); ++i) {
        const auto status = sensorState(view, i);
        const auto value = status == "Live" || status == "Stale" ? view.previous[i] : std::nullopt;
        inputs.push_back(QVariantMap{{"label", text(sensors[i].label)},
            {"value", value ? number(*value, i) : QStringLiteral("—")}, {"unit", unit(i)},
            {"number", value.value_or(0)}, {"status", text(status)},
            {"reason", view.last ? text(view.last->readings[i].error) : QString{}}});
        QVariantList series;
        for (const auto& row : view.history) {
            series.push_back(row[i] ? QVariant(*row[i]) : QVariant{});
        }
        graphs.push_back(QVariant(series));
    }
    const auto& scan = view.diagnostics;
    const auto family = gm_ ? VehicleFamily::GM : VehicleFamily::Unspecified;
    const auto guidance = text(diagnosticGuidance(scan, view.last, family));
    QStringList scanIssues;
    const std::array<const Scan*, 3> scans{&scan.confirmed, &scan.pending, &scan.permanent};
    const std::array<QString, 3> scanNames{"Confirmed", "Pending", "Permanent"};
    for (std::size_t i = 0; i < scans.size(); ++i) {
        if (!scans[i]->error.empty())
            scanIssues << scanNames[i] + (scans[i]->unsupported ? " · Unsupported · " : " · Unavailable · ")
                       + text(scans[i]->error);
    }
    const auto count = [](const Scan& results) {
        return results.timestamp.empty() || !results.error.empty() ? -1 : static_cast<int>(results.codes.size());
    };
    const auto elapsed = view.recording ? std::chrono::duration<double>(
        std::chrono::steady_clock::now() - view.recordingStarted).count() : view.recordingElapsed;
    QVariantMap next{
        {"connection", text(connectionText(view.connection))},
        {"active", view.connection == Connection::Connected || view.connection == Connection::Demo},
        {"busy", view.connection == Connection::Connecting},
        {"error", localError_.isEmpty() ? text(view.error) : localError_},
        {"sensors", inputs}, {"graphs", graphs}, {"times", times}, {"recording", view.recording},
        {"demo", view.demo}, {"elapsed", static_cast<int>(elapsed)}, {"recorded", static_cast<qulonglong>(view.recordingSamples)},
        {"faults", faults(scan, guidance, family)}, {"scanTime", text(scan.confirmed.timestamp)},
        {"scanIssues", scanIssues}, {"confirmedCount", count(scan.confirmed)},
        {"pendingCount", count(scan.pending)},
        {"permanentCount", count(scan.permanent)},
        {"output", text(view.outputStatus)},
        {"freeze", freezeFrame(scan.freeze)}, {"readiness", readiness(text(scan.readiness))},
        {"trace", text(view.trace)}, {"sampleCount", static_cast<int>(view.history.size())}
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
    QQuickStyle::setStyle("Basic");
    QCommandLineParser parser;
    parser.setApplicationDescription("Read-only OBD-II diagnostics");
    parser.addHelpOption();
    parser.addOptions({
        {"demo", "Start a simulated session"},
        {"port", "Connect to a serial adapter at startup", "path"},
        {"baud", "Serial baud rate", "rate", "38400"},
        {"legacy-dtc", "Use the packaged emulator's Mode 03 layout"},
        {"self-test", "Exercise UI startup, sampling and recording without interaction"},
        {"capture", "Save a dashboard screenshot and exit once data is displayed", "path"},
        {"capture-pages", "Capture all desktop pages using a demo session", "directory"}
    });
    parser.process(app);
    const bool capturePages = parser.isSet("capture-pages");
    const bool selfTest = parser.isSet("self-test");
    if (capturePages && (!parser.isSet("demo") || !QDir().mkpath(parser.value("capture-pages")))) {
        qCritical("Page capture requires --demo and a writable screenshot directory.");
        return 1;
    }
    Desktop desktop;
    QQmlApplicationEngine engine;
    bool uiWarnings = false;
    if (selfTest || capturePages) {
        QObject::connect(&engine, &QQmlApplicationEngine::warnings, &app, [&](const QList<QQmlError>& errors) {
            uiWarnings |= !errors.isEmpty();
        });
    }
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
    const QStringList screenshotNames{"desktop-demo", "diagnostics", "live-sensors", "graphs",
        "freeze-frame", "readiness", "recording", "session-history", "settings", "debug-console",
        "dashboard-compact"};
    if (selfTest || parser.isSet("capture") || capturePages) {
        QObject::connect(&check, &QTimer::timeout, &app, [&] {
            const auto data = desktop.data();
            if (uiWarnings) {
                app.exit(1);
                return;
            }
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
            if (capturePages) {
                if (data.value("sampleCount").toInt() < 25) return;
                if (testPage == screenshotNames.size()) {
                    app.exit(0);
                    return;
                }
                if (testStep == 0) {
                    if (testPage == 1) window->setProperty("expandedFault", "P0171 Confirmed");
                    if (testPage == 3) {
                        window->setProperty("graphSensors", QVariantList{3, 4, 8});
                        window->setProperty("sensorCandidate", 3);
                        window->setProperty("timeRange", 15);
                    }
                    if (testPage == 6) {
                        window->setProperty("outputDirectory", testDirectory.path());
                        desktop.startRecording(testDirectory.path());
                    }
                    if (testPage == 10) { window->resize(800, 620); }
                    window->setProperty("page", testPage % 10);
                    ++testStep;
                    return;
                }
                if (testPage == 6 && data.value("recorded").toInt() < 4) return;
                if (testPage == 7 && data.value("recording").toBool()) return;
                const auto path = QDir(parser.value("capture-pages")).filePath(screenshotNames[testPage] + ".png");
                if (!window->grabWindow().save(path)) {
                    qCritical("%s", qPrintable("Could not save " + path));
                    app.exit(1);
                    return;
                }
                if (testPage == 6) desktop.stopRecording();
                ++testPage;
                testStep = 0;
                return;
            }
            if (testPage < 10) {
                window->setProperty("page", testPage++);
                return;
            }
            switch (testStep) {
            case 0: {
                const auto observed = data.value("faults").toList();
                const auto expectedFault = std::any_of(observed.begin(), observed.end(), [](const QVariant& fault) {
                    return fault.toMap().value("code").toString() == "P0171" &&
                           fault.toMap().value("status").toString() == "Confirmed";
                });
                if (!testDirectory.isValid() || !expectedFault) {
                    app.exit(1);
                    break;
                }
                desktop.startRecording(testDirectory.path());
                ++testStep;
                break;
            }
            case 1:
                if (data.value("recording").toBool() && data.value("recorded").toInt() >= 2) {
                    desktop.stopRecording();
                    ++testStep;
                }
                break;
            case 2:
                if (!data.value("recording").toBool()) {
                    const auto files = desktop.sessions(testDirectory.path());
                    const auto groups = desktop.sessionGroups(testDirectory.path());
                    bool saved = files.size() == 2 && groups.size() == 1;
                    if (groups.size() == 1) {
                        const auto metadata = groups.front().toMap();
                        saved &= !metadata.value("duration").toString().isEmpty() &&
                                 metadata.value("samples").toInt() >= 2 &&
                                 metadata.value("demo").toBool() == data.value("demo").toBool();
                        const auto destination = QDir(testDirectory.path()).filePath("export.csv");
                        desktop.exportFile(metadata.value("csv").toString(), QUrl::fromLocalFile(destination));
                        saved &= desktop.review(destination) == desktop.review(metadata.value("csv").toString());
                    }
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
