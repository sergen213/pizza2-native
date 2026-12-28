#include <QCoreApplication>
#include <QKeyEvent>
#include <QTimer>
#include "launcher/pages.h"
#include "launcher/theme.h"

namespace pc2::launcher {
struct Play { Q_DECLARE_TR_FUNCTIONS(PlayPage) };

namespace {
// The picture takes the height the settings below it leave free.
class PlayView : public Page {
public:
    PlayView() : Page({}), hero(new Hero) { hero->setFixedHeight(268); body->addWidget(hero); }
    Hero* hero;
protected:
    void resizeEvent(QResizeEvent* e) override {
        Page::resizeEvent(e);
        fit();
    }
    // Also when something below appears or goes.
    bool eventFilter(QObject* o, QEvent* e) override {
        if (o == widget() && e->type() == QEvent::LayoutRequest) QTimer::singleShot(0, this, &PlayView::fit);
        return Page::eventFilter(o, e);
    }
private:
    void fit() {
        const int others = widget()->layout()->heightForWidth(viewport()->width()) - hero->height();
        const int height = std::clamp(viewport()->height() - others, std::max(230, hero->minimumSizeHint().height()), 480);
        if (height != hero->height()) hero->setFixedHeight(height);
    }
};
} // namespace

QWidget* make_play_page(Context& context) {
    auto* page = new PlayView;
    auto* hero = page->hero;
    auto* inside = new QVBoxLayout(hero);
    inside->setContentsMargins(30, 22, 30, 24);
    inside->setSpacing(8);
    auto* name = new QLabel("Pizza\nConnection 2");
    name->setStyleSheet("color: #fff3dc; font-size: 40px; font-weight: 900;");
    auto* state = new QLabel;
    state->setObjectName("play_state");
    state->setWordWrap(true);
    state->setTextFormat(Qt::PlainText);
    state->setMaximumWidth(330);
    state->setStyleSheet("color: #ecd3b4; font-size: 15px;");
    auto* play = button({}, "play", true);
    play->setObjectName("play");
    play->setIconSize({24, 24});
    inside->addStretch(1);
    inside->addWidget(name);
    inside->addWidget(state);
    inside->addSpacing(8);
    inside->addWidget(play, 0, Qt::AlignLeft);
    inside->addStretch(1);

    page->body->addWidget(text_label(Play::tr("How it looks"), "section"));
    page->body->addWidget(make_profile_cards(context));
    auto* card = new Card;
    add_art_rows(context, card, true);
    page->body->addWidget(card);

    const auto refresh = [&context, state, play] {
        const auto& s = context.state;
        switch (s.route) {
        case Route::Play:
            play->setText(Play::tr("Play"));
            state->setText(QString::fromStdString(s.installation->version.label) + (s.condition() == Condition::Playable ? "\n" + Play::tr("Some extra files have a problem; see Installation.") : QString()));
            break;
        case Route::Repair:
            play->setText(Play::tr("Repair the game"));
            state->setText(s.condition() == Condition::Damaged ? Play::tr("Some game files are missing or damaged.") : Play::tr("This version of the game is not supported."));
            break;
        case Route::Import:
            play->setText(Play::tr("Import the game"));
            state->setText(Play::tr("No game files yet."));
            break;
        }
        play->setIcon(s.route == Route::Play ? icon("play", theme().on_accent) : QIcon());
    };
    QObject::connect(&context, &Context::installation_changed, play, refresh);
    refresh();
    QObject::connect(play, &QPushButton::clicked, play, [&context] {
        switch (context.state.route) {
        case Route::Play: emit context.play_requested(); break;
        case Route::Repair: emit context.page_requested(InstallationPage); break;
        case Route::Import: emit context.wizard_requested({}); break;
        }
    });
    page->setFocusProxy(play);
    return page;
}
} // namespace pc2::launcher
