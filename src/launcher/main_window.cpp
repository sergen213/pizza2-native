#include "launcher/main_window.h"
#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QCloseEvent>
#include <QLibraryInfo>
#include <QMenu>
#include <QScreen>
#include <QShortcut>
#include <QStyleHints>
#include <QToolButton>
#include <QTranslator>
#include "launcher/import_wizard.h"
#include "launcher/theme.h"

namespace pc2::launcher {
QString apply_language(const std::string& choice) {
    static QTranslator ours, qt;
    QString language = QString::fromStdString(choice);
    if (language.isEmpty()) {
        language = "en";
        for (const auto& wanted : QLocale::system().uiLanguages())
            if (const QString code = wanted.section('-', 0, 0).section('_', 0, 0); code == "en" || code == "de" || code == "tr") { language = code; break; }
    }
    QLocale::setDefault(choice.empty() ? QLocale::system() : QLocale(language));
    QCoreApplication::removeTranslator(&ours);
    QCoreApplication::removeTranslator(&qt);
    if (ours.load(":/i18n/pizza2-launcher_" + language + ".qm")) QCoreApplication::installTranslator(&ours);
    if (qt.load("qtbase_" + language, QLibraryInfo::path(QLibraryInfo::TranslationsPath))) QCoreApplication::installTranslator(&qt);
    return language;
}

PageInfo page_info(PageId id) {
    switch (id) {
    case PlayPage: return {MainWindow::tr("Play"), "play"};
    case InstallationPage: return {MainWindow::tr("Installation"), "installation"};
    case DisplayPage: return {MainWindow::tr("Display"), "display"};
    case AudioPage: return {MainWindow::tr("Audio"), "audio"};
    case InputPage: return {MainWindow::tr("Input"), "input"};
    case GameplayPage: return {MainWindow::tr("Gameplay"), "gameplay"};
    case OpponentsPage: return {MainWindow::tr("Opponents"), "opponents"};
    case SavesPage: return {MainWindow::tr("Saves"), "saves"};
    case DiagnosticsPage: return {MainWindow::tr("Diagnostics"), "diagnostics"};
    case PageCount: break;
    }
    return {};
}

QWidget* make_page(PageId id, Context& context) {
    static constexpr QWidget* (*kMakers[])(Context&) = {make_play_page, make_installation_page, make_display_page, make_audio_page, make_input_page, make_gameplay_page, make_opponents_page, make_saves_page, make_diagnostics_page};
    return kMakers[id](context);
}

MainWindow::MainWindow(Services services) : context_(std::move(services)), game_(context_.services.paths, context_.services.game_binary, context_.game_arguments({"--skip-launcher"})) {
    setWindowTitle("Pizza Connection 2");
    setWindowIcon(QIcon(svg_pixmap(":/icon/pizza2-native.svg", {128, 128}, 1)));
    setMinimumSize(600, 380);
    const QSize available = screen() ? screen()->availableSize() : QSize(1280, 800);
    resize(QSize(1180, 780).boundedTo(available));

    connect(&context_, &Context::play_requested, this, &MainWindow::play);
    connect(&context_, &Context::wizard_requested, this, [this](const QString& file) { open_wizard(file); });
    connect(&context_, &Context::page_requested, this, [this](int page) { open_page(PageId(page)); });
    // Not from inside the menu that changed the setting: rebuild() deletes it.
    connect(&context_.settings, &SettingsStore::changed, this, [this] {
        const auto& s = context_.settings.get();
        if (s.launcher_language != language_ || s.launcher_theme != theme_) QMetaObject::invokeMethod(this, &MainWindow::rebuild, Qt::QueuedConnection);
    }, Qt::DirectConnection);
    connect(&context_.settings, &SettingsStore::save_failed, this, [this](const QString& path) { if (banner_) banner_->show_message(Tone::Bad, tr("The settings could not be saved"), path); });
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this] {
        if (context_.settings.get().launcher_theme.empty() && !context_.busy()) rebuild();
    });
    connect(&context_, &Context::busy_changed, this, [this](bool busy) { if (!busy && closing_) close(); });

    connect(&game_, &GameRunner::started, this, [this] { context_.art.set_game_running(true); hide(); });
    const auto ended = [this] {
        context_.settings.reload();
        context_.art.set_game_running(false);
    };
    const auto back = [this, ended] {
        ended();
        show();
        raise();
        activateWindow();
    };
    connect(&game_, &GameRunner::stopped, this, [this, ended, back] {
        if (!quit_after_game_) return back();
        ended();
        QCoreApplication::quit();
    });
    connect(&game_, &GameRunner::failed, this, [this, back](const QString& headline, const QString& detail) {
        quit_after_game_ = false;
        back();
        show_problem(this, headline, detail, context_.services.paths.log_file().parent_path());
    });

    for (int i = 0; i < PageCount; ++i)
        connect(new QShortcut(QKeySequence(Qt::CTRL | Qt::Key(Qt::Key_1 + i)), this), &QShortcut::activated, this, [this, i] { if (!wizard_) open_page(PageId(i)); });

    apply_look();
    if (context_.state.route == Route::Repair) page_ = InstallationPage;
    if (context_.state.route == Route::Import) open_wizard();
    else leave_wizard();
}

void MainWindow::apply_look() {
    language_ = context_.settings.get().launcher_language;
    theme_ = context_.settings.get().launcher_theme;
    apply_language(language_);
    apply_theme(theme_);
}

void MainWindow::rebuild() {
    apply_look();
    if (wizard_) open_wizard();
    else leave_wizard();
}

void MainWindow::open_wizard(const QString& setup_file) {
    sidebar_ = nullptr;
    banner_ = nullptr;
    nav_.clear();
    auto* root = new QWidget;
    auto* layout = new QVBoxLayout(root);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(new Awning);
    wizard_ = new ImportWizard(context_);
    layout->addWidget(wizard_, 1);
    auto* foot = new QHBoxLayout;
    foot->setContentsMargins(16, 0, 16, 10);
    foot->addWidget(preferences_button());
    foot->addStretch(1);
    layout->addLayout(foot);
    connect(wizard_, &ImportWizard::closed, this, [this] { page_ = context_.state.route == Route::Repair ? InstallationPage : PlayPage; leave_wizard(); });
    connect(wizard_, &ImportWizard::play, this, [this] { page_ = PlayPage; leave_wizard(); play(); });
    setCentralWidget(root); // deletes the previous one later
    if (!setup_file.isEmpty()) wizard_->open_setup(setup_file);
}

void MainWindow::leave_wizard() {
    wizard_ = nullptr;
    setCentralWidget(build_shell());
    open_page(page_);
}

QToolButton* MainWindow::preferences_button() {
    auto* b = new QToolButton;
    b->setObjectName("preferences");
    b->setText(tr("Language and look"));
    b->setAccessibleName(tr("Language and look of the launcher"));
    b->setToolTip(tr("Language and look of the launcher"));
    b->setPopupMode(QToolButton::InstantPopup);
    b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    b->setIcon(icon("globe", theme().dark || sidebar_ ? theme().sidebar_text : theme().text));
    b->setIconSize({22, 22});
    b->setFocusPolicy(Qt::StrongFocus);
    b->setAutoRaise(true);
    auto* menu = new QMenu(b);
    const auto add = [this, menu](const QString& name, const char* value, std::string Settings::* member) {
        auto* action = menu->addAction(name);
        action->setCheckable(true);
        action->setChecked(context_.settings.get().*member == value);
        connect(action, &QAction::triggered, this, [this, value, member] { context_.settings.change([&](Settings& s) { s.*member = value; }); });
        return action;
    };
    auto* languages = new QActionGroup(menu);
    for (auto* a : {add(tr("Desktop language"), "", &Settings::launcher_language), add("English", "en", &Settings::launcher_language), add("Deutsch", "de", &Settings::launcher_language), add("Türkçe", "tr", &Settings::launcher_language)}) languages->addAction(a);
    menu->addSeparator();
    auto* looks = new QActionGroup(menu);
    for (auto* a : {add(tr("Look of the desktop"), "", &Settings::launcher_theme), add(tr("Light"), "light", &Settings::launcher_theme), add(tr("Dark"), "dark", &Settings::launcher_theme)}) looks->addAction(a);
    b->setMenu(menu);
    connect(&context_, &Context::busy_changed, b, [b](bool busy) { b->setEnabled(!busy); });
    b->setEnabled(!context_.busy());
    return b;
}

QWidget* MainWindow::build_shell() {
    nav_.clear();
    auto* root = new QWidget;
    auto* all = new QVBoxLayout(root);
    all->setContentsMargins(0, 0, 0, 0);
    all->setSpacing(0);
    all->addWidget(new Awning);
    auto* columns = new QHBoxLayout;
    columns->setSpacing(0);
    all->addLayout(columns, 1);

    sidebar_ = new QWidget;
    sidebar_->setObjectName("sidebar");
    sidebar_->setAttribute(Qt::WA_StyledBackground);
    auto* side = new QVBoxLayout(sidebar_);
    side->setContentsMargins(10, 12, 10, 10);
    side->setSpacing(4);
    brand_ = new QLabel("Pizza Connection 2");
    brand_->setStyleSheet("font-weight: 800; font-size: 17px; padding: 2px 8px 8px 8px;");
    side->addWidget(brand_);
    auto* group = new QButtonGroup(sidebar_);
    for (int i = 0; i < PageCount; ++i) {
        const auto info = page_info(PageId(i));
        auto* b = new QToolButton;
        b->setText(info.name);
        b->setAccessibleName(info.name);
        b->setToolTip(QString("%1 (Ctrl+%2)").arg(info.name).arg(i + 1));
        b->setIcon(icon(info.icon, theme().sidebar_text));
        b->setIconSize({22, 22});
        b->setCheckable(true);
        b->setFocusPolicy(Qt::StrongFocus);
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        group->addButton(b, i);
        side->addWidget(b);
        nav_.push_back(b);
    }
    side->addStretch(1);
    auto* preferences = preferences_button();
    preferences->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    side->addWidget(preferences);
    nav_.push_back(preferences);
    connect(group, &QButtonGroup::idClicked, this, [this](int id) { open_page(PageId(id)); });

    auto* scroll = new QScrollArea; // the menu stays reachable on very low windows
    scroll->setWidget(sidebar_);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFocusPolicy(Qt::NoFocus);
    columns->addWidget(scroll);

    auto* content = new QVBoxLayout;
    content->setSpacing(0);
    banner_ = new Banner;
    content->addWidget(banner_);
    pages_ = new QStackedWidget;
    for (int i = 0; i < PageCount; ++i) pages_->addWidget(new QWidget); // pages are made on first use
    content->addWidget(pages_, 1);
    columns->addLayout(content, 1);
    fit_sidebar();
    return root;
}

void MainWindow::open_page(PageId id) {
    if (wizard_) { page_ = id; return leave_wizard(); }
    context_.art.look();
    page_ = id;
    if (!qobject_cast<QScrollArea*>(pages_->widget(id))) {
        auto* placeholder = pages_->widget(id);
        pages_->insertWidget(id, make_page(id, context_));
        pages_->removeWidget(placeholder);
        delete placeholder;
    }
    pages_->setCurrentIndex(id);
    nav_[size_t(id)]->setChecked(true);
    if (id == PlayPage) pages_->currentWidget()->setFocus();
    else nav_[size_t(id)]->setFocus();
}

void MainWindow::play() {
    if (!context_.ready() || game_.running()) return;
    if (!context_.settings.flush()) return; // the game would start with old settings; the banner says why
    game_.start();
}

void MainWindow::fit_sidebar() {
    if (!sidebar_) return;
    const bool narrow = width() < 900;
    brand_->setVisible(!narrow);
    for (auto* b : nav_) b->setToolButtonStyle(narrow ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
    const bool low = height() < 470;
    sidebar_->layout()->setSpacing(low ? 0 : 4);
    sidebar_->layout()->setContentsMargins(10, low ? 4 : 12, 10, low ? 4 : 10);
    if (sidebar_->property("low").toBool() != low) {
        sidebar_->setProperty("low", low);
        for (auto* b : nav_) repolish(b);
    }
    auto* scroll = static_cast<QScrollArea*>(sidebar_->parentWidget()->parentWidget());
    int widest = 0;
    for (auto* b : nav_) widest = std::max(widest, b->sizeHint().width());
    scroll->setFixedWidth(narrow ? 66 : std::max({218, widest + 20, brand_->sizeHint().width() + 20}));
}

void MainWindow::resizeEvent(QResizeEvent* e) {
    QMainWindow::resizeEvent(e);
    fit_sidebar();
}

void MainWindow::closeEvent(QCloseEvent* e) {
    if (wizard_ && wizard_->step() == ImportWizard::Working && context_.busy()) {
        e->ignore();
        if (!closing_)
            ask(this, tr("Stop the import?"), tr("The game is still being imported. Unfinished files are removed."), tr("Stop and close"), [this] { closing_ = true; wizard_->cancel(); if (!context_.busy()) close(); });
        return;
    }
    context_.settings.flush();
    QMainWindow::closeEvent(e);
}
} // namespace pc2::launcher
