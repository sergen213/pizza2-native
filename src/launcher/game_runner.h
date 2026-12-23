#pragma once
#include <QObject>
#include <QProcess>
#include <filesystem>
#include "core/paths.h"

namespace pc2::launcher {
// One running pizza2-native. The game reads its settings from the config file.
class GameRunner : public QObject {
    Q_OBJECT
public:
    GameRunner(Paths, std::filesystem::path binary, QStringList arguments, QObject* parent = nullptr);
    void start();
    bool running() const { return process_.state() != QProcess::NotRunning; }

signals:
    void started();
    void stopped();                                                // closed normally
    void failed(const QString& headline, const QString& detail);   // did not start, crashed or returned an error

private:
    QString failure_detail() const;
    Paths paths_;
    std::filesystem::path binary_, output_file_;
    QStringList arguments_;
    QProcess process_;
};
} // namespace pc2::launcher
