#include "launcher/diagnostics.h"
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScreen>
#include <QSysInfo>
#include <algorithm>
#include <memory>
#include <thread>

namespace pc2::launcher {
int SelfTestReport::count(TestStatus status) const { return int(std::ranges::count(tests, status, &TestResult::status)); }

SelfTestReport parse_self_test(const QByteArray& json) {
    SelfTestReport report;
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    report.version = root["version"].toString();
    const QJsonObject renderer = root["renderer"].toObject();
    report.backend = renderer["backend"].toString();
    report.renderer_initialized = renderer["initialized"].toBool();
    static constexpr std::pair<const char*, TestStatus> kNames[] = {
        {"PASS", TestStatus::Pass}, {"FAIL", TestStatus::Fail}, {"SKIPPED", TestStatus::Skipped}, {"BLOCKED", TestStatus::Blocked}, {"UNVERIFIED", TestStatus::Unverified}};
    for (const auto& value : root["tests"].toArray()) {
        const QJsonObject test = value.toObject();
        TestResult result{test["name"].toString(), TestStatus::Unverified, test["reason"].toString(), test["duration_ms"].toDouble(-1)};
        const QString status = test["status"].toString();
        const auto known = std::ranges::find_if(kNames, [&](const auto& n) { return status == QLatin1String(n.first); });
        if (known != std::end(kNames)) result.status = known->second;
        else result.reason = QString("status \"%1\" %2").arg(status, result.reason).trimmed();
        report.tests.push_back(std::move(result));
    }
    report.valid = !report.tests.empty();
    return report;
}

namespace {
QString value_after(const QString& file, QLatin1String key) {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return {};
    for (const auto& line : QString::fromUtf8(f.readAll()).split('\n'))
        if (line.startsWith(key)) return line.section(':', 1).trimmed();
    return {};
}
QString read_word(const QString& file) {
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readAll()).trimmed() : QString();
}
} // namespace

std::vector<HardwareFact> hardware_facts() {
    std::vector<HardwareFact> out;
    const auto add = [&](const QString& name, const QString& value) { if (!value.isEmpty()) out.push_back({name, value}); };
    add(QObject::tr("System"), QSysInfo::prettyProductName() + ", Linux " + QSysInfo::kernelVersion());
    add(QObject::tr("Processor"), QString("%1 (%2 threads)").arg(value_after("/proc/cpuinfo", QLatin1String("model name"))).arg(std::thread::hardware_concurrency()));
    const double kib = value_after("/proc/meminfo", QLatin1String("MemTotal")).section(' ', 0, 0).toDouble();
    if (kib > 0) add(QObject::tr("Memory"), QString("%1 GiB").arg(kib / 1048576, 0, 'f', 1));
    for (const auto& card : QDir("/sys/class/drm").entryList({"card?", "card??"}, QDir::Dirs | QDir::System)) {
        const QString device = "/sys/class/drm/" + card + "/device/";
        const QString vendor = read_word(device + "vendor");
        if (vendor.isEmpty()) continue;
        const QString maker = vendor == "0x10de" ? "NVIDIA" : vendor == "0x1002" ? "AMD" : vendor == "0x8086" ? "Intel" : vendor;
        add(QObject::tr("Graphics"), QString("%1, PCI %2:%3, %4").arg(maker, vendor.mid(2), read_word(device + "device").mid(2), QFileInfo(QFile::symLinkTarget(device + "driver")).fileName()));
    }
    for (const auto* screen : QGuiApplication::screens())
        add(QObject::tr("Display"), QString("%1 %2×%3, %4 Hz, %5 %").arg(screen->name()).arg(qRound(screen->size().width() * screen->devicePixelRatio())).arg(qRound(screen->size().height() * screen->devicePixelRatio()))
                                        .arg(screen->refreshRate(), 0, 'f', 0).arg(qRound(screen->devicePixelRatio() * 100)).trimmed());
    add(QObject::tr("Session"), QStringList{qEnvironmentVariable("XDG_SESSION_TYPE"), qEnvironmentVariable("XDG_CURRENT_DESKTOP")}.join(' ').trimmed());
    return out;
}

QString last_lines(const QString& text, int count) { return text.trimmed().section('\n', -count).trimmed(); }

QPointer<QProcess> run_tool(QObject* owner, const std::filesystem::path& program, const QStringList& arguments, std::function<void(ToolResult)> done) {
    auto* process = new QProcess(owner);
    process->setProcessChannelMode(QProcess::MergedChannels);
    auto output = std::make_shared<QByteArray>();
    QObject::connect(process, &QProcess::readyRead, process, [process, output] {
        *output += process->readAll();
        if (output->size() > 65536) output->remove(0, output->size() - 65536);
    });
    QObject::connect(process, &QProcess::finished, owner, [process, output, done](int code, QProcess::ExitStatus status) {
        process->deleteLater();
        done({true, status == QProcess::CrashExit, code, QString::fromUtf8(*output + process->readAll())});
    });
    QObject::connect(process, &QProcess::errorOccurred, owner, [process, done](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;
        process->deleteLater();
        done({false, false, -1, process->errorString()});
    });
    process->start(QString::fromStdString(program.native()), arguments);
    return process;
}
} // namespace pc2::launcher
