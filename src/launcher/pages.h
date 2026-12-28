#pragma once
#include "launcher/context.h"
#include "launcher/widgets.h"

namespace pc2::launcher {
enum PageId { PlayPage, InstallationPage, DisplayPage, AudioPage, InputPage, GameplayPage, OpponentsPage, SavesPage, DiagnosticsPage, PageCount };
struct PageInfo { QString name; const char* icon; };
PageInfo page_info(PageId);
QWidget* make_page(PageId, Context&);

QWidget* make_play_page(Context&);
QWidget* make_installation_page(Context&);
QWidget* make_display_page(Context&);
QWidget* make_audio_page(Context&);
QWidget* make_input_page(Context&);
QWidget* make_gameplay_page(Context&);
QWidget* make_opponents_page(Context&);
QWidget* make_saves_page(Context&);
QWidget* make_diagnostics_page(Context&);

// The two profile cards, shared by Play and Gameplay.
QWidget* make_profile_cards(Context&);
// The artwork switch, disabled without pictures, and below it the way to get them. On the first page that part can be dismissed, and it is gone when they are there.
void add_art_rows(Context&, Card*, bool first_page);

// ---- controls bound to one Settings member; each follows changes made elsewhere ----
template <class Read> void follow(Context& context, QWidget* control, Read refresh) {
    QObject::connect(&context.settings, &SettingsStore::changed, control, [control, refresh] { const QSignalBlocker block(control); refresh(); });
    const QSignalBlocker block(control);
    refresh();
}

template <class T> struct Option { QString name; T value; };

// A stored value that is not in the list stays selectable, so opening a page never changes a hand-made setting.
template <class T, class Name> Choice* bind_choice(Context& context, T Settings::* member, std::vector<Option<T>> options, Name other_name) {
    auto* box = new Choice;
    auto shared = std::make_shared<std::vector<Option<T>>>(std::move(options));
    for (const auto& o : *shared) box->addItem(o.name);
    follow(context, box, [&context, box, member, shared, other_name] {
        const T& value = context.settings.get().*member;
        auto it = std::ranges::find(*shared, value, &Option<T>::value);
        if (it == shared->end()) {
            shared->push_back({other_name(value), value});
            box->addItem(shared->back().name);
            it = shared->end() - 1;
        }
        box->setCurrentIndex(int(it - shared->begin()));
        box->update();
    });
    QObject::connect(box, &QComboBox::currentIndexChanged, box, [&context, member, shared](int i) {
        if (i >= 0) context.settings.change([&](Settings& s) { s.*member = (*shared)[size_t(i)].value; });
    });
    return box;
}
template <class T> Choice* bind_choice(Context& context, T Settings::* member, std::vector<Option<T>> options) {
    return bind_choice(context, member, std::move(options), [](const T& v) {
        if constexpr (std::is_same_v<T, std::string>) return QString::fromStdString(v);
        else if constexpr (std::is_enum_v<T>) return QString::number(int(v));
        else return QString::number(v);
    });
}
Toggle* bind_toggle(Context&, bool Settings::* member);
// Slider with a value label; shown = setting * scale, for example 1.5 as 150 %.
QWidget* bind_slider(Context&, int Settings::* member, int low, int high, int step);
QWidget* bind_slider(Context&, double Settings::* member, int low, int high, int step);
} // namespace pc2::launcher
