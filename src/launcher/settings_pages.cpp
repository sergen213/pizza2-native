#include <QCoreApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QSlider>
#include <SDL3/SDL.h>
#include "launcher/pages.h"

namespace pc2::launcher {
struct P { Q_DECLARE_TR_FUNCTIONS(SettingsPages) };

namespace {
template <class Get, class Set> QWidget* make_slider(Context& context, int low, int high, int step, Get get, Set set) {
    auto* box = new QWidget;
    auto* row = new QHBoxLayout(box);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(12);
    auto* slider = new QSlider(Qt::Horizontal);
    slider->setRange(low, high);
    slider->setSingleStep(step);
    slider->setPageStep(step * 2);
    slider->setMinimumWidth(130);
    slider->setMaximumWidth(260);
    auto* label = new QLabel;
    label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    label->setMinimumWidth(label->fontMetrics().horizontalAdvance("1000 %") + 6);
    row->addWidget(slider, 1);
    row->addWidget(label);
    box->setFocusProxy(slider);
    QObject::connect(box, &QObject::objectNameChanged, slider, [slider](const QString& name) { slider->setObjectName(name + "_slider"); });
    follow(context, slider, [&context, slider, label, get] {
        const int value = get(context.settings.get());
        slider->setValue(value);
        label->setText(P::tr("%1%", "percent").arg(value));
    });
    QObject::connect(slider, &QSlider::valueChanged, slider, [&context, set](int v) { context.settings.change([&](Settings& s) { set(s, v); }); });
    return box;
}

QStringList playback_devices() {
    QStringList names;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return names;
    int count = 0;
    if (auto* ids = SDL_GetAudioPlaybackDevices(&count)) {
        for (int i = 0; i < count; ++i)
            if (const char* name = SDL_GetAudioDeviceName(ids[i])) names << QString::fromUtf8(name);
        SDL_free(ids);
    }
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    names.removeDuplicates();
    return names;
}

// Follows the setting that makes this control meaningful.
template <class Condition> void enable_when(Context& context, QWidget* control, Condition condition) {
    follow(context, control, [&context, control, condition] { control->setEnabled(condition(context.settings.get())); });
}

struct Resolution { int width, height; };
Choice* resolution_choice(Context& context) {
    auto* box = new Choice;
    QSize largest(1920, 1080);
    for (const auto* screen : QGuiApplication::screens()) largest = largest.expandedTo(screen->size() * screen->devicePixelRatio());
    auto sizes = std::make_shared<std::vector<Resolution>>(std::vector<Resolution>{{0, 0}});
    box->addItem(P::tr("Automatic"));
    const auto add = [box, sizes](int w, int h) { sizes->push_back({w, h}); box->addItem(QString("%1 × %2").arg(w).arg(h)); };
    for (const auto [w, h] : std::initializer_list<Resolution>{{800, 600}, {1024, 768}, {1280, 720}, {1280, 800}, {1280, 960}, {1600, 900}, {1600, 1200}, {1920, 1080}, {1920, 1200}, {2560, 1080}, {2560, 1440}, {2560, 1600}, {3440, 1440}, {3840, 2160}})
        if (w <= largest.width() && h <= largest.height()) add(w, h);
    follow(context, box, [&context, box, sizes, add] {
        const Resolution now{context.settings.get().width, context.settings.get().height};
        const auto same = [&](const Resolution& r) { return r.width == now.width && r.height == now.height; };
        if (std::ranges::none_of(*sizes, same)) add(now.width, now.height);
        box->setCurrentIndex(int(std::ranges::find_if(*sizes, same) - sizes->begin()));
        box->update();
    });
    QObject::connect(box, &QComboBox::currentIndexChanged, box, [&context, sizes](int i) {
        if (i >= 0) context.settings.change([&](Settings& s) { s.width = (*sizes)[size_t(i)].width; s.height = (*sizes)[size_t(i)].height; });
    });
    return box;
}
} // namespace

Toggle* bind_toggle(Context& context, bool Settings::* member) {
    auto* toggle = new Toggle;
    follow(context, toggle, [&context, toggle, member] { toggle->setChecked(context.settings.get().*member); toggle->update(); });
    QObject::connect(toggle, &QAbstractButton::toggled, toggle, [&context, member](bool on) { context.settings.change([&](Settings& s) { s.*member = on; }); });
    return toggle;
}
QWidget* bind_slider(Context& context, int Settings::* member, int low, int high, int step) {
    return make_slider(context, low, high, step, [member](const Settings& s) { return s.*member; }, [member](Settings& s, int v) { s.*member = v; });
}
QWidget* bind_slider(Context& context, double Settings::* member, int low, int high, int step) {
    return make_slider(context, low, high, step, [member](const Settings& s) { return qRound(s.*member * 100); }, [member](Settings& s, int v) { s.*member = v / 100.0; });
}

QString art_description(const Context& context) {
    return context.has_art() ? P::tr("Enhanced shows redrawn menus and controls. The city, people, furniture and ingredients keep their original pixels.")
                             : P::tr("Not available: no artwork pack is installed.");
}
QWidget* make_art_switch(Context& context) {
    auto* art = new Segmented({P::tr("Original"), P::tr("Enhanced")});
    art->setObjectName("art");
    // Without a pack the game shows its own pictures whatever is stored; the stored choice is kept.
    const bool available = context.has_art();
    art->setEnabled(available);
    follow(context, art, [&context, art, available] { art->set_index(int(available ? context.settings.get().art : Art::Original)); });
    art->on_change([&context, available](int i) { if (available && Art(i) != context.settings.get().art) context.settings.change([&](Settings& s) { s.art = Art(i); }); });
    return art;
}

QWidget* make_profile_cards(Context& context) {
    auto* classic = new ProfileCard(P::tr("Classic"), P::tr("The game as it was in 2001: 4:3 picture, sharp pixels, original artwork."), false);
    auto* enhanced = new ProfileCard(P::tr("Enhanced"), context.has_art() ? P::tr("Fills a wide screen with smooth scaling, and redraws menus and controls. The city, people, furniture and ingredients keep their original pixels.")
                                                                                : P::tr("Fills a wide screen with smooth scaling. The rules of the game stay the same."), true);
    classic->setObjectName("classic");
    enhanced->setObjectName("enhanced");
    auto* box = new CardPair(classic, enhanced);
    // Clicking the active card must not toggle it off, so the check mark always comes from the settings.
    const auto refresh = [&context, classic, enhanced] {
        const Profile p = profile_of(context.settings.get());
        classic->setChecked(p == Profile::Classic);
        enhanced->setChecked(p == Profile::Enhanced);
    };
    follow(context, box, refresh);
    QObject::connect(classic, &QAbstractButton::clicked, box, [&context] { context.settings.change([](Settings& s) { s.apply_classic(); }); });
    QObject::connect(enhanced, &QAbstractButton::clicked, box, [&context] { context.settings.change([](Settings& s) { s.apply_enhanced(); }); });
    return box;
}

QWidget* make_display_page(Context& context) {
    auto* page = new Page(P::tr("Display"), P::tr("Changes are saved right away and used the next time the game starts."));
    auto* picture = new Card(P::tr("Picture"));
    picture->add_row(P::tr("Artwork"), art_description(context), make_art_switch(context));
    picture->add_row(P::tr("Aspect ratio"), P::tr("Wide shows more of the city and never stretches the picture."),
                     bind_choice<Aspect>(context, &Settings::aspect, {{P::tr("Original 4:3"), Aspect::Original}, {P::tr("Wide, fill the screen"), Aspect::Wide}}));
    picture->add_row(P::tr("Scaling"), P::tr("How the small original picture is enlarged."),
                     bind_choice<Filter>(context, &Settings::filter, {{P::tr("Sharp pixels"), Filter::Nearest}, {P::tr("Smooth"), Filter::Smooth}, {P::tr("Whole steps only"), Filter::Integer}}));
    page->body->addWidget(picture);

    auto* window = new Card(P::tr("Window"));
    window->add_row(P::tr("Window mode"), {}, bind_choice<WindowMode>(context, &Settings::window_mode, {{P::tr("Window"), WindowMode::Windowed}, {P::tr("Borderless full screen"), WindowMode::Borderless}, {P::tr("Exclusive full screen"), WindowMode::Fullscreen}}));
    auto* size = resolution_choice(context);
    size->setObjectName("resolution");
    enable_when(context, size, [](const Settings& s) { return s.window_mode == WindowMode::Windowed; });
    window->add_row(P::tr("Resolution"), P::tr("Size of the window. Full screen always uses the desktop resolution."), size);
    std::vector<Option<int>> displays;
    // SDL lists the primary display first; the game uses the same order.
    auto screens = QGuiApplication::screens();
    if (auto* primary = QGuiApplication::primaryScreen()) { screens.removeOne(primary); screens.prepend(primary); }
    for (const auto* s : screens) displays.push_back({s->name().isEmpty() ? QString::number(displays.size() + 1) : QString("%1: %2").arg(displays.size() + 1).arg(s->name()), int(displays.size())});
    window->add_row(P::tr("Screen"), {}, bind_choice(context, &Settings::display, displays, [](int v) { return P::tr("%1: not connected").arg(v + 1); }));
    page->body->addWidget(window);

    auto* smooth = new Card(P::tr("Speed and graphics card"));
    smooth->add_row(P::tr("Graphics system"), P::tr("Automatic picks the best one for your computer."),
                    bind_choice<Backend>(context, &Settings::renderer, {{P::tr("Automatic"), Backend::Auto}, {"Vulkan", Backend::Vulkan}, {"OpenGL", Backend::OpenGL}}));
    smooth->add_row(P::tr("Vertical sync"), P::tr("Prevents torn pictures."), bind_toggle(context, &Settings::vsync));
    const auto fps = [](int v) { return P::tr("%1 frames per second").arg(v); };
    std::vector<Option<int>> limits{{P::tr("No limit"), 0}}, background;
    for (const int v : {30, 60, 90, 120, 144, 165, 240}) limits.push_back({fps(v), v});
    for (const int v : {5, 10, 15, 30, 60}) background.push_back({fps(v), v});
    smooth->add_row(P::tr("Frame rate limit"), {}, bind_choice(context, &Settings::fps_limit, limits, fps));
    smooth->add_row(P::tr("In the background"), P::tr("Lower rate while another window is in front. Saves battery."), bind_choice(context, &Settings::background_fps, background, fps));
    page->body->addWidget(smooth);
    return page;
}

QWidget* make_audio_page(Context& context) {
    auto* page = new Page(P::tr("Audio"));
    auto* volume = new Card(P::tr("Volume"));
    auto* master = bind_slider(context, &Settings::master_volume, 0, 100, 5);
    master->setObjectName("master_volume");
    volume->add_row(P::tr("Overall"), {}, master);
    volume->add_row(P::tr("Music"), {}, bind_slider(context, &Settings::music_volume, 0, 100, 5));
    volume->add_row(P::tr("Sound effects"), P::tr("These come on top of the volumes set inside the game."), bind_slider(context, &Settings::effects_volume, 0, 100, 5));
    page->body->addWidget(volume);
    auto* output = new Card(P::tr("Output"));
    std::vector<Option<std::string>> devices{{P::tr("System default"), {}}};
    for (const auto& name : playback_devices()) devices.push_back({name, name.toStdString()});
    output->add_row(P::tr("Audio device"), P::tr("System default follows the choice in your desktop settings."),
                    bind_choice(context, &Settings::audio_device, devices, [](const std::string& v) { return P::tr("%1 (not connected)").arg(QString::fromStdString(v)); }));
    page->body->addWidget(output);
    return page;
}

QWidget* make_input_page(Context& context) {
    auto* page = new Page(P::tr("Input"));
    auto* mouse = new Card(P::tr("Mouse"));
    mouse->add_row(P::tr("Mouse sensitivity"), P::tr("For dragging the map with the right mouse button and for the controller pointer. The normal pointer follows your desktop settings."), bind_slider(context, &Settings::mouse_sensitivity, 10, 400, 10));
    page->body->addWidget(mouse);
    auto* scroll = new Card(P::tr("Moving around the city"));
    scroll->add_row(P::tr("Scroll at the screen edge"), P::tr("Move the pointer to the edge to scroll."), bind_toggle(context, &Settings::edge_scroll));
    scroll->add_row(P::tr("Scroll speed"), {}, bind_slider(context, &Settings::scroll_speed, 10, 400, 10));
    page->body->addWidget(scroll);
    auto* pad = new Card(P::tr("Keyboard and controller"));
    pad->add_row(P::tr("Speed keys"), P::tr("The number keys change the game speed. Not part of the original game."), bind_toggle(context, &Settings::speed_keys));
    pad->add_row(P::tr("Controller"), P::tr("Move the pointer with a game controller. Mouse and keyboard keep working."), bind_toggle(context, &Settings::controller));
    page->body->addWidget(pad);
    return page;
}

QWidget* make_gameplay_page(Context& context) {
    auto* page = new Page(P::tr("Gameplay"), P::tr("Saved games work with every setting on this page."));
    auto* look = text_label(P::tr("Profile"), "section");
    page->body->addWidget(look);
    page->body->addWidget(make_profile_cards(context));
    auto* extras = new Card(P::tr("Comfort"));
    extras->add_row(P::tr("Skip the intro films"), {}, bind_toggle(context, &Settings::skip_intro));
    const auto minutes = [](int v) { return P::tr("Every %n minutes", nullptr, v); };
    std::vector<Option<int>> autosave{{P::tr("As set in the game"), 0}};
    for (const int v : {2, 5, 10, 15, 20, 30}) autosave.push_back({minutes(v), v});
    extras->add_row(P::tr("Automatic saves"), P::tr("Replaces the autosave interval in the game's own options."), bind_choice(context, &Settings::autosave_minutes, autosave, minutes));
    page->body->addWidget(extras);
    auto* start = new Card(P::tr("Start"));
    auto* skip = bind_toggle(context, &Settings::skip_launcher);
    skip->setObjectName("skip_launcher");
    start->add_row(P::tr("Start the game directly"), P::tr("Skips this launcher. To see it again, start pizza2-launcher with --launcher.").replace("--launcher", QString(u"-\u2060-\u2060launcher") /* no line break inside */), skip);
    start->add_row(P::tr("Game language"), P::tr("Set by your copy of the game. The language of this launcher does not change it."), nullptr);
    page->body->addWidget(start);
    return page;
}
} // namespace pc2::launcher
