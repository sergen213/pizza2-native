#include <QApplication>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QSignalSpy>
#include <QSlider>
#include <QTableWidget>
#include <QTest>
#include <QThreadPool>
#include <gtest/gtest.h>
#include "fixture.h"
#include "launcher/diagnostics.h"
#include "launcher/import_wizard.h"
#include "launcher/main_window.h"
#include "../llm/fake_server.h"
#include "../llm/tls_server.h"

using namespace pc2;
using namespace pc2::launcher;
using namespace pc2::launcher::test;
using installer::Error;

namespace {
struct Ui : testing::Test {
    World world;
    std::unique_ptr<MainWindow> window;
    void SetUp() override {
        Settings s;
        s.launcher_language = "en";
        s.launcher_theme = "light";
        s.save(world.paths.config_file());
        world.installer.info = FakeInstaller::good_setup("setup.exe");
        script(world.binary, "exit 0\n");
    }
    MainWindow& open() {
        window = std::make_unique<MainWindow>(world.services());
        window->show();
        return *window;
    }
    void edit_config(auto&& f) { auto s = saved(); f(s); s.save(world.paths.config_file()); }
    Settings saved() const { return Settings::load(world.paths.config_file()); }
    template <class T = QWidget> T* find(const char* name) const {
        auto* w = window->centralWidget()->findChild<T*>(name);
        EXPECT_TRUE(w) << name;
        return w;
    }
    void click(const char* name) { QTest::mouseClick(find<QAbstractButton>(name), Qt::LeftButton); }
    bool on_step(ImportWizard::Step step) { return QTest::qWaitFor([&] { return window->wizard() && window->wizard()->step() == step && !window->context().busy(); }, 5000); }
    bool idle() { return QTest::qWaitFor([&] { return !window->context().busy(); }, 5000); }
    // Text of the message strips that can be seen.
    QString banners() const {
        QString out;
        for (auto* b : window->centralWidget()->findChildren<QFrame*>("banner"))
            if (b->isVisible()) for (auto* l : b->findChildren<QLabel*>()) out += l->accessibleName();
        return out;
    }
};
} // namespace

// ---- which screen opens ----
TEST_F(Ui, ValidInstallationOpensTheLauncherNotTheWizard) {
    const auto dir = world.install();
    edit_config([&](Settings& s) { s.game_dir = dir; });
    open();
    EXPECT_FALSE(window->wizard());
    EXPECT_EQ(window->page(), PlayPage);
    EXPECT_TRUE(find<QPushButton>("play")->isEnabled());
    EXPECT_EQ(find<QPushButton>("play")->text(), "Play");
}
TEST_F(Ui, NothingInstalledOpensTheWizard) {
    open();
    ASSERT_TRUE(window->wizard());
    EXPECT_EQ(window->wizard()->step(), ImportWizard::Source);
    click("skip"); // still usable without the game
    EXPECT_FALSE(window->wizard());
    EXPECT_EQ(find<QPushButton>("play")->text(), "Import the game");
    click("play");
    EXPECT_TRUE(window->wizard());
}
TEST_F(Ui, EarlierImportIsFoundWithoutConfiguration) {
    const auto dir = world.install();
    open();
    EXPECT_FALSE(window->wizard());
    window->context().settings.flush();
    EXPECT_EQ(saved().game_dir, dir);
}
TEST_F(Ui, MissingFolderFallsBackToAnotherImport) {
    const auto dir = world.install();
    edit_config([&](Settings& s) { s.game_dir = world.temp.path / "unplugged"; });
    open();
    EXPECT_FALSE(window->wizard());
    EXPECT_EQ(window->context().settings.get().game_dir, dir);
}
TEST_F(Ui, StoreCopyIsUsedWithoutTheWizard) {
    world.installer.external = {FakeInstaller::at(world.temp.path / "steam/Pizza Connection 2", false)};
    open();
    EXPECT_FALSE(window->wizard());
    EXPECT_EQ(window->context().settings.get().game_dir, world.installer.external[0].game_dir);
}
TEST_F(Ui, DamagedInstallationOpensTheInstallationPage) {
    const auto dir = world.install();
    world.installer.damaged = {dir};
    world.install("other-copy"); // a damaged choice is reported, never swapped silently
    edit_config([&](Settings& s) { s.game_dir = dir; });
    open();
    EXPECT_FALSE(window->wizard());
    EXPECT_EQ(window->page(), InstallationPage);
    EXPECT_TRUE(banners().contains("Resources/main.pak")) << banners().toStdString();
    window->play();
    EXPECT_FALSE(window->game().running());
}

TEST_F(Ui, SelectsDamagedSecondImportForRepair) {
    const auto first = world.install();
    const auto second = world.install("damaged-copy");
    world.installer.damaged = {second};
    edit_config([&](Settings& s) { s.game_dir = first; });
    open();
    ASSERT_TRUE(window->context().ready());
    window->open_page(InstallationPage);
    click("use_installation");
    ASSERT_TRUE(QTest::qWaitFor([&] { return window->context().settings.get().game_dir == second; }));
    EXPECT_EQ(saved().game_dir, second);
    EXPECT_FALSE(window->context().ready());
    EXPECT_TRUE(find("repair")->isEnabled());
    EXPECT_TRUE(banners().contains("Resources/main.pak"));
    EXPECT_TRUE(banners().contains("Repair"));
}

TEST_F(Ui, MissingExecutableOfAnImportSuggestsRepair) {
    const auto dir = world.install();
    world.installer.no_exe = {dir};
    open(); // not configured: found as an earlier import, and still no wizard
    EXPECT_FALSE(window->wizard());
    EXPECT_EQ(window->page(), InstallationPage);
    EXPECT_TRUE(banners().contains("fastfood2.exe: missing")) << banners().toStdString();
    EXPECT_TRUE(banners().contains("Repair"));
    EXPECT_FALSE(banners().contains("not supported"));
    EXPECT_TRUE(find("repair")->isEnabled());

    window->open_wizard(); // importing again leads to the same answer
    window->wizard()->open_folder(qs(dir)); // the test double registers it as a copy used in place
    ASSERT_TRUE(on_step(ImportWizard::Finished));
    EXPECT_EQ(find<QLabel>("result_title")->text(), error_headline(Error::InvalidData));
}
TEST_F(Ui, OtherGameVersionIsReportedAsUnsupported) {
    const auto dir = world.install();
    world.installer.unsupported = {dir};
    edit_config([&](Settings& s) { s.game_dir = dir; });
    open();
    EXPECT_EQ(window->page(), InstallationPage);
    EXPECT_TRUE(banners().contains("not supported"));
}
TEST_F(Ui, CopyUsedInPlaceIsBlockedOnlyByRequiredFiles) {
    world.installer.external = {FakeInstaller::at(world.temp.path / "steam/PC2", false)};
    world.installer.incomplete = {world.installer.external[0].game_dir};
    open();
    EXPECT_FALSE(window->wizard());
    EXPECT_EQ(window->page(), PlayPage);
    EXPECT_EQ(find<QPushButton>("play")->text(), "Play");
    window->open_page(InstallationPage);
    EXPECT_TRUE(banners().contains("cs.txt")) << banners().toStdString();
    EXPECT_TRUE(banners().contains("starts without"));
    window.reset();

    world.installer.incomplete.clear();
    world.installer.damaged = {world.installer.external[0].game_dir};
    open();
    EXPECT_FALSE(window->context().ready());
}

// ---- import wizard ----
TEST_F(Ui, ImportEndsWithPlay) {
    open();
    window->wizard()->open_setup("/tmp/setup.exe");
    ASSERT_TRUE(on_step(ImportWizard::Check));
    EXPECT_TRUE(find<QPushButton>("import")->isEnabled());
    world.installer.hold = true;
    click("import");
    ASSERT_TRUE(QTest::qWaitFor([&] { return world.installer.import_running.load(); }));
    EXPECT_EQ(window->wizard()->step(), ImportWizard::Working);
    world.installer.hold = false;
    ASSERT_TRUE(on_step(ImportWizard::Finished));
    EXPECT_EQ(saved().game_dir, world.paths.installs() / "gog-1.004-en-20623");
    EXPECT_TRUE(find("play")->isVisible());

    script(world.binary, "echo \"$@\" > '" + (world.temp.path / "arguments").string() + "'\n");
    QSignalSpy stopped(&window->game(), &GameRunner::stopped);
    click("play");
    ASSERT_TRUE(stopped.wait(5000));
    EXPECT_EQ(slurp(world.temp.path / "arguments"), "--skip-launcher\n");
    EXPECT_FALSE(window->wizard());
}
TEST_F(Ui, CancelledImportInstallsNothing) {
    open();
    window->wizard()->open_setup("/tmp/setup.exe");
    ASSERT_TRUE(on_step(ImportWizard::Check));
    world.installer.hold = true;
    click("import");
    ASSERT_TRUE(QTest::qWaitFor([&] { return world.installer.import_running.load(); }));
    click("cancel");
    ASSERT_TRUE(on_step(ImportWizard::Check));
    EXPECT_TRUE(world.installer.saw_cancel);
    EXPECT_TRUE(saved().game_dir.empty());
    EXPECT_TRUE(find("import")->isEnabled()); // can be started again
}
TEST_F(Ui, FailedImportExplainsAndOffersRetry) {
    world.installer.import_error = Error::ExtractFailed;
    open();
    window->wizard()->open_setup("/tmp/setup.exe");
    ASSERT_TRUE(on_step(ImportWizard::Check));
    click("import");
    ASSERT_TRUE(on_step(ImportWizard::Finished));
    EXPECT_EQ(find<QLabel>("result_title")->text(), error_headline(Error::ExtractFailed));
    EXPECT_FALSE(find("play")->isVisible());
    EXPECT_TRUE(saved().game_dir.empty());
    world.installer.import_error = Error::None;
    click("retry");
    ASSERT_TRUE(on_step(ImportWizard::Check));
}
TEST_F(Ui, UnusableInstallersCannotBeImported) {
    open();
    auto* wizard = window->wizard();
    for (const auto code : {Error::NotInno, Error::NotPizza2, Error::InvalidData, Error::Io}) {
        world.installer.info.code = code;
        wizard->open_setup("/tmp/other.exe");
        ASSERT_TRUE(idle());
        EXPECT_EQ(wizard->step(), ImportWizard::Source);
        EXPECT_TRUE(banners().contains(error_headline(code)));
    }

    world.installer.info = FakeInstaller::good_setup({});
    world.installer.info.missing_bin_files = {"/tmp/setup-1.bin"};
    world.installer.info.code = Error::MissingBin;
    wizard->open_setup("/tmp/setup.exe");
    ASSERT_TRUE(on_step(ImportWizard::Check));
    EXPECT_FALSE(find("import")->isEnabled());
    EXPECT_TRUE(banners().contains("setup-1.bin"));

    world.installer.info = FakeInstaller::good_setup({});
    world.installer.info.required_bytes = uint64_t(1) << 60;
    click("back");
    wizard->open_setup("/tmp/setup.exe");
    ASSERT_TRUE(on_step(ImportWizard::Check));
    EXPECT_FALSE(find("import")->isEnabled());
}
TEST_F(Ui, DroppedFilesChooseTheSetupProgram) {
    open();
    window->wizard()->open_paths({"/tmp/setup-1.bin"});
    EXPECT_EQ(window->wizard()->step(), ImportWizard::Source);
    EXPECT_FALSE(window->context().busy());
    window->wizard()->open_paths({"/tmp/setup-1.bin", "/tmp/SETUP.EXE"});
    ASSERT_TRUE(on_step(ImportWizard::Check));
}
TEST_F(Ui, ChosenDestinationReachesTheInstaller) {
    open();
    window->wizard()->open_setup("/tmp/setup.exe");
    ASSERT_TRUE(on_step(ImportWizard::Check));
    find<QLineEdit>("destination")->setText("relative");
    EXPECT_FALSE(find("import")->isEnabled());
    const fs::path target = world.temp.path / "Büyük Disk";
    find<QLineEdit>("destination")->setText(qs(target));
    click("import");
    ASSERT_TRUE(on_step(ImportWizard::Finished));
    EXPECT_EQ(world.installer.import_root, target);
}
TEST_F(Ui, ClosingDuringAnImportAsksFirst) {
    open();
    window->wizard()->open_setup("/tmp/setup.exe");
    ASSERT_TRUE(on_step(ImportWizard::Check));
    world.installer.hold = true;
    click("import");
    ASSERT_TRUE(QTest::qWaitFor([&] { return world.installer.import_running.load(); }));
    window->close();
    EXPECT_TRUE(window->isVisible());
    auto* question = window->findChild<QMessageBox*>("question");
    ASSERT_TRUE(question);
    for (auto* b : question->buttons()) if (question->buttonRole(b) == QMessageBox::AcceptRole) b->click();
    ASSERT_TRUE(QTest::qWaitFor([&] { return !window->isVisible(); }));
    EXPECT_TRUE(world.installer.saw_cancel);
}

// ---- settings ----
TEST_F(Ui, OpeningEveryPageKeepsUnusualSettings) {
    edit_config([&](Settings& s) {
        s.game_dir = world.install();
        s.width = 1234; s.height = 777; s.fps_limit = 75; s.background_fps = 7; s.display = 5; s.audio_device = "Gone";
        s.mouse_sensitivity = 5.5; s.scroll_speed = 900; s.autosave_minutes = 7; s.log_level = "off";
        s.llm_players = "2,4"; s.llm_partner = "other"; s.llm_context = 12345; s.llm_timeout = 77; s.llm_pause = 3; s.llm_requests_a_day = 7; s.llm_requests = 33; s.llm_model = "own"; s.llm_key = "k"; s.llm_parallel = 2;
    });
    std::ofstream(world.paths.config_file(), std::ios::app) << "[future]\noption = 1\n";
    const auto before = Settings::load(world.paths.config_file());
    open();
    for (int i = 0; i < PageCount; ++i) window->open_page(PageId(i));
    window->context().settings.change([](Settings& s) { s.vsync = false; });
    window->context().settings.flush();
    const auto after = saved();
    EXPECT_FALSE(after.vsync);
    EXPECT_EQ(std::tie(after.width, after.height, after.fps_limit, after.background_fps, after.display, after.audio_device, after.mouse_sensitivity, after.scroll_speed, after.autosave_minutes, after.log_level),
              std::tie(before.width, before.height, before.fps_limit, before.background_fps, before.display, before.audio_device, before.mouse_sensitivity, before.scroll_speed, before.autosave_minutes, before.log_level));
    EXPECT_EQ(std::tie(after.llm_players, after.llm_timeout, after.llm_pause, after.llm_requests_a_day, after.llm_requests, after.llm_model, after.llm_key, after.llm_parallel),
              std::tie(before.llm_players, before.llm_timeout, before.llm_pause, before.llm_requests_a_day, before.llm_requests, before.llm_model, before.llm_key, before.llm_parallel));
    IniFile ini;
    ini.load(world.paths.config_file());
    EXPECT_EQ(ini.get("future.option"), "1");
}
TEST_F(Ui, ProfilesAndArtworkAreIndependentSettings) {
    world.install();
    world.add_art();
    open();
    click("enhanced");
    window->context().settings.flush();
    EXPECT_EQ(saved().art, Art::Enhanced);
    EXPECT_EQ(saved().aspect, Aspect::Wide);
    auto* art = find("art");
    QTest::mouseClick(art->findChildren<QPushButton*>()[0], Qt::LeftButton);
    window->context().settings.flush();
    EXPECT_EQ(saved().art, Art::Original);
    EXPECT_EQ(saved().aspect, Aspect::Wide);
    EXPECT_FALSE(find<QAbstractButton>("enhanced")->isChecked());
    click("classic");
    EXPECT_EQ(profile_of(window->context().settings.get()), Profile::Classic);
}
TEST_F(Ui, ControlsWorkFromTheKeyboard) {
    world.install();
    open();
    ASSERT_TRUE(QTest::qWaitForWindowActive(window.get()));
    QTest::keyClick(window.get(), Qt::Key_4, Qt::ControlModifier);
    ASSERT_EQ(window->page(), AudioPage);
    auto* slider = find<QSlider>("master_volume_slider");
    slider->setFocus();
    QTest::keyClick(slider, Qt::Key_Left);
    window->open_page(GameplayPage);
    QTest::keyClick(find("skip_launcher"), Qt::Key_Space);
    window->context().settings.flush();
    EXPECT_EQ(saved().master_volume, 95);
    EXPECT_TRUE(saved().skip_launcher);
}
TEST_F(Ui, LauncherLanguageChangesAtOnce) {
    world.install();
    open();
    const QString english = page_info(SavesPage).name;
    for (const char* language : {"de", "tr"}) {
        window->context().settings.change([&](Settings& s) { s.launcher_language = language; });
        ASSERT_TRUE(QTest::qWaitFor([&] { return page_info(SavesPage).name != english; }));
        window->context().settings.flush();
        EXPECT_EQ(saved().launcher_language, language);
        window->context().settings.change([](Settings& s) { s.launcher_language = "en"; });
        ASSERT_TRUE(QTest::qWaitFor([&] { return page_info(SavesPage).name == english; }));
    }
}

TEST_F(Ui, ArtworkSwitchNeedsAPack) {
    world.install();
    edit_config([](Settings& s) { s.art = Art::Enhanced; });
    open();
    EXPECT_FALSE(find("art")->isEnabled());
    EXPECT_FALSE(find("art")->accessibleDescription().contains("menus and controls"));
    window->context().settings.change([](Settings& s) { s.vsync = false; });
    window->context().settings.flush();
    EXPECT_EQ(saved().art, Art::Enhanced); // the stored choice waits for a pack
    window.reset();

    put(world.binary.parent_path().parent_path() / "share/pizza2-native/art/index.json", "{}"); // next to the program
    open();
    EXPECT_TRUE(find("art")->isEnabled());
    EXPECT_TRUE(find("art")->accessibleDescription().contains("menus and controls"));
}
TEST_F(Ui, ResolutionBelongsToWindowedMode) {
    world.install();
    open();
    window->open_page(DisplayPage);
    for (const auto& [mode, enabled] : {std::pair{WindowMode::Fullscreen, false}, {WindowMode::Windowed, true}, {WindowMode::Borderless, false}}) {
        window->context().settings.change([&](Settings& s) { s.window_mode = mode; });
        EXPECT_EQ(find("resolution")->isEnabled(), enabled);
    }
}

// ---- opponents page ----
TEST_F(Ui, OpponentsPageShowsOnlyWhatBelongsToTheChoice) {
    open();
    window->open_page(OpponentsPage);
    auto* partner = find<QComboBox>("llm_partner");
    const std::vector<std::string> parts{"server", "claude", "codex", "command"};
    ASSERT_EQ(partner->count(), int(parts.size()));
    for (int i = 0; i < partner->count(); ++i) {
        partner->setCurrentIndex(i);
        for (const auto& p : parts) {
            const auto* part = find(("llm_part_" + p).c_str());
            EXPECT_TRUE(QTest::qWaitFor([&] { return part->isVisible() == (p == parts[size_t(i)]); })) << p << " hidden " << part->isHidden() << " parent " << part->parentWidget()->isVisible();
        }
        window->context().settings.flush();
        EXPECT_EQ(saved().llm_partner, parts[size_t(i)]);
    }
    const fs::path ask = world.temp.path / "ask"; // the others are real programs, which a test must not start
    script(ask, "cat > /dev/null; echo '{\"moves\":[{\"move\":\"wait\",\"hours\":3}]}'\n");
    find<QLineEdit>("llm_command")->setText(QString::fromStdString(ask.string()));
    click("llm_test");
    ASSERT_TRUE(idle());
    EXPECT_TRUE(banners().contains("The model can play")) << banners().toStdString();
    find<QLineEdit>("llm_command")->setText("/nowhere/ask");
    click("llm_test");
    ASSERT_TRUE(idle());
    EXPECT_TRUE(banners().contains("The program cannot be used")) << banners().toStdString();
}
TEST_F(Ui, ConnectionToALanguageModelCanBeTested) {
    namespace fake = pc2::llm::test;
    world.install();
    fake::FakeServer server(fake::good), silent(fake::ways().at("silent"));
    open();
    window->open_page(OpponentsPage);
    EXPECT_FALSE(find<QAbstractButton>("llm")->isChecked());
    click("llm_test"); // without an address
    ASSERT_TRUE(idle());
    EXPECT_TRUE(banners().contains("cannot be used")) << banners().toStdString();

    find<QLineEdit>("llm_address")->setText(QString::fromStdString(" " + server.address() + " "));
    find<QLineEdit>("llm_key")->setText("secret");
    click("llm");
    click("llm_test");
    ASSERT_TRUE(idle());
    EXPECT_TRUE(banners().contains("The model can play")) << banners().toStdString();
    EXPECT_TRUE(banners().contains("small-model, big-model"));
    EXPECT_TRUE(server.requests().at(0).headers.contains("Bearer secret"));
    window->context().settings.flush();
    EXPECT_TRUE(saved().llm);
    EXPECT_EQ(saved().llm_address, server.address());

    find<QLineEdit>("llm_address")->setText(QString::fromStdString(silent.address()));
    silent.models_status = 500;
    click("llm_test");
    ASSERT_TRUE(idle());
    EXPECT_TRUE(banners().contains("The server reports an error of its own")) << banners().toStdString();
    silent.models_status = 200;
    click("llm_test"); // never answers
    ASSERT_TRUE(QTest::qWaitFor([&] { return silent.count() > 0; }));
    EXPECT_TRUE(window->context().busy());
    const auto begin = std::chrono::steady_clock::now();
    window.reset();
    QThreadPool::globalInstance()->waitForDone();
    EXPECT_LT(std::chrono::steady_clock::now() - begin, std::chrono::seconds(1));
}

TEST_F(Ui, FailedConnectionsAreNamedInEveryLanguage) {
    namespace fake = pc2::llm::test;
    world.install();
    fake::FakeServer key(fake::good), broken(fake::good), refusing(fake::good);
    key.models_status = 401;
    broken.models_status = 503;
    refusing.models_status = 404;
    const fake::HandshakeServer own_certificate(true), plain(false);
    std::string nobody;
    { const fake::FakeServer gone(fake::good); nobody = gone.address(); }
    struct Case { std::string address; const char *en, *de, *tr; };
    const Case cases[] = {
        {own_certificate.address(), "The certificate of the server was refused", "Das Zertifikat des Servers wurde abgelehnt", "Sunucunun sertifikası reddedildi"},
        {plain.address(), "No encrypted connection to the server", "Keine verschlüsselte Verbindung zum Server", "Sunucuya şifreli bağlantı kurulamadı"},
        {key.address(), "The key is missing or wrong", "Der Schlüssel fehlt oder ist falsch", "Anahtar eksik veya yanlış"},
        {broken.address(), "The server reports an error of its own", "Der Server meldet einen eigenen Fehler", "Sunucu kendi içinde bir hata bildiriyor"},
        {refusing.address(), "The server refused the request", "Der Server hat die Anfrage abgelehnt", "Sunucu isteği reddetti"},
        {nobody, "Nobody answers at this address", "Unter dieser Adresse antwortet niemand", "Bu adreste kimse yanıt vermiyor"},
    };
    for (const auto& [language, headline] : {std::pair{"en", &Case::en}, {"de", &Case::de}, {"tr", &Case::tr}}) {
        edit_config([&](Settings& s) { s.launcher_language = language; });
        open();
        window->open_page(OpponentsPage);
        for (const auto& c : cases) {
            find<QLineEdit>("llm_address")->setText(QString::fromStdString(c.address));
            click("llm_test");
            ASSERT_TRUE(idle());
            EXPECT_TRUE(banners().contains(QString::fromUtf8(c.*headline))) << language << ": " << banners().toStdString();
            EXPECT_EQ(banners().contains("http://"), c.address.starts_with("https")) << banners().toStdString();
        }
        window.reset();
    }
}

// ---- saves page ----
TEST_F(Ui, SavesCanBeBackedUpAndRestored) {
    world.install();
    const fs::path save = world.paths.saves() / "save/games/save_000.piz";
    put(save, save_bytes("First", "Ada", 5));
    open();
    window->open_page(SavesPage);
    auto* table = find<QTableWidget>("saves");
    ASSERT_EQ(table->rowCount(), 1);
    EXPECT_EQ(table->item(0, 0)->text(), "First");
    click("backup");
    ASSERT_TRUE(idle());
    put(save, save_bytes("Second", "Ada", 6));
    auto* backups = find<QListWidget>("backups");
    ASSERT_EQ(backups->count(), 1);
    backups->setCurrentRow(0);
    click("restore");
    auto* question = window->findChild<QMessageBox*>("question");
    ASSERT_TRUE(question);
    for (auto* b : question->buttons()) if (question->buttonRole(b) == QMessageBox::AcceptRole) b->click();
    ASSERT_TRUE(idle());
    EXPECT_EQ(table->item(0, 0)->text(), "First");
    EXPECT_EQ(backups->count(), 2); // the saves from before the restore are kept
}

TEST_F(Ui, SaveFolderInTheOriginalGameIsRefused) {
    const auto game = world.install();
    open();
    auto& context = window->context();
    fs::create_directories(game / "save");
    fs::create_directory_symlink(game, world.temp.path / "link");
    for (const auto& dir : {game, game / "save", world.temp.path / "link/save", world.paths.data / "other/.." / fs::relative(game, world.paths.data)}) {
        EXPECT_FALSE(context.set_save_dir(dir)) << dir;
        EXPECT_TRUE(context.settings.get().save_dir.empty());
    }
    EXPECT_TRUE(context.set_save_dir(game.string() + "-saves")); // a sibling with the same beginning
    EXPECT_EQ(context.settings.get().save_dir, game.string() + "-saves");
}

// ---- running the game ----
TEST_F(Ui, WindowHidesWhileTheGameRunsAndReturns) {
    world.install();
    script(world.binary, "sleep 0.3\n");
    open();
    window->play();
    ASSERT_TRUE(QTest::qWaitFor([&] { return !window->isVisible(); }));
    EXPECT_TRUE(window->game().running());
    ASSERT_TRUE(QTest::qWaitFor([&] { return window->isVisible(); }));
    EXPECT_FALSE(window->findChild<QMessageBox*>("problem"));
}
TEST_F(Ui, FailedGameShowsReasonAndLog) {
    world.install();
    for (const auto& [body, headline] : {std::pair{"echo no graphics device >&2; exit 3\n", "error code 3"}, {"kill -SEGV $$\n", "unexpectedly"}, {"", "could not be started"}}) {
        if (*body) script(world.binary, body);
        else fs::remove(world.binary);
        open();
        window->play();
        QMessageBox* box = nullptr;
        ASSERT_TRUE(QTest::qWaitFor([&] { return (box = window->findChild<QMessageBox*>("problem")) != nullptr; })) << headline;
        EXPECT_TRUE(window->isVisible());
        EXPECT_TRUE(box->text().contains(headline)) << box->text().toStdString();
        if (box->text().contains('3')) {
            EXPECT_TRUE(box->informativeText().contains("no graphics device"));
            EXPECT_TRUE(box->informativeText().contains(qs(world.paths.state / "logs"))) << box->informativeText().toStdString();
        }
        window.reset();
    }
}

TEST_F(Ui, DirectoryOptionsReachTheGameAndTheTools) {
    world.install();
    world.directory_arguments = {"--config-dir", "/a b"};
    script(world.binary, "for a; do echo \"$a\"; done > '" + (world.temp.path / "arguments").string() + "'\n");
    open();
    QSignalSpy stopped(&window->game(), &GameRunner::stopped);
    window->play();
    ASSERT_TRUE(stopped.wait(5000));
    EXPECT_EQ(slurp(world.temp.path / "arguments"), "--config-dir\n/a b\n--skip-launcher\n");
    window->open_page(DiagnosticsPage);
    click("self_test");
    ASSERT_TRUE(idle());
    EXPECT_TRUE(slurp(world.temp.path / "arguments").starts_with("--config-dir\n/a b\n--self-test\n"));
}

// ---- diagnostics ----
TEST(SelfTestReport, UnknownResultsAreNeverPasses) {
    const auto r = parse_self_test(R"({"tests":[{"name":"a","status":"PASS","duration_ms":12},{"name":"b","status":"pass"},{"name":"c"},{"name":"d","status":"BLOCKED","reason":"no GPU"}]})");
    ASSERT_TRUE(r.valid);
    EXPECT_EQ(r.count(TestStatus::Pass), 1);
    EXPECT_EQ(r.count(TestStatus::Unverified), 2);
    EXPECT_EQ(r.count(TestStatus::Blocked), 1);
    EXPECT_FALSE(parse_self_test("{").valid);
    EXPECT_FALSE(parse_self_test(R"({"tests":[]})").valid);
}
TEST_F(Ui, SelfTestResultsAreShownAsReported) {
    world.install();
    script(world.binary, R"(echo '{"tests":[{"name":"a","status":"PASS"},{"name":"b","status":"UNVERIFIED","reason":"later"}]}' > "$3"; exit 0)");
    open();
    window->open_page(DiagnosticsPage);
    click("self_test");
    ASSERT_TRUE(idle());
    auto* results = find<QTableWidget>("results");
    ASSERT_EQ(results->rowCount(), 2);
    EXPECT_EQ(results->item(1, 0)->text(), "UNVERIFIED");
    EXPECT_FALSE(banners().contains("All tests passed"));

    script(world.binary, R"(echo '{"tests":[{"name":"a","status":"PASS"}]}' > "$3"; exit 1)");
    click("self_test");
    ASSERT_TRUE(idle());
    EXPECT_FALSE(banners().contains("All tests passed")); // the exit code disagrees with the report
    EXPECT_TRUE(banners().contains("error code 1"));

    script(world.binary, "echo broken; exit 1\n");
    click("self_test");
    ASSERT_TRUE(idle());
    EXPECT_FALSE(results->isVisible());
    EXPECT_TRUE(banners().contains("no results")) << banners().toStdString();
}

int main(int argc, char** argv) {
    testing::InitGoogleTest(&argc, argv);
    qputenv("QT_QPA_PLATFORM", "offscreen"); // never a window on the desktop, also when started by hand
    qputenv("SDL_AUDIODRIVER", "dummy");
    QApplication app(argc, argv);
    QApplication::setQuitOnLastWindowClosed(false);
    return RUN_ALL_TESTS();
}
