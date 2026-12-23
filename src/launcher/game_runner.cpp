#include "launcher/game_runner.h"
#include <QFile>
#include "launcher/context.h"
#include "launcher/diagnostics.h"

namespace pc2::launcher {
GameRunner::GameRunner(Paths paths, std::filesystem::path binary, QStringList arguments, QObject* parent)
    : QObject(parent), paths_(std::move(paths)), binary_(std::move(binary)), output_file_(paths_.state / "logs" / "game-output.log"), arguments_(std::move(arguments)) {
    connect(&process_, &QProcess::started, this, &GameRunner::started);
    connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) emit failed(tr("The game could not be started"), qs(binary_) + "\n" + process_.errorString());
    });
    connect(&process_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (status == QProcess::CrashExit) emit failed(tr("The game stopped unexpectedly"), failure_detail());
        else if (code != 0) emit failed(tr("The game closed with error code %1").arg(code), failure_detail());
        else emit stopped();
    });
}

void GameRunner::start() {
    if (running()) return;
    std::error_code ec;
    std::filesystem::create_directories(output_file_.parent_path(), ec);
    process_.setProcessChannelMode(QProcess::MergedChannels);
    process_.setStandardOutputFile(qs(output_file_));
    process_.start(qs(binary_), arguments_);
}

QString GameRunner::failure_detail() const {
    QFile file(qs(output_file_));
    QString tail;
    if (file.open(QIODevice::ReadOnly)) {
        file.seek(std::max<qint64>(0, file.size() - 4096));
        tail = last_lines(QString::fromUtf8(file.readAll()), 6);
    }
    QStringList parts;
    if (!tail.isEmpty()) parts << tail;
    std::error_code ec;
    parts << tr("Game log: %1").arg(qs(std::filesystem::exists(paths_.log_file(), ec) ? paths_.log_file() : output_file_));
    return parts.join("\n\n");
}
} // namespace pc2::launcher
