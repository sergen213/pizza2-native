#include <QCompleter>
#include <QCoreApplication>
#include <QLineEdit>
#include <QStringListModel>
#include "launcher/pages.h"
#include "launcher/theme.h"
#include "llm/check.h"

namespace pc2::launcher {
namespace {
QLineEdit* bind_text(Context& context, std::string Settings::* member, const char* name) {
    auto* edit = new QLineEdit;
    edit->setObjectName(name);
    edit->setMinimumWidth(250);
    follow(context, edit, [&context, edit, member] {
        const QString value = QString::fromStdString(context.settings.get().*member);
        if (edit->text().trimmed() != value) edit->setText(value); // not while it is being typed
    });
    QObject::connect(edit, &QLineEdit::textChanged, edit, [&context, member](const QString& t) { context.settings.change([&](Settings& s) { s.*member = t.trimmed().toStdString(); }); });
    return edit;
}

class OpponentsView : public Page {
    Q_DECLARE_TR_FUNCTIONS(OpponentsPage)
public:
    explicit OpponentsView(Context& context) : Page(tr("Opponents"), tr("A language model on a computer of your own can play computer players against you. It never helps you.")), context_(context) {
        banner_ = new Banner;
        body->addWidget(banner_);
        auto* server = new Card(tr("Language model"));
        auto* on = bind_toggle(context, &Settings::llm);
        on->setObjectName("llm");
        server->add_row(tr("Play against a language model"), tr("When it does not answer, the game plays the computer players as usual."), on);
        auto* address = bind_text(context, &Settings::llm_address, "llm_address");
        address->setPlaceholderText("192.168.1.5:11434");
        server->add_row(tr("Address of the server"), tr("Ollama, llama.cpp, LM Studio, vLLM or another server with an OpenAI-style interface."), address);
        auto* model = bind_text(context, &Settings::llm_model, "llm_model");
        model->setPlaceholderText(tr("The first one of the server"));
        auto* completer = new QCompleter(&models_, model);
        completer->setCompletionMode(QCompleter::UnfilteredPopupCompletion);
        model->setCompleter(completer);
        choose_ = model->addAction(icon("chevron", theme().text), QLineEdit::TrailingPosition);
        choose_->setToolTip(tr("Models of the server"));
        choose_->setVisible(false);
        connect(choose_, &QAction::triggered, completer, [completer] { completer->complete(); });
        server->add_row(tr("Model"), tr("The test shows which ones there are."), model);
        server->add_row(tr("Thinking"), tr("Less is faster, more is smarter. Some models cannot choose."),
                        bind_choice<std::string>(context, &Settings::llm_thinking, {{tr("As the server likes"), ""}, {tr("None", "thinking"), "none"}, {tr("Low", "thinking"), "low"}, {tr("Medium", "thinking"), "medium"}, {tr("High", "thinking"), "high"}}));
        auto* key = bind_text(context, &Settings::llm_key, "llm_key");
        key->setEchoMode(QLineEdit::Password);
        server->add_row(tr("Key"), tr("Only for servers that want one. It is stored in the settings file, which nobody but you can read then."), key);
        test_ = button(tr("Test the connection"), "diagnostics", true);
        test_->setObjectName("llm_test");
        stop_ = button(tr("Stop"));
        stop_->hide();
        server->body->addLayout(button_row({test_, stop_}));
        body->addWidget(server);

        auto* limits = new Card(tr("Players and limits"));
        std::vector<Option<std::string>> players{{tr("All computer players"), "all"}};
        for (int i = 1; i <= 5; ++i) players.push_back({tr("Only computer player %1").arg(i), std::to_string(i)});
        limits->add_row(tr("The model plays"), {}, bind_choice<std::string>(context, &Settings::llm_players, players, [](const std::string& v) { return tr("Computer players %1").arg(QString::fromStdString(v)); }));
        const auto seconds = [](int v) { return tr("%1 seconds").arg(v); };
        const auto list = [](std::initializer_list<int> values, auto name) { std::vector<Option<int>> out; for (const int v : values) out.push_back({name(v), v}); return out; };
        limits->add_row(tr("Longest wait for an answer"), tr("The game goes on meanwhile. Slow computers and models that think need more."), bind_choice(context, &Settings::llm_timeout, list({15, 30, 60, 120, 300}, seconds), seconds));
        limits->add_row(tr("Pause between requests"), {}, bind_choice(context, &Settings::llm_pause, list({0, 5, 10, 30, 60}, [&](int v) { return v ? seconds(v) : tr("None"); }), seconds));
        const auto number = [](int v) { return v ? QString::number(v) : tr("No limit"); };
        limits->add_row(tr("Requests for a day of the game"), tr("For each computer player. A day takes 15 minutes at normal speed."), bind_choice(context, &Settings::llm_requests_a_day, list({4, 8, 12, 24, 48, 0}, number), number));
        limits->add_row(tr("Requests altogether"), tr("Until you leave the game."), bind_choice(context, &Settings::llm_requests, list({0, 50, 100, 250, 500, 1000}, number), number));
        body->addWidget(limits);

        auto* privacy = new Card(tr("What is sent"));
        privacy->body->addWidget(text_label(tr("The server gets the situation in the game: companies, restaurants, money, and the names of the players, also yours. It gets no files and nothing else about you or this computer. Nothing is sent while this is switched off.")));
        privacy->add_row(tr("Write down requests and answers"), tr("In llm.log in the log folder, to see what the model does."), bind_toggle(context, &Settings::llm_log));
        body->addWidget(privacy);

        connect(test_, &QPushButton::clicked, this, [this] { test(); });
        connect(stop_, &QPushButton::clicked, this, [this] { *cancel_ = true; });
    }
    ~OpponentsView() override { *cancel_ = true; } // the program would wait for the answer at its end

private:
    void test() {
        if (context_.busy()) return;
        *cancel_ = true;
        cancel_ = std::make_shared<std::atomic<bool>>(false);
        test_->setEnabled(false);
        stop_->show();
        banner_->show_message(Tone::Info, tr("Asking the server…"), tr("The first answer can take long, because the server has to load the model."));
        run_async(context_, this, [cancel = cancel_, config = llm::config_from(context_.settings.get(), context_.services.paths)] { return llm::check(config, *cancel); }, [this](const llm::Check& c) {
            test_->setEnabled(true);
            stop_->hide();
            show(c);
        });
    }
    void show(const llm::Check& c) {
        QStringList names;
        for (const auto& m : c.models) names << QString::fromStdString(m);
        models_.setStringList(names);
        choose_->setVisible(!names.isEmpty());
        QStringList details;
        if (!names.isEmpty()) details << tr("Models: %1").arg(names.mid(0, 12).join(", ") + (names.size() > 12 ? ", …" : ""));
        const QString error = QString::fromStdString(c.error);
        const auto bad = [&](const QString& headline, const QString& advice = {}) {
            for (const auto& line : {error, advice}) if (!line.isEmpty()) details.prepend(line);
            banner_->show_message(Tone::Bad, headline, details.join("\n"));
        };
        switch (c.trouble) {
        case llm::Trouble::None:
            details.prepend(tr("%1 chose: %2").arg(QString::fromStdString(c.model), QString::fromStdString(c.moves)));
            if (c.way == llm::Check::Way::Json) details << tr("It cannot call tools and is asked for JSON instead. Other models may play better.");
            return banner_->show_message(Tone::Good, tr("The model can play. It answered after %1 seconds.").arg(QLocale().toString(c.seconds, 'f', 1)), details.join("\n"));
        case llm::Trouble::Address: return bad(tr("This address cannot be used"));
        case llm::Trouble::Connection: return bad(tr("Nobody answers at this address"));
        case llm::Trouble::Certificate: return bad(tr("The certificate of the server was refused"), tr("https:// needs a certificate that this computer trusts. In your own network you can use http:// instead."));
        case llm::Trouble::Encryption: return bad(tr("No encrypted connection to the server"), tr("The server may have no https://. In your own network you can use http:// instead."));
        case llm::Trouble::Timeout: return bad(tr("The answer took too long"));
        case llm::Trouble::Key: return bad(tr("The key is missing or wrong"));
        case llm::Trouble::Refused: return bad(tr("The server refused the request"));
        case llm::Trouble::Server: return bad(tr("The server reports an error of its own"));
        case llm::Trouble::NoModel: return bad(tr("The server has no model"));
        case llm::Trouble::Unusable: return bad(tr("The answer cannot be used"));
        case llm::Trouble::Cancelled: return banner_->show_message(Tone::Info, tr("Stopped"), tr("There is no result."));
        }
    }

    Context& context_;
    Banner* banner_;
    QPushButton *test_, *stop_;
    QAction* choose_;
    QStringListModel models_;
    std::shared_ptr<std::atomic<bool>> cancel_ = std::make_shared<std::atomic<bool>>(false);
};
} // namespace

QWidget* make_opponents_page(Context& context) { return new OpponentsView(context); }
} // namespace pc2::launcher
