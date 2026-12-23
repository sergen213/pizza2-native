#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QHeaderView>
#include <QListWidget>
#include <QTableWidget>
#include "launcher/pages.h"
#include "launcher/saves.h"
#include "launcher/theme.h"

namespace fs = std::filesystem;
namespace pc2::launcher {
namespace {
// "20261223-154210-before-restore" as a local date and a note.
QString backup_name(const fs::path& path) {
    const QString name = qs(path.filename());
    const auto time = QDateTime::fromString(name.left(15), "yyyyMMdd-HHmmss");
    if (!time.isValid()) return name;
    const QString date = QLocale().toString(time, QLocale::ShortFormat);
    return name.contains("-before-restore") ? QCoreApplication::translate("SavesPage", "%1 (made before a restore)").arg(date) : date;
}

class SavesView : public Page {
    Q_DECLARE_TR_FUNCTIONS(SavesPage)
public:
    explicit SavesView(Context& context) : Page(tr("Saves")), context_(context) {
        banner_ = new Banner;
        body->addWidget(banner_);
        auto* import = button(tr("Import saves…"), "disc");
        import->setObjectName("import_saves");
        auto* open = button(tr("Open save folder"), "folder");
        auto* card = new Card(tr("Your saves"));
        table_ = new QTableWidget(0, 4);
        table_->setObjectName("saves");
        table_->setAccessibleName(tr("Your saves"));
        table_->setHorizontalHeaderLabels({tr("Name"), tr("Player"), tr("Saved"), tr("Type")});
        table_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
        table_->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        table_->horizontalHeader()->setHighlightSections(false);
        table_->verticalHeader()->hide();
        table_->setShowGrid(false);
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table_->setSelectionBehavior(QAbstractItemView::SelectRows);
        table_->setTabKeyNavigation(false);
        empty_ = text_label(tr("No saved games yet. Play the game, or import saves from an earlier installation."), "muted");
        empty_->setObjectName("no_saves");
        card->body->addWidget(table_);
        card->body->addWidget(empty_);
        card->body->addLayout(button_row({import, open}));
        card->body->addWidget(text_label(tr("Import copies saved games, recipes and menus from a game folder or its “save” folder. The originals are not changed and nothing here is overwritten."), "muted"));
        body->addWidget(card);

        auto* backups = new Card(tr("Backups"));
        backup_list_ = new QListWidget;
        backup_list_->setObjectName("backups");
        backup_list_->setAccessibleName(tr("Backups"));
        no_backups_ = text_label(tr("No backups yet."), "muted");
        backups->body->addWidget(backup_list_);
        backups->body->addWidget(no_backups_);
        backup_ = button(tr("Back up now"));
        backup_->setObjectName("backup");
        restore_ = button(tr("Restore selected…"));
        restore_->setObjectName("restore");
        auto* open_backups = button(tr("Open backup folder"), "folder");
        backups->body->addLayout(button_row({backup_, restore_, open_backups}));
        body->addWidget(backups);

        auto* place = new Card(tr("Save folder"));
        folder_ = text_label({}, "facts");
        folder_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        place->body->addWidget(folder_);
        auto* change = button(tr("Change…"));
        standard_ = button(tr("Use the standard folder"));
        place->body->addLayout(button_row({change, standard_}));
        body->addWidget(place);

        connect(import, &QPushButton::clicked, this, [this] {
            const QString dir = QFileDialog::getExistingDirectory(this, tr("Choose the game folder or its save folder"), QDir::homePath());
            if (!dir.isEmpty()) import_from(fp(dir));
        });
        connect(open, &QPushButton::clicked, this, [this] { open_folder(context_.save_folder()); });
        connect(open_backups, &QPushButton::clicked, this, [this] { open_folder(context_.backup_dir()); });
        connect(backup_list_, &QListWidget::currentRowChanged, this, [this](int row) { restore_->setEnabled(row >= 0); });
        connect(backup_, &QPushButton::clicked, this, [this] {
            run([save = context_.save_folder(), root = context_.backup_dir()] { return backup_saves(save, root); },
                [this](const SaveResult& r) { banner_->show_message(Tone::Good, tr("Backup made"), qs(r.path)); });
        });
        connect(restore_, &QPushButton::clicked, this, [this] {
            const int row = backup_list_->currentRow();
            if (row < 0) return;
            const fs::path chosen = backups_[size_t(row)];
            ask(this, tr("Restore this backup?"), tr("Your saves go back to %1. The current saves are backed up first.").arg(backup_name(chosen)), tr("Restore"), [this, chosen] {
                run([chosen, save = context_.save_folder(), root = context_.backup_dir()] { return restore_saves(chosen, save, root); },
                    [this](const SaveResult& r) { banner_->show_message(Tone::Good, tr("Backup restored"), r.path.empty() ? QString() : tr("The saves from before are kept in %1").arg(qs(r.path))); });
            });
        });
        connect(change, &QPushButton::clicked, this, [this] {
            const QString dir = QFileDialog::getExistingDirectory(this, tr("Choose the save folder"), qs(context_.save_dir()));
            if (!dir.isEmpty() && !context_.set_save_dir(fp(dir)))
                banner_->show_message(Tone::Bad, tr("The save folder cannot be in the original game folder"), tr("That folder is never changed. To use the saves in it, choose Import saves."));
        });
        connect(standard_, &QPushButton::clicked, this, [this] { context_.settings.change([](Settings& s) { s.save_dir.clear(); }); });
        connect(&context_, &Context::installation_changed, this, [this] { refresh(); });
        connect(&context_.settings, &SettingsStore::changed, this, [this] { if (context_.save_dir() != shown_dir_) refresh(); });
        refresh();
    }

protected:
    void showEvent(QShowEvent* e) override { refresh(); Page::showEvent(e); }

private:
    template <class Work, class Done> void run(Work work, Done done) {
        if (context_.busy()) return;
        run_async(context_, this, std::move(work), [this, done](const SaveResult& r) {
            refresh();
            if (r) return done(r);
            QString headline;
            switch (r.error) {
            case SaveError::None: break;
            case SaveError::NothingFound: headline = tr("No saves were found in that folder"); break;
            case SaveError::SameFolder: headline = tr("That is the folder this launcher already uses"); break;
            case SaveError::Empty: headline = tr("There are no saves to back up"); break;
            case SaveError::NotABackup: headline = tr("That folder is not a backup"); break;
            case SaveError::Io: headline = tr("The files could not be read or written"); break;
            }
            banner_->show_message(r.error == SaveError::Empty || r.error == SaveError::SameFolder ? Tone::Info : Tone::Bad, headline, QString::fromStdString(r.detail));
        });
    }

    void import_from(const fs::path& source) {
        run([source, save = context_.save_folder(), in_game = context_.game_save_folder()] { return import_saves(source, save, in_game); }, [this](const SaveResult& r) {
            QStringList lines;
            if (r.duplicates) lines << tr("%n were already here", nullptr, r.duplicates);
            if (!r.rejected.empty()) {
                lines << tr("%n were skipped because the game cannot load them:", nullptr, int(r.rejected.size()));
                for (size_t i = 0; i < std::min<size_t>(5, r.rejected.size()); ++i) lines << qs(r.rejected[i].filename());
            }
            banner_->show_message(!r.rejected.empty() ? Tone::Warn : r.imported.empty() ? Tone::Info : Tone::Good, tr("%n files imported", nullptr, int(r.imported.size())), lines.join('\n'));
        });
    }

    void refresh() {
        shown_dir_ = context_.save_dir();
        const auto saves = list_saves(context_.save_folder(), context_.game_save_folder());
        table_->setRowCount(int(saves.size()));
        for (int row = 0; row < int(saves.size()); ++row) {
            const auto& s = saves[size_t(row)];
            QString name = qs(s.path.stem()), player, when;
            if (s.header) {
                if (!s.header->title.empty()) name = QString::fromStdString(s.header->title).trimmed();
                player = QString::fromStdString(s.header->player);
                const auto& t = s.header->saved;
                when = QLocale().toString(QDateTime(QDate(t[0], t[1], t[2]), QTime(t[3], t[4], t[5])), QLocale::ShortFormat);
            }
            QString type;
            switch (s.kind) {
            case SaveKind::Game: type = tr("Game"); break;
            case SaveKind::Autosave: type = tr("Autosave"); break;
            case SaveKind::Recipe: type = tr("Recipe"); break;
            case SaveKind::Menu: type = tr("Menu"); break;
            }
            if (!s.usable()) type += tr(" (damaged)");
            else if (s.in_game_folder) type += tr(" (in the game folder)");
            const QString columns[] = {name, player, when, type};
            for (int c = 0; c < 4; ++c) {
                auto* item = new QTableWidgetItem(columns[c]);
                item->setToolTip(QString("%1, %2").arg(qs(s.path.filename()), human_size(s.size)));
                if (!s.usable()) item->setForeground(theme().bad);
                table_->setItem(row, c, item);
            }
        }
        table_->resizeRowsToContents();
        // As high as the content, up to about eight rows; longer lists scroll.
        int height = table_->horizontalHeader()->sizeHint().height() + 6;
        for (int row = 0; row < std::min(8, table_->rowCount()); ++row) height += table_->rowHeight(row);
        table_->setFixedHeight(height);
        table_->setVisible(!saves.empty());
        empty_->setVisible(saves.empty());
        backups_ = list_backups(context_.backup_dir());
        backup_list_->clear();
        for (const auto& b : backups_) backup_list_->addItem(backup_name(b));
        backup_list_->setFixedHeight(std::max(1, int(std::min<size_t>(5, backups_.size()))) * std::max(20, backup_list_->sizeHintForRow(0)) + 8);
        backup_list_->setVisible(!backups_.empty());
        no_backups_->setVisible(backups_.empty());
        restore_->setEnabled(backup_list_->currentRow() >= 0);
        backup_->setEnabled(std::ranges::any_of(saves, [](const SaveFile& f) { return !f.in_game_folder; }));
        folder_->setText(qs(shown_dir_));
        standard_->setEnabled(!context_.settings.get().save_dir.empty());
    }

    Context& context_;
    Banner* banner_;
    QTableWidget* table_;
    QLabel *empty_, *no_backups_, *folder_;
    QListWidget* backup_list_;
    QPushButton *backup_, *restore_, *standard_;
    fs::path shown_dir_;
    std::vector<fs::path> backups_;
};
} // namespace

QWidget* make_saves_page(Context& context) { return new SavesView(context); }
} // namespace pc2::launcher
