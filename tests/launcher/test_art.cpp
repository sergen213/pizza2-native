#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTest>
#include <csignal>
#include <gtest/gtest.h>
#include <random>
#include <sys/wait.h>
#include "../installer/art_tar.h"
#include "file_server.h"
#include "fixture.h"
#include "installer/internal.h"
#include "launcher/main_window.h"

using namespace pc2;
using namespace pc2::launcher;
using namespace pc2::launcher::test;
using installer::test::pack;

namespace {
// The launcher with a server of its own, which has pack 5.
struct ArtUi : testing::Test {
    World world;
    FileServer server{world.temp.path};
    std::string hash;
    std::unique_ptr<MainWindow> window;
    const fs::path art = world.paths.data / "art", part = world.paths.data / "pack-5.tar.part";

    void SetUp() override {
        Settings s;
        s.launcher_language = "en";
        s.save(world.paths.config_file());
        script(world.binary, "exit 0\n");
        world.install();
        std::string big(3'000'000, '\0');
        std::minstd_rand random(1);
        for (char& c : big) c = char(random());
        offer(pack(5, {{"grounds/ber.bc1", big}, {"images/a.bc7", "new"}}));
    }
    // What the program knows; the server has the same unless a test changes it.
    void offer(const std::string& file) {
        server.file = file;
        hash = installer::detail::sha256_text(file);
        url_ = server.address() + "/release";
        world.art = {.pack = {5, "pack-5.tar", url_, file.size(), hash}, .folders = {}, .certificates = server.certificate_file()};
    }
    MainWindow& open(PageId page = PlayPage) {
        window = std::make_unique<MainWindow>(world.services());
        window->show();
        window->open_page(page);
        return *window;
    }
    ArtDownload& download() { return window->context().art; }
    // On the page that is shown: both have these buttons.
    QPushButton* find(const char* name) const {
        for (auto* b : window->centralWidget()->findChildren<QPushButton*>(name)) if (b->isVisible()) return b;
        return nullptr;
    }
    bool click(const char* name) {
        auto* b = find(name);
        if (b) QTest::mouseClick(b, Qt::LeftButton);
        return b;
    }
    QString shown() const {
        QString out;
        for (auto* l : window->centralWidget()->findChildren<QLabel*>()) if (l->isVisible()) out += l->text() + "\n";
        return out;
    }
    bool ended() { return QTest::qWaitFor([&] { return !download().working(); }, 20000); }
    Settings saved() { window->context().settings.flush(); return Settings::load(world.paths.config_file()); }
    void old_pack() { put(art / "index.json", installer::test::index_of(4)); put(art / "images/a.bc7", "old"); }
    void answer(bool yes) {
        auto* question = window->findChild<QMessageBox*>("question");
        ASSERT_TRUE(question);
        for (auto* b : question->buttons()) if (question->buttonRole(b) == (yes ? QMessageBox::AcceptRole : QMessageBox::RejectRole)) b->click();
        QTest::qWait(0);
    }
    void expect_installed() {
        EXPECT_EQ(download().result().error, installer::Error::None) << download().result().message;
        EXPECT_EQ(installer::installed_pack(world.paths), 5u);
        EXPECT_EQ(slurp(art / "images/a.bc7"), "new");
        EXPECT_EQ(saved().art, Art::Enhanced);
        EXPECT_FALSE(fs::exists(part));
    }
    // Another program that shows the installed pictures.
    pid_t start_game() const {
        int ready[2];
        EXPECT_EQ(::pipe(ready), 0);
        const pid_t pid = ::fork();
        if (pid == 0) {
            const char yes = installer::use_art(world.paths) ? 'y' : 'n';
            [[maybe_unused]] const ssize_t n = ::write(ready[1], &yes, 1);
            for (;;) ::pause();
        }
        char yes = 0;
        EXPECT_EQ(::read(ready[0], &yes, 1), 1);
        EXPECT_EQ(yes, 'y');
        ::close(ready[0]);
        ::close(ready[1]);
        return pid;
    }
    static void end(pid_t pid) { ::kill(pid, SIGKILL); ::waitpid(pid, nullptr, 0); }
private:
    std::string url_;
};
} // namespace

TEST_F(ArtUi, OneClickInstallsThePicturesAndSwitchesThemOn) {
    open();
    QTest::qWait(300);
    EXPECT_TRUE(server.requests().empty());         // never by itself
    ASSERT_TRUE(find("art_get"));
    EXPECT_EQ(find("art_get")->text(), "Download enhanced pictures (3 MB)");
    EXPECT_FALSE(window->centralWidget()->findChild<QWidget*>("art")->isEnabled());
    ASSERT_TRUE(click("art_get"));
    EXPECT_FALSE(window->findChild<QMessageBox*>());
    EXPECT_EQ(window->page(), PlayPage);
    ASSERT_TRUE(ended());
    expect_installed();
    EXPECT_EQ(server.requests(), (std::vector<std::string>{"/release", "/file"}));
    // Without a new start of the launcher, on every page.
    EXPECT_TRUE(window->centralWidget()->findChild<QWidget*>("art")->isEnabled());
    EXPECT_FALSE(find("art_get"));
    window->open_page(DisplayPage);
    EXPECT_FALSE(find("art_get"));
    EXPECT_TRUE(find("art_remove"));
    EXPECT_TRUE(QTest::qWaitFor([&] { return shown().contains("The pictures take up 3 MB"); })) << shown().toStdString();
}
TEST_F(ArtUi, CancelledDownloadGoesOnWhereItStopped) {
    server.pause_ms = 20;
    open(DisplayPage);
    ASSERT_TRUE(click("art_get"));
    ASSERT_TRUE(QTest::qWaitFor([&] { return download().progress().done > 500'000 && download().progress().speed > 0; }));
    EXPECT_TRUE(shown().contains("per second")) << shown().toStdString();
    EXPECT_EQ(window->focusWidget(), find("art_cancel")); // and not the next setting of the page
    window->open_page(PlayPage);                    // it goes on, and can be seen there, too
    EXPECT_TRUE(find("art_cancel"));
    window->open_page(DisplayPage);
    ASSERT_TRUE(click("art_cancel"));
    ASSERT_TRUE(ended());
    const auto kept = fs::file_size(part);
    EXPECT_GT(kept, 500'000u);
    EXPECT_LT(kept, server.file.size());
    EXPECT_FALSE(fs::exists(art));
    ASSERT_TRUE(find("art_get"));
    EXPECT_TRUE(find("art_get")->text().startsWith("Continue the download (")) << find("art_get")->text().toStdString();
    server.pause_ms = 0;
    open();                                         // also in another launcher
    ASSERT_TRUE(click("art_get"));
    ASSERT_TRUE(ended());
    expect_installed();
    EXPECT_EQ(server.requests().back(), "/file bytes=" + std::to_string(kept) + "-");
}
TEST_F(ArtUi, LostConnectionIsToldAndContinued) {
    server.lose_after = 1'000'000;
    open();
    ASSERT_TRUE(click("art_get"));
    ASSERT_TRUE(ended());
    EXPECT_TRUE(shown().contains("There is no connection to the server")) << shown().toStdString();
    const auto kept = fs::file_size(part);
    EXPECT_GT(kept, 0u);
    server.lose_after = 0;
    ASSERT_TRUE(click("art_get"));
    ASSERT_TRUE(ended());
    expect_installed();
    EXPECT_EQ(server.requests().back(), "/file bytes=" + std::to_string(kept) + "-");
    EXPECT_FALSE(shown().contains("There is no connection"));
}
TEST_F(ArtUi, StartsAnewWithoutRangesAndWhenTheFirstPartIsWrong) {
    put(part, server.file.substr(0, 1'000'000));
    server.ranges = false;
    open();
    ASSERT_TRUE(click("art_get"));
    ASSERT_TRUE(ended());
    expect_installed();
    EXPECT_EQ(server.requests().size(), 2u);        // the server sent everything at once
    window.reset();

    server.ranges = true;
    for (const std::string& wrong : {std::string(1'000'000, 'x'), std::string(server.file.size(), 'x'), std::string(server.file.size() + 5, 'x')}) {
        fs::remove_all(art);
        put(part, wrong);
        open();
        ASSERT_TRUE(click("art_get"));
        ASSERT_TRUE(ended());
        expect_installed();
        EXPECT_EQ(server.requests().back(), "/file");
        window.reset();
    }
}
TEST_F(ArtUi, WrongFileOfTheServerChangesNothing) {
    old_pack();
    const std::string right = server.file;
    server.file[2000] ^= 1;
    open(DisplayPage);
    ASSERT_TRUE(click("art_get"));
    ASSERT_TRUE(ended());
    EXPECT_TRUE(shown().contains("The downloaded file is damaged")) << shown().toStdString();
    for (const std::string& other : {right + std::string(1000, 'x'), right.substr(0, 5000)}) {
        server.file = other;
        ASSERT_TRUE(click("art_get"));
        ASSERT_TRUE(ended());
        EXPECT_EQ(download().result().error, installer::Error::InvalidData);
    }
    EXPECT_FALSE(fs::exists(part));
    EXPECT_EQ(slurp(art / "images/a.bc7"), "old");
    EXPECT_EQ(saved().art, Art::Original);
    server.file = right;
    ASSERT_TRUE(click("art_get"));
    ASSERT_TRUE(ended());
    expect_installed();
}
TEST_F(ArtUi, FailuresAreNamed) {
    const auto text = [&] {
        open();
        EXPECT_TRUE(click("art_get"));
        EXPECT_TRUE(ended());
        EXPECT_FALSE(fs::exists(art));
        EXPECT_FALSE(fs::exists(part));
        EXPECT_TRUE(find("art_get"));
        const QString out = shown();
        window.reset();
        return out.toStdString();
    };
    server.status = 404;
    EXPECT_TRUE(text().contains("The pictures are not on the server"));
    server.status = 503;
    EXPECT_TRUE(text().contains("error 503"));
    server.status = 200;
    // Nothing but https, also behind a redirect, and only with a certificate that somebody vouches for.
    server.redirect = "http" + server.address().substr(5) + "/file";
    EXPECT_TRUE(text().contains("There is no safe connection"));
    EXPECT_EQ(server.requests().back(), "/release");
    const std::string plain = server.redirect;
    world.art.pack.url = plain;
    EXPECT_TRUE(text().contains("There is no safe connection"));
    offer(server.file);
    world.art.certificates.clear();
    EXPECT_TRUE(text().contains("There is no safe connection"));
    world.art.pack.url = "https://127.0.0.1:1/file";
    EXPECT_TRUE(text().contains("There is no connection"));
    // The space is looked at before anything is fetched.
    offer(server.file);
    world.art.pack.bytes = uint64_t(1) << 60;
    const auto before = server.requests().size();
    EXPECT_TRUE(text().contains("There is not enough free space"));
    EXPECT_EQ(server.requests().size(), before);
}
TEST_F(ArtUi, NewPicturesWaitForTheEndOfTheGame) {
    old_pack();
    pid_t game = start_game();
    open(DisplayPage);
    EXPECT_FALSE(find("art_remove")->isEnabled());
    EXPECT_TRUE(shown().contains("cannot be removed now")) << shown().toStdString();
    ASSERT_TRUE(click("art_get"));
    ASSERT_TRUE(ended());
    EXPECT_TRUE(download().state().waiting);
    EXPECT_FALSE(find("art_get"));                  // nothing to do for the player
    EXPECT_TRUE(shown().contains("when the game has ended")) << shown().toStdString();
    EXPECT_EQ(slurp(art / "images/a.bc7"), "old");
    EXPECT_EQ(saved().art, Art::Original);
    end(game);
    ASSERT_TRUE(QTest::qWaitFor([&] { return installer::installed_pack(world.paths) == 5u && !download().working(); }));
    expect_installed();
    window.reset();

    // The launcher ends before the game.
    fs::remove_all(art);
    old_pack();
    Settings s = Settings::load(world.paths.config_file());
    s.art = Art::Original;
    s.save(world.paths.config_file());
    game = start_game();
    open(DisplayPage);
    ASSERT_TRUE(click("art_get"));
    ASSERT_TRUE(ended());
    window.reset();
    end(game);
    const auto requests = server.requests().size();
    installer::remove_stale_staging(world.paths);   // as at every start
    open();
    expect_installed();
    EXPECT_EQ(server.requests().size(), requests);
}
TEST_F(ArtUi, TheSwitchWaitsForTheGameOfThisLauncher) {
    server.pause_ms = 5;
    script(world.binary, "sleep 1.5\n");
    open();
    ASSERT_TRUE(click("art_get"));
    window->play();
    ASSERT_TRUE(QTest::qWaitFor([&] { return !window->isVisible(); }));
    ASSERT_TRUE(ended());
    EXPECT_EQ(installer::installed_pack(world.paths), 5u);          // this game has begun without pictures
    EXPECT_TRUE(window->game().running());
    EXPECT_EQ(window->context().settings.get().art, Art::Original);
    ASSERT_TRUE(QTest::qWaitFor([&] { return window->isVisible(); }));
    expect_installed();
}
TEST_F(ArtUi, OwnPicturesAndRemovingAreTheOnlyQuestions) {
    put(art / "index.json", R"({"schema": 1})");
    put(art / "mine.png", "painted");
    open();
    EXPECT_FALSE(find("art_get"));                  // no hint for somebody who has pictures
    window->open_page(DisplayPage);
    EXPECT_FALSE(find("art_remove"));
    ASSERT_TRUE(click("art_get"));
    answer(false);
    EXPECT_FALSE(download().working());
    EXPECT_TRUE(fs::exists(art / "mine.png"));
    EXPECT_TRUE(server.requests().empty());
    ASSERT_TRUE(click("art_get"));
    answer(true);
    ASSERT_TRUE(ended());
    expect_installed();
    EXPECT_FALSE(fs::exists(art / "mine.png"));

    ASSERT_TRUE(click("art_remove"));
    answer(false);
    EXPECT_TRUE(fs::exists(art));
    ASSERT_TRUE(click("art_remove"));
    answer(true);
    ASSERT_TRUE(ended());
    EXPECT_FALSE(fs::exists(art));
    EXPECT_TRUE(find("art_get"));
    EXPECT_FALSE(window->centralWidget()->findChild<QWidget*>("art")->isEnabled());
}
// And never goes to the next setting, where the wheel and the arrow keys would change it.
TEST_F(ArtUi, FocusStaysWithTheButtons) {
    open(DisplayPage);
    ASSERT_TRUE(click("art_get"));
    EXPECT_EQ(window->focusWidget(), find("art_cancel"));
    ASSERT_TRUE(ended());
    EXPECT_EQ(window->focusWidget(), find("art_remove"));
    ASSERT_TRUE(click("art_remove"));
    answer(true);
    ASSERT_TRUE(ended());
    EXPECT_EQ(window->focusWidget(), find("art_get"));
}
TEST_F(ArtUi, FileOnThisComputerIsOffered) {
    const fs::path downloads = world.temp.path / "Downloads", file = downloads / "pack-5.tar";
    world.art.folders = {world.temp.path / "nowhere", downloads};
    put(file, server.file.substr(0, 1000));         // a browser is still at it
    open(DisplayPage);
    EXPECT_TRUE(find("art_get")->text().startsWith("Download"));
    put(file, std::string(server.file.size(), 'x'));
    window->open_page(DisplayPage);
    EXPECT_EQ(find("art_get")->text(), "Install enhanced pictures (3 MB)");
    EXPECT_TRUE(shown().contains(qs(file)));
    ASSERT_TRUE(click("art_get"));
    ASSERT_TRUE(ended());
    EXPECT_TRUE(shown().contains("This file cannot be used")) << shown().toStdString();
    EXPECT_TRUE(find("art_get")->text().startsWith("Download")); // not the same again
    window.reset();

    put(file, server.file);
    put(part, "part of a download");
    open();
    ASSERT_TRUE(click("art_get"));
    ASSERT_TRUE(ended());
    expect_installed();
    EXPECT_TRUE(server.requests().empty());
    EXPECT_TRUE(fs::exists(file));                  // it is the player's
}
TEST_F(ArtUi, HintCanBeDismissedForGood) {
    open();
    ASSERT_TRUE(click("art_dismiss"));
    EXPECT_FALSE(find("art_get"));
    EXPECT_FALSE(saved().launcher_art_hint);
    open();
    EXPECT_FALSE(find("art_get"));
    EXPECT_TRUE(shown().contains("You can download them on the Display page")) << shown().toStdString();
    window->open_page(DisplayPage);
    EXPECT_TRUE(find("art_get"));
    EXPECT_FALSE(find("art_dismiss"));
}
TEST_F(ArtUi, SecondLauncherDoesNotTouchTheDownload) {
    put(part, server.file.substr(0, 1'000'000));
    open();
    {
        const installer::ArtWork other(world.paths);
        ASSERT_TRUE(click("art_get"));
        ASSERT_TRUE(ended());
    }
    EXPECT_TRUE(shown().contains("Another launcher is already working on this")) << shown().toStdString();
    EXPECT_EQ(fs::file_size(part), 1'000'000u);
    EXPECT_TRUE(server.requests().empty());
}
TEST_F(ArtUi, ClosingTheLauncherStopsAtOnceAndKeepsThePart) {
    server.pause_ms = 20;
    open();
    ASSERT_TRUE(click("art_get"));
    ASSERT_TRUE(QTest::qWaitFor([&] { return download().progress().done > 200'000; }));
    const auto begin = std::chrono::steady_clock::now();
    window.reset();
    EXPECT_LT(std::chrono::steady_clock::now() - begin, std::chrono::seconds(1));
    EXPECT_GT(fs::file_size(part), 200'000u);
}
