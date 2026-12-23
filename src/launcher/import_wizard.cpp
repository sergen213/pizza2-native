#include "launcher/import_wizard.h"
#include <QDragEnterEvent>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QLineEdit>
#include <QLocale>
#include <QMimeData>
#include <QProgressBar>
#include <QStandardPaths>
#include "launcher/theme.h"

namespace fs = std::filesystem;
namespace pc2::launcher {
namespace {
// The nearest existing parent decides which disk receives the files.
std::optional<uint64_t> free_space(fs::path dir) {
    std::error_code ec;
    while (!dir.empty() && !fs::exists(dir, ec) && dir != dir.parent_path()) dir = dir.parent_path();
    const auto info = fs::space(dir, ec);
    return ec ? std::nullopt : std::optional<uint64_t>(info.available);
}
QStringList dropped_paths(const QMimeData* mime) {
    QStringList out;
    for (const auto& url : mime->urls()) if (url.isLocalFile()) out << url.toLocalFile();
    return out;
}
} // namespace

QString error_headline(installer::Error error) {
    using enum installer::Error;
    switch (error) {
    case None: return {};
    case NotFound: return ImportWizard::tr("The file or folder was not found");
    case NotInno: return ImportWizard::tr("This is not a GOG offline installer");
    case NotPizza2: return ImportWizard::tr("This is not Pizza Connection 2");
    case MissingBin: return ImportWizard::tr("Part of the installer is missing");
    case NoSpace: return ImportWizard::tr("There is not enough free space");
    case ExtractFailed: return ImportWizard::tr("The game files could not be unpacked");
    case Cancelled: return ImportWizard::tr("Import cancelled");
    case InvalidData: return ImportWizard::tr("The game files are incomplete or damaged");
    case AlreadyImported: return ImportWizard::tr("This version is already imported");
    case Io: return ImportWizard::tr("The files could not be read or written");
    }
    return {};
}

ImportWizard::ImportWizard(Context& context, QWidget* parent) : QWidget(parent), context_(context), pages_(new QStackedWidget) {
    setObjectName("wizard");
    setAttribute(Qt::WA_StyledBackground);
    setAcceptDrops(true);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 8, 0, 0);
    layout->setSpacing(0);
    auto* strip = new QHBoxLayout;
    strip->setContentsMargins(8, 0, 8, 0);
    strip->setSpacing(8);
    strip->addStretch(1);
    const QStringList names{tr("Choose"), tr("Check"), tr("Import"), tr("Play")};
    for (int i = 0; i < names.size(); ++i) {
        if (i) { auto* dash = new QFrame; dash->setObjectName("line"); dash->setFixedWidth(16); strip->addWidget(dash); }
        auto* label = new QLabel(QString("%1  %2").arg(i + 1).arg(names[i]));
        label->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Preferred);
        steps_.push_back(label);
        strip->addWidget(label);
    }
    strip->addStretch(1);
    layout->addLayout(strip);
    layout->addWidget(pages_, 1);
    pages_->addWidget(build_source());
    pages_->addWidget(build_check());
    pages_->addWidget(build_working());
    pages_->addWidget(build_finished());
    poll_.setInterval(60);
    connect(&poll_, &QTimer::timeout, this, &ImportWizard::poll_progress);
    go(Source);
}
ImportWizard::~ImportWizard() { if (progress_) progress_->cancel = true; }

void ImportWizard::go(Step step) {
    pages_->setCurrentIndex(step);
    mark_step(step);
    emit step_changed(step);
}

void ImportWizard::mark_step(int step) {
    for (int i = 0; i < int(steps_.size()); ++i) {
        const auto& t = theme();
        steps_[size_t(i)]->setStyleSheet(QString("padding: 5px 12px; border-radius: 13px; font-weight: %1; color: %2; background: %3;")
            .arg(i == step ? 700 : 500).arg((i == step ? t.on_accent : i < step ? t.good : t.muted).name(), i == step ? t.accent.name() : "transparent"));
    }
}

QWidget* ImportWizard::build_source() {
    const bool returning = context_.state.installation.has_value();
    auto* page = new Page(returning ? tr("Import the game") : tr("Welcome! Let's bring in your game."),
                          tr("You need your own copy of Pizza Connection 2. The files are copied once and stay on this computer; your original is only read."));
    source_banner_ = new Banner;
    page->body->addWidget(source_banner_);
    if (!context_.state.missing.empty())
        source_banner_->show_message(Tone::Warn, tr("The game folder is no longer there"), tr("%1\nConnect the drive it is on and start again, or import the game below.").arg(qs(context_.state.missing)));

    drop_zone_ = new QFrame;
    drop_zone_->setObjectName("drop");
    auto* drop = new QVBoxLayout(drop_zone_);
    drop->setContentsMargins(20, 18, 20, 18);
    drop->setSpacing(8);
    auto* picture = new QLabel;
    picture->setPixmap(svg_pixmap(":/icon/pizza2-native.svg", {76, 76}, devicePixelRatioF()));
    drop->addWidget(picture, 0, Qt::AlignHCenter);
    auto* headline = text_label(tr("Drop the GOG installer here"), "section");
    headline->setAlignment(Qt::AlignCenter);
    drop->addWidget(headline);
    auto* hint = text_label(tr("The file is named like setup_pizza_connection_2_….exe. Extra .bin files next to it are found automatically."), "muted");
    hint->setAlignment(Qt::AlignCenter);
    drop->addWidget(hint);
    auto* browse = button(tr("Choose installer…"), "disc", true);
    browse->setObjectName("choose_setup");
    drop->addWidget(browse, 0, Qt::AlignHCenter);
    page->body->addWidget(drop_zone_);
    dragLeaveEvent(nullptr);

    auto* card = new Card(tr("Already have it on this computer?"));
    auto* search = button(tr("Search"));
    search->setObjectName("search");
    card->add_row(tr("Search this computer"), tr("Looks for Steam, GOG, Heroic, Lutris and Minigalaxy copies and for earlier imports."), search);
    auto* results = new QWidget;
    found_ = new QVBoxLayout(results);
    found_->setContentsMargins(0, 0, 0, 0);
    card->body->addWidget(results);
    auto* folder = button(tr("Choose folder…"));
    folder->setObjectName("choose_folder");
    card->add_row(tr("Use a game folder"), tr("An installed copy, extracted files or data imported earlier. The folder is used where it is and not changed."), folder);
    page->body->addWidget(card);

    auto* later = button(returning ? tr("Back to the launcher") : tr("Open the launcher without the game"));
    later->setObjectName("skip");
    page->body->addLayout(button_row({later}));
    source_buttons_ = {browse, search, folder};

    connect(browse, &QPushButton::clicked, this, [this] {
        const QString file = QFileDialog::getOpenFileName(this, tr("Choose the GOG installer"), QStandardPaths::writableLocation(QStandardPaths::DownloadLocation),
                                                          tr("GOG installer (setup_*.exe *.exe *.EXE);;All files (*)"));
        if (!file.isEmpty()) open_setup(file);
    });
    connect(folder, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Choose the folder that contains fastfood2.exe"), QDir::homePath());
        if (!dir.isEmpty()) open_folder(dir);
    });
    connect(search, &QPushButton::clicked, this, &ImportWizard::search_computer);
    connect(later, &QPushButton::clicked, this, &ImportWizard::closed);
    return page;
}

QWidget* ImportWizard::build_check() {
    auto* page = new Page(tr("Ready to import"));
    check_banner_ = new Banner;
    page->body->addWidget(check_banner_);
    auto* facts = new Card(tr("Installer"));
    check_facts_ = text_label({}, "facts");
    check_facts_->setObjectName("setup_facts");
    check_facts_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    facts->body->addWidget(check_facts_);
    page->body->addWidget(facts);

    auto* target = new Card(tr("Where to put the game"));
    auto* row = new QHBoxLayout;
    destination_ = new QLineEdit(qs(context_.services.paths.installs()));
    destination_->setObjectName("destination");
    destination_->setAccessibleName(tr("Destination folder"));
    auto* browse = button(tr("Change…"), "folder");
    row->addWidget(destination_, 1);
    row->addWidget(browse);
    target->body->addLayout(row);
    space_ = text_label({}, "status");
    space_->setObjectName("space");
    target->body->addWidget(space_);
    page->body->addWidget(target);

    import_ = button(tr("Import game"), nullptr, true);
    import_->setObjectName("import");
    auto* back = button(tr("Choose another file"));
    back->setObjectName("back");
    page->body->addLayout(button_row({import_, back}));
    connect(destination_, &QLineEdit::textChanged, this, &ImportWizard::refresh_space);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Destination folder"), destination_->text());
        if (!dir.isEmpty()) destination_->setText(dir);
    });
    connect(import_, &QPushButton::clicked, this, &ImportWizard::start_import);
    connect(back, &QPushButton::clicked, this, [this] { source_banner_->clear(); go(Source); });
    return page;
}

QWidget* ImportWizard::build_working() {
    auto* page = new Page({});
    auto* card = new Card;
    card->body->setSpacing(14);
    work_title_ = text_label({}, "big");
    bar_ = new QProgressBar;
    bar_->setRange(0, 1000);
    bar_->setTextVisible(false);
    bar_->setAccessibleName(tr("Import progress"));
    auto* row = new QHBoxLayout;
    work_file_ = new QLabel;
    work_file_->setObjectName("status");
    work_file_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    work_percent_ = new QLabel;
    row->addWidget(work_file_, 1);
    row->addWidget(work_percent_);
    card->body->addWidget(work_title_);
    card->body->addWidget(bar_);
    card->body->addLayout(row);
    cancel_ = button(tr("Cancel"));
    cancel_->setObjectName("cancel");
    card->body->addLayout(button_row({cancel_}));
    page->body->addWidget(card);
    connect(cancel_, &QPushButton::clicked, this, &ImportWizard::cancel);
    return page;
}

QWidget* ImportWizard::build_finished() {
    auto* page = new Page({});
    auto* card = new Card;
    card->body->setSpacing(12);
    result_icon_ = new QLabel;
    result_title_ = text_label({}, "big");
    result_title_->setObjectName("result_title");
    result_text_ = text_label({}, "muted");
    result_text_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    play_ = button(tr("Play"), "play", true);
    play_->setObjectName("play");
    open_launcher_ = button(tr("Open launcher"));
    retry_ = button(tr("Try again"), nullptr, true);
    retry_->setObjectName("retry");
    other_ = button(tr("Choose something else"));
    logs_ = button(tr("Open log folder"), "folder");
    card->body->addWidget(result_icon_);
    card->body->addWidget(result_title_);
    card->body->addWidget(result_text_);
    card->body->addLayout(button_row({play_, retry_, open_launcher_, other_, logs_}));
    page->body->addWidget(card);
    connect(play_, &QPushButton::clicked, this, &ImportWizard::play);
    connect(open_launcher_, &QPushButton::clicked, this, &ImportWizard::closed);
    connect(retry_, &QPushButton::clicked, this, [this] { from_setup_ ? open_setup(qs(info_.path)) : go(Source); });
    connect(other_, &QPushButton::clicked, this, [this] { source_banner_->clear(); go(Source); });
    connect(logs_, &QPushButton::clicked, this, [this] { launcher::open_folder(context_.services.paths.log_file().parent_path()); });
    return page;
}

void ImportWizard::open_setup(const QString& file) {
    if (context_.busy()) return;
    source_banner_->show_message(Tone::Info, tr("Checking the installer…"), file);
    for (auto* w : source_buttons_) w->setEnabled(false);
    run_async(context_, this, [inspect = context_.services.installer.inspect, path = fp(file)] { return inspect(path); }, [this](installer::InstallerInfo info) {
        for (auto* w : source_buttons_) w->setEnabled(true);
        show_info(info);
    });
}

void ImportWizard::show_info(const installer::InstallerInfo& info) {
    if (info.code != installer::Error::None && info.code != installer::Error::MissingBin) {
        source_banner_->show_message(Tone::Bad, error_headline(info.code), QString::fromStdString(info.error));
        go(Source);
        return;
    }
    source_banner_->clear();
    info_ = info;
    QStringList languages, facts;
    for (const auto& l : info.languages) { // "en-US" as GOG names it
        const QString code = QString::fromStdString(l);
        const auto language = QLocale(code).language();
        languages << (language == QLocale::C ? code : QLocale::languageToString(language));
    }
    facts << QString::fromStdString(info.title) << tr("File: %1 (%2)").arg(qs(info.path.filename()), human_size(info.file_size));
    if (!info.setup_version.empty()) facts << tr("Game version: %1").arg(QString::fromStdString(info.setup_version));
    if (!languages.isEmpty()) facts << tr("Languages: %1").arg(languages.join(", "));
    if (!info.bin_files.empty()) facts << tr("Data files found: %1").arg(info.bin_files.size());
    check_facts_->setText(facts.join('\n'));
    if (!info.missing_bin_files.empty()) {
        QStringList missing;
        for (const auto& b : info.missing_bin_files) missing << qs(b.filename());
        check_banner_->show_message(Tone::Bad, error_headline(installer::Error::MissingBin), tr("Put these files next to the installer, then choose it again:\n%1").arg(missing.join('\n')));
    } else check_banner_->show_message(Tone::Good, tr("This installer works"));
    refresh_space();
    go(Check);
    import_->setFocus();
}

fs::path ImportWizard::destination() const { return fp(destination_->text().trimmed()); }

void ImportWizard::refresh_space() {
    const auto available = free_space(destination());
    const bool absolute = destination().is_absolute(), enough = available && *available >= info_.required_bytes;
    if (!absolute) space_->setText(tr("Enter a full path that starts with /."));
    else if (!available) space_->setText(tr("The free space of this folder cannot be read."));
    else space_->setText(tr("Needed: %1. Free: %2.").arg(human_size(info_.required_bytes), human_size(*available)) + (enough ? QString() : " " + tr("Choose a folder on a drive with more space.")));
    space_->setStyleSheet(absolute && enough ? QString() : QString("color: %1; font-weight: 600;").arg(theme().bad.name()));
    import_->setEnabled(absolute && enough && info_.code == installer::Error::None);
}

void ImportWizard::start_import() {
    if (context_.busy()) return;
    progress_ = std::make_shared<SharedProgress>();
    cancel_->setEnabled(true);
    cancel_->setText(tr("Cancel"));
    poll_progress();
    go(Working);
    cancel_->setFocus();
    poll_.start();
    from_setup_ = true;
    const fs::path root = destination() == context_.services.paths.installs() ? fs::path() : destination();
    run_async(context_, this, [services = context_.services, setup = info_.path, root, progress = progress_] {
        return services.installer.import_gog(services.paths, setup, root, [&](const installer::Progress& p) { progress->set(p); }, progress->cancel);
    }, [this](const installer::Result& result) {
        poll_.stop();
        progress_.reset();
        if (result.error == installer::Error::Cancelled) {
            check_banner_->show_message(Tone::Info, error_headline(result.error), tr("The game was not installed."));
            refresh_space();
            go(Check);
            return;
        }
        show_result(result);
    });
}

void ImportWizard::cancel() {
    if (!progress_) return;
    progress_->cancel = true;
    cancel_->setEnabled(false);
    cancel_->setText(tr("Cancelling…"));
}

void ImportWizard::poll_progress() {
    if (!progress_) return;
    const auto p = progress_->get();
    static const char* const kStages[] = {QT_TR_NOOP("Checking the installer"), QT_TR_NOOP("Checking free space"), QT_TR_NOOP("Unpacking the game"),
                                          QT_TR_NOOP("Verifying every file"), QT_TR_NOOP("Finishing"), QT_TR_NOOP("Done")};
    work_title_->setText(tr(kStages[int(p.stage)]));
    bar_->setValue(int(p.fraction * 1000));
    work_percent_->setText(tr("%1%", "percent").arg(int(p.fraction * 100)));
    work_file_->setText(work_file_->fontMetrics().elidedText(QString::fromStdString(p.current_file), Qt::ElideMiddle, std::max(60, work_file_->width())));
}

void ImportWizard::open_folder(const QString& dir) {
    if (context_.busy()) return;
    source_banner_->show_message(Tone::Info, tr("Checking the folder…"), dir);
    for (auto* w : source_buttons_) w->setEnabled(false);
    from_setup_ = false;
    run_async(context_, this, [services = context_.services, path = fp(dir)] { return services.installer.register_directory(services.paths, path); }, [this](const installer::Result& result) {
        for (auto* w : source_buttons_) w->setEnabled(true);
        if (result) { source_banner_->clear(); show_result(result); }
        else source_banner_->show_message(Tone::Bad, error_headline(result.error), QString::fromStdString(result.message));
    });
}

void ImportWizard::open_paths(const QStringList& paths) {
    for (const auto& path : paths)
        if (path.endsWith(".exe", Qt::CaseInsensitive)) return open_setup(path);
    for (const auto& path : paths)
        if (QFileInfo(path).isDir()) return open_folder(path);
    source_banner_->show_message(Tone::Bad, tr("That file is not an installer"), tr("Drop the setup_….exe file or a folder with the installed game."));
}

void ImportWizard::search_computer() {
    if (context_.busy()) return;
    while (auto* item = found_->takeAt(0)) { delete item->widget(); delete item; }
    found_->addWidget(text_label(tr("Searching…"), "muted"));
    for (auto* w : source_buttons_) w->setEnabled(false);
    run_async(context_, this, [services = context_.services] {
        auto all = services.installer.list_installations(services.paths);
        for (auto& e : services.installer.detect_external())
            if (std::ranges::none_of(all, [&](const auto& known) { return known.game_dir == e.game_dir; })) all.push_back(std::move(e));
        return all;
    }, [this](const std::vector<installer::Installation>& all) {
        for (auto* w : source_buttons_) w->setEnabled(true);
        while (auto* item = found_->takeAt(0)) { delete item->widget(); delete item; }
        if (all.empty()) found_->addWidget(text_label(tr("No copy of the game was found."), "muted"));
        for (const auto& i : all) {
            const QString name = QString::fromStdString(i.version.label.empty() ? i.version.source : i.version.label);
            auto* use = button(tr("Use %1 in %2").arg(name, qs(i.game_dir)));
            use->setObjectName("found");
            found_->addWidget(use);
            connect(use, &QPushButton::clicked, this, [this, dir = qs(i.game_dir)] { open_folder(dir); });
        }
    });
}

void ImportWizard::show_result(const installer::Result& result) {
    const bool usable = (result || result.error == installer::Error::AlreadyImported) && result.installation;
    if (usable) context_.use_installation(*result.installation);
    const bool ok = usable && context_.ready();
    const Tone tone = ok ? Tone::Good : Tone::Bad;
    result_icon_->setPixmap(icon(ok ? "check" : "warning", tone_color(tone)).pixmap(QSize(52, 52), devicePixelRatioF()));
    if (ok) {
        result_title_->setText(result ? tr("Your game is ready") : error_headline(result.error));
        result_text_->setText(QString::fromStdString(result.installation->version.label) + "\n" + qs(result.installation->game_dir));
    } else if (usable) {
        const bool damaged = context_.state.condition() == Condition::Damaged;
        result_title_->setText(damaged ? error_headline(installer::Error::InvalidData) : tr("This version of the game is not supported"));
        result_text_->setText(qs(result.installation->game_dir) + (damaged && result.installation->managed ? "\n" + tr("Open the launcher and choose Repair to restore the files.") : QString()));
    } else {
        result_title_->setText(error_headline(result.error));
        result_text_->setText(QString::fromStdString(result.message));
    }
    play_->setVisible(ok);
    open_launcher_->setVisible(usable);
    retry_->setVisible(!usable);
    other_->setVisible(!ok);
    logs_->setVisible(!ok);
    go(Finished);
    if (!ok) mark_step(Working); // the import step is where it stopped
    (ok ? play_ : usable ? open_launcher_ : retry_)->setFocus();
}

void ImportWizard::dragEnterEvent(QDragEnterEvent* e) {
    if (step() > Check || context_.busy() || dropped_paths(e->mimeData()).isEmpty()) return;
    e->acceptProposedAction();
    drop_zone_->setStyleSheet(QString("QFrame#drop { background: %1; border: 3px solid %2; border-radius: 12px; }").arg(theme().raised.name(), theme().accent.name()));
}
void ImportWizard::dragLeaveEvent(QDragLeaveEvent*) {
    drop_zone_->setStyleSheet(QString("QFrame#drop { background: %1; border: 3px dashed %2; border-radius: 12px; }").arg(theme().surface.name(), theme().control.name()));
}
void ImportWizard::dropEvent(QDropEvent* e) {
    dragLeaveEvent(nullptr);
    e->acceptProposedAction();
    open_paths(dropped_paths(e->mimeData()));
}
} // namespace pc2::launcher
