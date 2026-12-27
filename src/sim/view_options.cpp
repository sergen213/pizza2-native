// The pages of the program's options.
#include "sim/game.h"
#include "sim/game_windows.h"
#include "sim/program.h"
#include "sim/sound.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/window_events.h"
#include "sim/window_ports.h"

namespace pc2::sim {
void on_sound_options_event(gui::Window&, int32_t id, gui::Note note, uint32_t value) {
    enum { kEffects = 1082, kMusic, kSpeech, kHelp = 8000, kLeave = 8017, kOwnLanguage = 8019 };
    Game& g = game();
    Sound& sound = window_ports().sound();
    const bool is_volume = id >= kEffects && id <= kSpeech;
    switch (note) {
    case gui::Note::Button:
        if (id == kHelp) show_help(g, kHelpWasRead, "op_sound.txt", texts()[text_id::kSoundSettings], nullptr);
        else if (id == kLeave) ask(g, kLeaveProgram, texts()[text_id::kAttention], texts()[text_id::kReallyQuit], kNoAnswer, nullptr, -1, false);
        else if (id == kOwnLanguage) sound.choose_language(value != 1);
        break;
    case gui::Note::SliderStart: if (is_volume) sound.begin_volume_test(Volume(id - kEffects + int32_t(Volume::Effects))); break;
    case gui::Note::SliderChanged: if (is_volume) sound.change_tested_volume(value); break;
    case gui::Note::Slider: if (is_volume) sound.end_volume_test(); break;
    case gui::Note::WindowHide:
        sound.apply_language();
        write_options();
        break;
    case gui::Note::Answer:
        if (id != kLeaveProgram) break;
        window_ports().leave_program();
        g.main_window()->notify(kLeaveProgram, gui::Note::Answer);
        break;
    default: break;
    }
}
} // namespace pc2::sim
