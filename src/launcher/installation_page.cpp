#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QGridLayout>
#include <QProgressBar>
#include <QStandardPaths>
#include "launcher/import_wizard.h"
#include "launcher/pages.h"

namespace pc2::launcher {
namespace {
class InstallationView : public Page {
    Q_DECLARE_TR_FUNCTIONS(InstallationPage)
public:
    explicit InstallationView(Context& context) : Page(tr("Installation")), context_(context) {
        banner_ = new Banner;
        body->addWidget(banner_);
        auto* current = new Card(tr("Game files"));
        facts_ = text_label({}, "facts");
        facts_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        current->body->addWidget(facts_);
        bar_ = new QProgressBar;
        bar_->setTextVisible(false);
        bar_->hide();
        job_text_ = new QLabel;
        job_text_->setObjectName("status");
        job_text_->hide();
        current->body->addWidget(bar_);
        current->body->addWidget(job_text_);
        verify_ = button(tr("Verify files"), "check");
        verify_->setObjectName("verify");
        repair_ = button(tr("Repair…"));
        repair_->setObjectName("repair");
        open_ = button(tr("Open game folder"), "folder");
        cancel_ = button(tr("Cancel"));
        cancel_->hide();
        current->body->addLayout(button_row({verify_, repair_, open_, cancel_}));
        body->addWidget(current);

        auto* add = new Card(tr("Add or change"));
        import_ = button(tr("Import…"), "disc");
        import_->setObjectName("import_another");
        add->add_row(tr("Import a GOG installer"), tr("Adds the game from a setup program. Existing imports are never overwritten."), import_);
        folder_ = button(tr("Choose folder…"));
        add->add_row(tr("Use another game folder"), tr("Switch to an installed or extracted copy. It is used where it is."), folder_);
        search_ = button(tr("Search"));
        add->add_row(tr("Search this computer"), tr("Looks in Steam, GOG, Heroic, Lutris and Minigalaxy folders."), search_);
        body->addWidget(add);

        list_card_ = new Card(tr("Other copies"));
        list_ = new QVBoxLayout;
        list_card_->body->addLayout(list_);
        body->addWidget(list_card_);

        connect(verify_, &QPushButton::clicked, this, [this] { verify(); });
        connect(repair_, &QPushButton::clicked, this, [this] {
            const QString file = QFileDialog::getOpenFileName(this, tr("Choose the GOG installer to repair from"), QStandardPaths::writableLocation(QStandardPaths::DownloadLocation), tr("GOG installer (setup_*.exe *.exe *.EXE)"));
            if (!file.isEmpty()) repair(fp(file));
        });
        connect(open_, &QPushButton::clicked, this, [this] { if (context_.state.installation) open_folder(context_.state.installation->game_dir); });
        connect(cancel_, &QPushButton::clicked, this, [this] { if (progress_) { progress_->cancel = true; cancel_->setEnabled(false); } });
        connect(import_, &QPushButton::clicked, this, [this] { emit context_.wizard_requested({}); });
        connect(folder_, &QPushButton::clicked, this, [this] {
            const QString dir = QFileDialog::getExistingDirectory(this, tr("Choose the folder that contains fastfood2.exe"), QDir::homePath());
            if (!dir.isEmpty()) use(fp(dir));
        });
        connect(search_, &QPushButton::clicked, this, [this] {
            run_async(context_, this, context_.services.installer.detect_external, [this](std::vector<installer::Installation> found) {
                detected_ = std::move(found);
                if (detected_.empty()) banner_->show_message(Tone::Info, tr("No other copy of the game was found."));
                refresh();
            });
        });
        poll_.setInterval(60);
        connect(&poll_, &QTimer::timeout, this, [this] {
            const auto p = progress_->get();
            bar_->setValue(int(p.fraction * 1000));
            job_text_->setText(job_text_->fontMetrics().elidedText(QString::fromStdString(p.current_file), Qt::ElideMiddle, std::max(60, bar_->width())));
        });
        connect(&context_, &Context::installation_changed, this, [this] { refresh(); });
        connect(&context_, &Context::busy_changed, this, [this] { refresh_buttons(); });
        refresh();
        if (context_.state.route == Route::Repair || context_.state.condition() == Condition::Playable) show_validation(context_.state.validation);
        else if (context_.state.switched && (!context_.state.missing.empty() || !context_.state.installation->managed))
            banner_->show_message(Tone::Info, tr("Using the copy found on this computer"), context_.state.missing.empty() ? qs(context_.state.installation->game_dir) : tr("%1\nThe earlier folder is no longer there: %2").arg(qs(context_.state.installation->game_dir), qs(context_.state.missing)));
    }
    ~InstallationView() override { if (progress_) progress_->cancel = true; }

private:
    void refresh() {
        const auto& s = context_.state;
        if (s.installation) {
            const auto& i = *s.installation;
            const auto& v = s.validation.version;
            QStringList lines;
            lines << QString::fromStdString(v.label.empty() ? i.version.label : v.label) + " – " + (s.condition() == Condition::Damaged ? tr("damaged") : v.supported ? tr("supported") : tr("not supported"));
            lines << tr("Folder: %1").arg(qs(i.game_dir));
            lines << (i.managed ? tr("Imported by this program: %1").arg(QLocale().toString(QDateTime::fromString(QString::fromStdString(i.imported_at), Qt::ISODate).toLocalTime(), QLocale::ShortFormat)) : tr("Used in place, not managed by this program"));
            facts_->setText(lines.join('\n'));
        } else facts_->setText(tr("No game files yet. Import them to play."));
        while (auto* item = list_->takeAt(0)) { delete item->widget(); delete item; }
        auto all = context_.services.installer.list_installations(context_.services.paths);
        for (const auto& d : detected_)
            if (std::ranges::none_of(all, [&](const auto& k) { return k.game_dir == d.game_dir; })) all.push_back(d);
        int shown = 0;
        for (auto& i : all) {
            if (s.installation && i.game_dir == s.installation->game_dir) continue;
            auto* row = new Card;
            auto* pick = button(tr("Use"));
            pick->setObjectName("use_installation");
            row->add_row(QString::fromStdString(i.version.label), qs(i.game_dir), pick);
            // A known import may be missing the very files that registration requires. Selecting it rebuilds this list.
            if (i.managed) connect(pick, &QPushButton::clicked, this, [this, known = std::move(i)] { select_installation(known); }, Qt::QueuedConnection);
            else connect(pick, &QPushButton::clicked, this, [this, dir = i.game_dir] { use(dir); });
            list_->addWidget(row);
            ++shown;
        }
        list_card_->setVisible(shown > 0);
        refresh_buttons();
    }

    void refresh_buttons() {
        const bool idle = !context_.busy(), have = context_.state.installation.has_value();
        verify_->setEnabled(idle && have);
        repair_->setEnabled(idle && have && context_.state.installation->managed);
        repair_->setToolTip(have && !context_.state.installation->managed ? tr("Only imported copies can be repaired here.") : QString());
        open_->setEnabled(have);
        for (auto* b : {import_, folder_, search_}) b->setEnabled(idle);
        list_card_->setEnabled(idle);
    }

    void use(const std::filesystem::path& dir) {
        run_async(context_, this, [services = context_.services, dir] { return services.installer.register_directory(services.paths, dir); }, [this](const installer::Result& r) {
            if (!r.installation) return banner_->show_message(Tone::Bad, error_headline(r.error), QString::fromStdString(r.message));
            select_installation(*r.installation);
        });
    }

    void select_installation(const installer::Installation& installation) {
        context_.use_installation(installation);
        if (context_.state.condition() == Condition::Good) banner_->show_message(Tone::Good, tr("The launcher now uses this copy"), qs(installation.game_dir));
        else show_validation(context_.state.validation);
    }

    void show_validation(const installer::Validation& v) {
        const Condition condition = condition_of(*context_.state.installation, v);
        if (condition == Condition::Unsupported) return banner_->show_message(Tone::Bad, tr("This version of the game is not supported"), tr("Supported is the GOG version 1.004. Import its offline installer to play."));
        if (v.ok) return banner_->show_message(Tone::Good, tr("All files are in order"), tr("%n files checked.", nullptr, int(v.checked_files)));
        QStringList lines;
        for (const auto& issue : v.issues) {
            if (lines.size() == 8) { lines << tr("and %n more", nullptr, int(v.issues.size()) - 8); break; }
            using enum installer::ValidationIssue::Kind;
            const QString what = issue.kind == Missing ? tr("missing") : issue.kind == WrongSize ? tr("wrong size") : issue.kind == Damaged ? tr("damaged") : tr("unreadable");
            lines << QString("%1: %2").arg(QString::fromStdString(issue.file), what);
        }
        const bool playable = condition == Condition::Playable;
        banner_->show_message(playable ? Tone::Warn : Tone::Bad, tr("%n files have a problem", nullptr, int(v.issues.size())), lines.join('\n') + "\n" +
                              (playable ? tr("The game starts without them, but something may be missing in it. Import the GOG installer to get a complete copy.")
                               : context_.state.installation->managed ? tr("Choose Repair to restore them from the installer. Saved games are not touched.") : tr("Import the GOG installer to get a complete copy.")));
    }

    void busy_look(bool on, bool exact) {
        bar_->setRange(0, on && !exact ? 0 : 1000);
        bar_->setVisible(on);
        job_text_->setVisible(on);
        cancel_->setVisible(on && exact);
        cancel_->setEnabled(true);
    }

    void verify() {
        busy_look(true, false);
        job_text_->setText(tr("Reading every file…"));
        const auto dir = context_.state.installation->game_dir;
        run_async(context_, this, [validate = context_.services.installer.validate, paths = context_.services.paths, dir] { return validate(paths, dir, true); }, [this](const installer::Validation& v) {
            busy_look(false, false);
            context_.set_validation(v);
            show_validation(v);
        });
    }

    void repair(const std::filesystem::path& setup) {
        progress_ = std::make_shared<SharedProgress>();
        busy_look(true, true);
        poll_.start();
        run_async(context_, this, [services = context_.services, i = *context_.state.installation, setup, progress = progress_] {
            return services.installer.repair(services.paths, i, setup, [&](const installer::Progress& p) { progress->set(p); }, progress->cancel);
        }, [this](const installer::Result& r) {
            poll_.stop();
            progress_.reset();
            busy_look(false, false);
            if (!r) return banner_->show_message(r.error == installer::Error::Cancelled ? Tone::Info : Tone::Bad, r.error == installer::Error::Cancelled ? tr("Repair cancelled") : error_headline(r.error), QString::fromStdString(r.message));
            verify(); // report what is on the disk now, not what the repair intended
        });
    }

    Context& context_;
    Banner* banner_;
    QLabel *facts_, *job_text_;
    QProgressBar* bar_;
    QPushButton *verify_, *repair_, *open_, *cancel_, *import_, *folder_, *search_;
    Card* list_card_;
    QVBoxLayout* list_;
    QTimer poll_;
    std::shared_ptr<SharedProgress> progress_;
    std::vector<installer::Installation> detected_;
};
} // namespace

QWidget* make_installation_page(Context& context) { return new InstallationView(context); }
} // namespace pc2::launcher
