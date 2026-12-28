// launcher_capture <output directory> [language] [light|dark]
// Renders every page and wizard state offscreen with made-up data. QT_SCALE_FACTOR=2 renders at 200 %;
// PC2_CAPTURE_SIZE=1280x800 sets the logical window size, PC2_CAPTURE_ART pretends that an artwork pack exists.
#include <QApplication>
#include <QScrollBar>
#include <QTest>
#include <cstdio>
#include "file_server.h"
#include "fixture.h"
#include "launcher/import_wizard.h"
#include "launcher/main_window.h"
#include "launcher/saves.h"

using namespace pc2;
using namespace pc2::launcher;
using namespace pc2::launcher::test;

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("SDL_AUDIODRIVER", "dummy");
    QApplication app(argc, argv);
    QApplication::setQuitOnLastWindowClosed(false);
    if (argc < 2) { std::fprintf(stderr, "usage: %s <output directory> [language] [light|dark]\n", argv[0]); return 2; }
    const QString out = QString::fromLocal8Bit(argv[1]);
    const auto parts = qEnvironmentVariable("PC2_CAPTURE_SIZE", "1280x800").split('x');
    const QSize size(parts.value(0).toInt(), parts.value(1).toInt());

    const auto settings = [&](World& world) {
        Settings s;
        s.launcher_language = argc > 2 ? argv[2] : "en";
        s.launcher_theme = argc > 3 ? argv[3] : "light";
        s.save(world.paths.config_file());
        world.installer.info = FakeInstaller::good_setup("setup.exe");
        world.installer.info.required_bytes = 1'100'000'000;
        script(world.binary, R"(cat > "$3" <<'J'
{"version":"0.1.0","renderer":{"backend":"vulkan","initialized":true},"tests":[
{"name":"installation_files","status":"PASS","duration_ms":12},{"name":"renderer_start","status":"PASS","duration_ms":148},
{"name":"audio_output","status":"FAIL","reason":"No playback device","duration_ms":31},{"name":"controller","status":"SKIPPED","reason":"No controller connected"},
{"name":"video_playback","status":"BLOCKED","reason":"Film files are missing"},{"name":"campaign_progression","status":"UNVERIFIED","reason":"Extended gameplay validation pending"}]}
J
exit 1)");
    };
    int failures = 0;
    const auto shot = [&](MainWindow& window, const QString& name) {
        QTest::qWait(30);
        failures += !window.grab().save(out + "/" + name + ".png");
    };
    const auto bottom = [](QWidget* page) { if (auto* area = qobject_cast<QScrollArea*>(page)) area->verticalScrollBar()->setValue(area->verticalScrollBar()->maximum()); };
    const auto idle = [](MainWindow& window) { return QTest::qWaitFor([&] { return !window.context().busy(); }, 5000); };

    {
        World world;
        settings(world);
        if (qEnvironmentVariableIsSet("PC2_CAPTURE_ART")) world.add_art();
        world.install();
        world.install("gog-1.004-en-20623-deck");
        put(world.paths.saves() / "save/games/save_000.piz", save_bytes("Berlin, second try", "Ada", 12));
        put(world.paths.saves() / "save/games/save_001.piz", save_bytes("Empire", "Ada", 21));
        put(world.paths.saves() / "save/games/auto_001.piz", save_bytes("Auto - 22.12.2026", "Ada", 22));
        put(world.paths.saves() / "save/games/save_002.piz", "damaged");
        put(world.paths.saves() / "save/piz/Margherita.piz", "recipe");
        backup_saves(world.paths.saves() / "save", world.paths.data / "save-backups");
        MainWindow window(world.services());
        window.resize(size);
        window.show();
        const char* names[] = {"play", "installation", "display", "audio", "input", "gameplay", "opponents", "saves", "diagnostics"};
        for (int i = 0; i < PageCount; ++i) {
            window.open_page(PageId(i));
            shot(window, QString("%1-%2").arg(i + 1, 2, 10, QChar('0')).arg(names[i]));
            auto* area = window.centralWidget()->findChildren<QStackedWidget*>().first()->currentWidget();
            if (qobject_cast<QScrollArea*>(area)->verticalScrollBar()->maximum() > 0) {
                bottom(area);
                shot(window, QString("%1-%2-end").arg(i + 1, 2, 10, QChar('0')).arg(names[i]));
            }
        }
        QTest::mouseClick(window.centralWidget()->findChild<QPushButton*>("self_test"), Qt::LeftButton);
        idle(window);
        qobject_cast<QScrollArea*>(window.centralWidget()->findChildren<QStackedWidget*>().first()->currentWidget())->verticalScrollBar()->setValue(0);
        shot(window, "10-diagnostics-results");
        window.open_page(InstallationPage);
        QTest::mouseClick(window.centralWidget()->findChild<QPushButton*>("verify"), Qt::LeftButton);
        idle(window);
        shot(window, "11-installation-verified");
    }
    {
        World world;
        settings(world);
        MainWindow window(world.services());
        window.resize(size);
        window.show();
        shot(window, "12-wizard-choose");
        window.wizard()->open_setup("/home/ada/Downloads/setup_pizza_connection_2_1.004.exe");
        idle(window);
        shot(window, "13-wizard-check");
        world.installer.hold = true;
        QTest::mouseClick(window.centralWidget()->findChild<QPushButton*>("import"), Qt::LeftButton);
        QTest::qWait(150);
        shot(window, "14-wizard-progress");
        world.installer.import_error = installer::Error::ExtractFailed;
        world.installer.hold = false;
        idle(window);
        shot(window, "15-wizard-error");
        world.installer.import_error = installer::Error::None;
        QTest::mouseClick(window.centralWidget()->findChild<QPushButton*>("retry"), Qt::LeftButton);
        idle(window);
        QTest::mouseClick(window.centralWidget()->findChild<QPushButton*>("import"), Qt::LeftButton);
        idle(window);
        shot(window, "16-wizard-done");
        world.installer.info.code = installer::Error::NotInno;
        world.installer.info.error = "other.exe is not an Inno Setup program.";
        window.open_wizard();
        window.wizard()->open_setup("/home/ada/Downloads/other.exe");
        idle(window);
        shot(window, "17-wizard-wrong-file");
    }
    {
        World world;
        settings(world);
        world.installer.damaged = {world.install()};
        Settings s = Settings::load(world.paths.config_file());
        s.game_dir = world.installer.known[0].game_dir;
        s.save(world.paths.config_file());
        MainWindow window(world.services());
        window.resize(size);
        window.show();
        shot(window, "18-installation-damaged");
        window.open_page(PlayPage);
        shot(window, "19-play-damaged");
    }
    // The enhanced pictures: from a local server that sends a file of the real size.
    {
        World world;
        settings(world);
        world.install();
        FileServer server(world.temp.path);
        const std::string url = server.address() + "/release";
        server.zeros = installer::kArtPack.bytes;
        server.pause_ms = 5;
        world.art = {.pack = installer::kArtPack, .folders = {}, .certificates = server.certificate_file()};
        world.art.pack.url = url;
        const fs::path part = world.paths.data / (std::string(installer::kArtPack.file) + ".part"), pictures = world.paths.data / "art";
        fs::create_directories(world.paths.data);
        std::ofstream(part).close();
        fs::resize_file(part, 412'000'000);
        const auto both = [&](MainWindow& window, const QString& name) {
            window.open_page(DisplayPage);
            shot(window, name + "-display");
            window.open_page(PlayPage);
            shot(window, name + "-play");
        };
        const auto finish = [](MainWindow& window) { return QTest::qWaitFor([&] { return !window.context().art.working(); }, 5000); };
        {
            MainWindow window(world.services());
            window.resize(size);
            window.show();
            window.context().art.start(false);
            QTest::qWait(1500);
            both(window, "20-art-download");
            window.context().art.cancel();
            finish(window);
            both(window, "21-art-cancelled");
            server.status = 404;
            window.context().art.start(false);
            finish(window);
            both(window, "22-art-error");
        }
        fs::remove(part);
        const auto installed = [&](const char* index) {
            put(pictures / "index.json", index);
            std::ofstream(pictures / "all").close();
            fs::resize_file(pictures / "all", 885'700'000);
            MainWindow window(world.services());
            window.resize(size);
            window.show();
            QTest::qWait(100);
            both(window, QString(index).contains("pack") ? "23-art-installed" : "24-art-own");
        };
        installed(R"({"schema": 1, "pack": 1})");
        installed(R"({"schema": 1})");
    }
    return failures ? 1 : 0;
}
