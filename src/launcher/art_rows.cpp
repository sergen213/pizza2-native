#include <QCoreApplication>
#include <QFileDialog>
#include <QProgressBar>
#include <QStandardPaths>
#include "launcher/pages.h"

namespace pc2::launcher {
namespace {
// What happens with the enhanced pictures: one button that does everything, its progress, and what is installed.
class ArtBox : public QWidget {
    Q_DECLARE_TR_FUNCTIONS(ArtRows)
public:
    ArtBox(Context& context, bool first_page) : context_(context), art_(context.art), first_page_(first_page) {
        auto* column = new QVBoxLayout(this);
        column->setContentsMargins(0, 0, 0, 0);
        column->setSpacing(8);
        banner_ = new Banner;
        column->addWidget(banner_);
        text_ = text_label({}, "muted");
        column->addWidget(text_);
        bar_ = new QProgressBar;
        bar_->setObjectName("art_progress");
        bar_->setRange(0, 1000);
        bar_->setTextVisible(false);
        bar_->setAccessibleName(tr("Progress of the enhanced pictures"));
        column->addWidget(bar_);
        get_ = named(button({}, nullptr, !first_page), "art_get");
        cancel_ = named(button(tr("Cancel")), "art_cancel");
        file_ = named(button(tr("Choose a file...")), "art_file");
        remove_ = named(button(tr("Remove")), "art_remove");
        dismiss_ = named(button(tr("Do not show this again")), "art_dismiss");
        column->addLayout(button_row({get_, cancel_, file_, remove_, dismiss_}));

        connect(get_, &QPushButton::clicked, this, [this] { with_consent([this](bool own) { art_.start(own); }); });
        connect(cancel_, &QPushButton::clicked, this, [this] { art_.cancel(); });
        connect(file_, &QPushButton::clicked, this, [this] {
            const QString file = QFileDialog::getOpenFileName(this, tr("Choose the file with the enhanced pictures"), QStandardPaths::writableLocation(QStandardPaths::DownloadLocation),
                                                              tr("Enhanced pictures (%1)").arg("*.tar"));
            if (!file.isEmpty()) with_consent([this, file](bool own) { art_.install(fp(file), own); });
        });
        connect(remove_, &QPushButton::clicked, this, [this] {
            ask(this, tr("Remove the enhanced pictures?"), tr("This gives back %1. The game then shows its original pictures. You can download the others again.").arg(decimal_size(art_.state().installed_bytes)), tr("Remove"),
                [this] { art_.remove(); });
        });
        connect(dismiss_, &QPushButton::clicked, this, [this] { context_.settings.change([](Settings& s) { s.launcher_art_hint = false; }); });
        connect(&art_, &ArtDownload::changed, this, &ArtBox::refresh);
        connect(&context.settings, &SettingsStore::changed, this, &ArtBox::refresh);
        refresh();
    }

private:
    static QPushButton* named(QPushButton* b, const char* name) { b->setObjectName(name); return b; }
    // Only what the player made himself is worth a question.
    void with_consent(std::function<void(bool replace_own)> go) {
        if (!art_.state().own) return go(false);
        ask(this, tr("Replace your own pictures?"), tr("%1 contains pictures that do not come from this program. They would be deleted.").arg(qs(art_.folder())), tr("Replace"), [go] { go(true); });
    }

    void refresh() {
        const auto& s = art_.state();
        const bool working = art_.working(), complete = s.pack && !art_.newer(), wanted = s.waiting || s.own || art_.newer() || !s.available;
        const bool shown = working || (first_page_ ? !complete && !s.own && wanted && context_.settings.get().launcher_art_hint : wanted || s.pack);
        setVisible(shown);
        if (!shown) return;
        const bool ready = !s.offered.empty() || s.waiting || s.kept == art_.pack().bytes;
        const QString size = decimal_size(art_.pack().bytes);
        get_->setText(ready ? tr("Install enhanced pictures (%1)").arg(size)
                      : s.kept ? tr("Continue the download (%1 of %2)").arg(decimal_size(s.kept), size)
                               : tr("Download enhanced pictures (%1)").arg(size));
        remove_->setEnabled(!s.in_use);
        show_buttons({{get_, !working && wanted && !(s.waiting && s.in_use)}, {cancel_, working && art_.progress().step != ArtDownload::Step::Remove}, {file_, !working && wanted && !first_page_},
                      {remove_, !working && s.pack && !first_page_}, {dismiss_, !working && first_page_}});
        bar_->setVisible(working);
        const auto& p = art_.progress();
        bar_->setValue(p.total ? int(p.done * 1000 / p.total) : 0);
        text_->setText(text());
        text_->setVisible(!text_->text().isEmpty());

        const auto message = describe(art_.result(), art_);
        if (message.headline + message.detail == message_) return;
        message_ = message.headline + message.detail;
        if (message_.isEmpty()) banner_->clear();
        else banner_->show_message(Tone::Bad, message.headline, message.detail);
    }

    // The focus of a button that goes would jump to the next control of the page, where the wheel and the arrow keys change a setting. It goes to the
    // button that comes instead; while there is none, this box keeps it. Not hasFocus(): a question may be in front of the window.
    void show_buttons(std::initializer_list<std::pair<QPushButton*, bool>> buttons) {
        const QWidget* const focus = window()->focusWidget();
        bool goes = focus == this;
        QWidget* next = this;
        for (const auto& [b, shown] : buttons) {
            if (shown) { b->show(); if (next == this && b->isEnabled()) next = b; }
            else goes = goes || focus == b;
        }
        if (goes) next->setFocus();
        for (const auto& [b, shown] : buttons) if (!shown) b->hide();
    }

    QString text() const {
        const auto& s = art_.state();
        const auto& p = art_.progress();
        const QString size = decimal_size(art_.pack().bytes);
        switch (p.step) {
        case ArtDownload::Step::Download:
            if (p.speed > 0) return tr("Downloading: %1 of %2, %3 per second").arg(decimal_size(p.done), size, decimal_size(uint64_t(p.speed), 1));
            return tr("Downloading: %1 of %2").arg(decimal_size(p.done), size);
        case ArtDownload::Step::Check: return tr("Checking the file");
        case ArtDownload::Step::Unpack: return tr("Unpacking");
        case ArtDownload::Step::Remove: return tr("Removing");
        case ArtDownload::Step::Idle: break;
        }
        QStringList lines;
        if (s.pack) {
            lines << (s.installed_bytes ? tr("Installed. The pictures take up %1.").arg(decimal_size(s.installed_bytes)) : tr("Installed."));
            if (art_.newer()) lines << tr("There are newer pictures for this version of the program.");
        }
        if (s.waiting && s.in_use) lines << tr("The new pictures are ready. They are put in place when the game has ended.");
        else if (s.pack && s.in_use) lines << tr("The game is running and uses them, so they cannot be removed now.");
        if (s.own) lines << tr("These are your own pictures. They stay until you replace them.");
        else if (!s.offered.empty() && !(s.pack && !art_.newer())) lines << tr("The file is already on this computer: %1").arg(qs(s.offered));
        else if (!s.available) lines << tr("Redrawn streets, buildings, trees, traffic, menus and controls. One click downloads them and switches them on.");
        return lines.join("\n");
    }

    Context& context_;
    ArtDownload& art_;
    const bool first_page_;
    Banner* banner_;
    QLabel* text_;
    QProgressBar* bar_;
    QPushButton *get_, *cancel_, *file_, *remove_, *dismiss_;
    QString message_;                               // that the banner shows
};
struct Rows { Q_DECLARE_TR_FUNCTIONS(ArtRows) };
} // namespace

void add_art_rows(Context& context, Card* card, bool first_page) {
    const auto description = [&context, first_page] {
        if (context.art.state().available) return Rows::tr("Enhanced shows redrawn streets, buildings, trees, traffic, menus and controls. People, furniture and ingredients keep their original look.");
        if (first_page && !context.settings.get().launcher_art_hint) return Rows::tr("The enhanced pictures are not installed. You can download them on the Display page.");
        return Rows::tr("The enhanced pictures are not installed, so the game shows its original ones.");
    };
    auto* art = new Segmented({Rows::tr("Original"), Rows::tr("Enhanced")});
    art->setObjectName("art");
    auto* words = card->add_row(Rows::tr("Artwork"), description(), art);
    // Without a pack the game shows its own pictures whatever is stored; the stored choice is kept.
    const auto refresh = [&context, art, words, description] {
        const bool available = context.art.state().available;
        art->setEnabled(available);
        art->setAccessibleDescription(description());
        words->setText(description());
        const QSignalBlocker block(art);
        art->set_index(int(available ? context.settings.get().art : Art::Original));
    };
    QObject::connect(&context.settings, &SettingsStore::changed, art, refresh);
    QObject::connect(&context.art, &ArtDownload::changed, art, refresh);
    refresh();
    art->on_change([&context](int i) { if (context.art.state().available && Art(i) != context.settings.get().art) context.settings.change([&](Settings& s) { s.art = Art(i); }); });
    card->body->addWidget(new ArtBox(context, first_page));
}
} // namespace pc2::launcher
