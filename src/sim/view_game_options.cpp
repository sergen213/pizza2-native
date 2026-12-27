// The options about graphics and saving, and the screen around all options.
#include <algorithm>
#include <iterator>
#include "sim/archives.h"
#include "sim/changed_area.h"
#include "sim/city.h"
#include "sim/gui_press.h"
#include "sim/host.h"
#include "sim/map_view.h"
#include "sim/sprite.h"
#include "sim/sprite_library.h"
#include "sim/surface.h"
#include "sim/menu_windows.h"
#include "sim/text_numbers.h"
#include "sim/view_pages_town.h"
#include "sim/view_saves.h"
#include "sim/view_town_internal.h"

namespace pc2::sim {
void ask_to_leave_program(Game& g) { question(g, kLeaveProgram, kAttention, texts()[text_id::kReallyQuit]); }
void leave_program(Game& g) {
    window_ports().leave_program();
    tell_main_window(g, kLeaveProgram);
}

// ---- graphics: a small view that shows how dark the night gets ------------------------------------------------------
namespace {
constexpr int32_t kPreviewSize = 170;
enum GraphicElement { kPreview = 8018, kDarkness, kDetail = 8030, kDetailName = 8032 };
#pragma pack(push, 1)
struct ViewPixel { uint16_t colour; uint8_t light; };
#pragma pack(pop)
constexpr int32_t kPreviewPixels = kPreviewSize * kPreviewSize;
constexpr uint32_t kPreviewBytes = kPreviewPixels * sizeof(ViewPixel);

Sprite* new_view() {
    auto* const s = static_cast<Sprite*>(host().allocate(Sprite::kBytes));
    s->vtable() = host().vtable(Class::Sprite);
    s->create(kPreviewSize * int32_t(sizeof(ViewPixel)), kPreviewSize, 0, 8, 0);
    return s;
}
void draw_preview(gui::Window& w) {
    TownViewState& state = town_view_state();
    gui::Canvas& to = canvas(w, kPreview);
    auto* const everything = static_cast<ChangedArea*>(host().allocate(ChangedArea::kBytes));
    everything->vtable() = host().vtable(Class::ChangedArea);
    everything->create(kPreviewSize, kPreviewSize, 15);
    everything->add({0, 0, 800, 600});
    std::copy_n(state.preview_daylight->pixels(), kPreviewBytes, state.preview->pixels());
    auto* const pixels = reinterpret_cast<ViewPixel*>(state.preview->pixels());
    for (int32_t i = 0; i < kPreviewPixels; ++i) pixels[i].light = uint8_t(std::max(int32_t(pixels[i].light), state.darkest));
    state.preview->compose(reinterpret_cast<Surface&>(*to.context), *everything, state.preview->pixels(), 0, 0, 0);
    w.changed_all = 1;
    window_ports().remove(everything);
}
void fill_graphic_options(gui::Window& w) {
    constexpr int32_t kDetails = 4, kFirstDetailName = 1516;
    TownViewState& state = town_view_state();
    Archives& archives = window_ports().archives();
    if (OpenFile* const file = archives.open("gamma.bin")) {
        state.preview = new_view();
        state.preview_daylight = new_view();
        uint8_t* const data = state.preview_daylight->pixels();
        archives.read(data, kPreviewBytes, *file);
        archives.close(*file);
        if (!town_view_ports().display().six_green_bits())
            for (auto* p = reinterpret_cast<ViewPixel*>(data); p != reinterpret_cast<ViewPixel*>(data) + kPreviewPixels; ++p)
                p->colour = (p->colour >> 1 & 0x7fe0) | (p->colour & 0x1f);
    }
    set_slider(w, kDarkness, 50, truncate(double(town_view_ports().darkness()) * 100));
    const int32_t detail = std::min(int32_t(town_view_ports().library().detail()), kDetails - 1);
    w.set_range(kDetail, 0, kDetails - 1, false);
    w.set_value(kDetail, detail);
    show_phrase(w, kDetailName, kFirstDetailName + detail);
    draw_preview(w);
}
void drop(Ptr<Sprite>& s) {
    if (s) window_ports().remove(s.get());
    s = nullptr;
}
} // namespace

void on_graphic_options_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    enum { kHelp = 8000, kLeave = 8017 };
    constexpr double kHundredth = 0.01f, kLightRange = 181, kDarkestLight = 70;
    Game& g = game();
    TownViewState& state = town_view_state();
    switch (note) {
    case gui::Note::Button:
        if (id == kHelp) help(g, "op_grafik.txt", text_id::kGraphicSettings);
        else if (id == kLeave) ask_to_leave_program(g);
        break;
    case gui::Note::Slider: if (id == kDarkness) set_daylight(g, float(int32_t(value) * kHundredth)); break;
    case gui::Note::SliderChanged:
        if (id != kDarkness) break;
        state.darkest = truncate(int32_t(value) * kHundredth * kLightRange + kDarkestLight);
        draw_preview(w);
        break;
    case gui::Note::WindowShow: fill_graphic_options(w); break;
    case gui::Note::WindowHide:
        drop(state.preview);
        drop(state.preview_daylight);
        break;
    case gui::Note::Answer: if (id == kLeaveProgram) leave_program(g); break;
    default: break;
    }
}

// ---- sound -------------------------------------------------------------------------------------------------------------------
void fill_sound_options(gui::Window& w) {
    enum { kEffects = 1082, kMusic, kSpeech, kOwnLanguage = 8019 };
    SoundOptions options;
    Sound::copy_options(options);
    set_slider(w, kEffects, kFullVolume, int32_t(options.effects));
    set_slider(w, kMusic, kFullVolume, int32_t(options.music));
    set_slider(w, kSpeech, kFullVolume, int32_t(options.speech));
    w.press(kOwnLanguage, !options.own_language);           // the button says that people speak the language of the town
}

// ---- saving by itself --------------------------------------------------------------------------------------------------------
void on_game_options_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    enum { kHelp = 8000, kLeave = 8017, kInterval = 8023, kFewer = 8026, kCount, kMore, kReversed, kIntervalText = 8032 };
    constexpr int32_t kMinutesOffered[] = {1, 2, 5, 10, 15, 20, 25, 30, 45, 60, 120}, kUsual = 2, kMostAutosaves = 30;
    Game& g = game();
    TownViewState& state = town_view_state();
    switch (note) {
    case gui::Note::Button:
        if (id == kHelp) help(g, "op_spiel.txt", text_id::kGameSettings);
        else if (id == kLeave) ask_to_leave_program(g);
        else if (id == kFewer && state.autosaves > 1) show_number(w, kCount, --state.autosaves);
        else if (id == kMore && state.autosaves < kMostAutosaves) show_number(w, kCount, ++state.autosaves);
        else if (id == kReversed) state.scrolls_reversed = int32_t(value);
        break;
    case gui::Note::SliderChanged:
        if (id != kInterval) break;
        state.autosave_minutes = kMinutesOffered[value];
        show_count(w, kIntervalText, state.autosave_minutes, kMinutes);
        break;
    case gui::Note::WindowShow: {
        w.set_range(kInterval, 0, int32_t(std::size(kMinutesOffered)) - 1, false);
        const auto* const chosen = std::ranges::find(kMinutesOffered, state.autosave_minutes);
        const int32_t position = chosen == std::end(kMinutesOffered) ? kUsual : int32_t(chosen - kMinutesOffered);
        w.set_value(kInterval, position);
        w.follow_slider(kInterval, true);
        show_count(w, kIntervalText, kMinutesOffered[position], kMinutes);
        show_number(w, kCount, state.autosaves);
        w.press(kReversed, state.scrolls_reversed);
        for (const int32_t button : {kFewer, kMore}) w.tell(button, gui::Kind::Button, gui::Message::SetMode, int32_t(gui::PressMode::Repeat));
        break;
    }
    case gui::Note::Answer: if (id == kLeaveProgram) leave_program(g); break;
    default: break;
    }
}

// ---- the screen, on which the game rests --------------------------------------------------------------------------------------
namespace { enum { kTownName = 1039, kMoney = 1072, kLogo = 8009 }; }
void open_options_screen(gui::Window& w) {
    Game& g = game();
    ignore_decorations(w);
    g.pause();
    town_view_ports().at_end(w, TownViewPorts::Page::OptionsScreen);
    group_view_buttons(g, w, kOptionsButton, true);
    show_time(g, &w);
    show_logo(w, kLogo, &own_company(g));
    w.set_text(kTownName, g.played_city().file().name);
    show_money(g, w, kMoney);
    show_tutorial_if_running(g);
}
void end_options_screen() {
    if (!has_game()) return;
    Game& g = game();
    g.resume();
    g.money_display()->close();
}
void on_options_screen_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    Game& g = game();
    if (note == gui::Note::Answer && id == kNothingToLoad) { // back to the page before
        std::swap(g.last_page_number(g.view()), g.page_number(g.view()));
        mark_option_tabs(*g.tabs());
        close_page(g);
        window_ports().menu().show(int32_t(open_options_page(g)));
        return;
    }
    on_screen_event(g, w, id, note, value, kOptionsButton);
    if (note == gui::Note::Answer && id == kRestaurantsHaveChanged) show_time(g, nullptr);
}
} // namespace pc2::sim
