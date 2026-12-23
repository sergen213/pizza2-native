#include <QApplication>
#include <QCommandLineParser>
#include <QThreadPool>
#include <QtConcurrent/QtConcurrentRun>
#include "core/log.h"
#include "launcher/main_window.h"
#include "version.h"

namespace fs = std::filesystem;
using namespace pc2;
using namespace pc2::launcher;

namespace {
InstallerApi native_installer() {
    return {installer::inspect, installer::import_gog, installer::repair, installer::validate, installer::list_installations,
            installer::detect_external, installer::register_directory, installer::remove_stale_staging};
}

// Beside the launcher when installed; build trees keep every program in its module's directory.
fs::path find_game_binary() {
    const fs::path here = fp(QCoreApplication::applicationDirPath());
    std::error_code ec;
    if (const fs::path build = here.parent_path() / "app" / "pizza2-native"; !fs::exists(here / "pizza2-native", ec) && fs::exists(build, ec)) return build;
    return here / "pizza2-native";
}
} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("pizza2-launcher");
    QApplication::setApplicationVersion(PC2_VERSION);
    QGuiApplication::setDesktopFileName("pizza2-native");

    QCommandLineParser arguments;
    arguments.setApplicationDescription("Launcher for pizza2-native");
    arguments.addHelpOption();
    arguments.addVersionOption();
    const QCommandLineOption show("launcher", "Show the launcher even when it is set to be skipped.");
    const QCommandLineOption skip("skip-launcher", "Start the game at once when it is installed.");
    const QCommandLineOption import("import-gog", "Open the import wizard with this GOG installer.", "setup.exe");
    arguments.addOptions({show, skip, import});
    arguments.process(app);

    const Paths paths = Paths::from_environment();
    log::open_file(paths.state / "logs" / "pizza2-launcher.log");
    installer::remove_stale_staging(paths);

    int result = 0;
    {
        MainWindow window({paths, native_installer(), find_game_binary()});
        const bool wants_import = arguments.isSet(import);
        const bool direct = !wants_import && !arguments.isSet(show) && (arguments.isSet(skip) || window.context().settings.get().skip_launcher);
        if (direct && window.context().ready()) {
            // The window stays hidden; it appears only if the game fails.
            window.stop_after_game();
            window.play();
            if (!window.game().running()) window.show();
        } else {
            window.show();
            if (wants_import) window.open_wizard(arguments.value(import));
        }
        result = QApplication::exec();
    }
    QThreadPool::globalInstance()->waitForDone();
    return result;
}
