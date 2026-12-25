// The pages of the user's restaurants and of his recipes.
#include "views.h"
#include <filesystem>
#include <fstream>
#include "port/guest_io.h"
#include "sim/ad_campaign.h"
#include "sim/branch_views.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/missions.h"
#include "sim/person.h"
#include "sim/player.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/texts.h"
#include "sim/window_events.h"
#include "win32/internal.h"

namespace pc2::live {
using namespace sim;
using guest::to_guest;
using gui::Note;

namespace {
enum View : int32_t { kRestaurant = 4, kRecipes };
enum RestaurantPage : int32_t { kInformation = 1, kStaff, kFurnishing, kMenu, kBalance, kAdvertising, kDecorator, kManager, kExpansion, kHiring = 11 };
enum RecipePage : int32_t { kBook = 1, kCreate, kIngredientTable, kCard, kInventor, kContest, kContestRecipe, kContestIngredientTable, kSelectedRecipe = 10 };
} // namespace

class BranchViewCompare : public ViewCompare {
protected:
    // Both copies write files, so each one has a directory of its own.
    void same_pages(const std::string& what, const std::function<void()>& script) {
        CompareOptions o;
        o.ignore = {{0x57c6fc, 4}};                                 // a number that the original only keeps for its sort
        o.timeout_ms = 200'000;
        same(what, [&] {
            namespace fs = std::filesystem;
            const fs::path own = dir / (guest::ref<uint8_t>(0x48f860) == 0xe9 ? "native" : "original");
            fs::remove_all(own);
            for (const char* sub : {"save/piz", "save/menu"}) fs::create_directories(own / sub);
            win32::g_options.overlay_dir = own;
            next_words_ = 0;
            script();
            for (const auto& f : fs::recursive_directory_iterator(own)) if (f.is_regular_file()) {
                std::ifstream in(f.path(), std::ios::binary);
                const std::string bytes{std::istreambuf_iterator<char>(in), {}}, name = f.path().filename().string();
                files_ ^= std::hash<std::string>{}(name + bytes);   // in any order
            }
            record(uint32_t(files_));
        }, o);
    }
    static sim::Game& g() { return sim::game(); }
    static Company& own() { return *g().company(g().own_company()); }
    static Restaurant* restaurant(int32_t i) { return own().restaurants().at<Restaurant>(i); }
    static guest::addr build(guest::addr builder, uint32_t& number) {
        const guest::addr place = room();
        const guest::addr w = guest::call(builder, {place});
        number = guest::ref<uint32_t>(place);
        return w;
    }
    static void show_window(uint32_t number) { call(0x523d60, {number}); }

    static void open(View view, int32_t page) {
        const bool other_view = g().view() != view || !g().main_window();
        close_own_page();
        g().view() = view;
        g().page_number(view) = page;
        uint32_t number;
        if (other_view) {
            const guest::addr main = build(view == kRestaurant ? 0x41a2b0 : 0x4258c0, number);
            if (view == kRestaurant) g().main_window() = guest::ptr<gui::Window>(main);
            guest::call(view == kRestaurant ? 0x48e800 : 0x49f6e0, {main});
            g().main_window() = guest::ptr<gui::Window>(main);
            show_window(number);
        }
        const uint32_t page_window = method(view == kRestaurant ? 0x484270 : 0x484c50);
        if (other_view) {
            const guest::addr tabs = build(view == kRestaurant ? 0x40bb00 : 0x41a6d0, number);
            guest::call(view == kRestaurant ? 0x4cf690 : 0x4cfc80, {tabs});
            g().tabs() = guest::ptr<gui::Window>(tabs);
        }
        show_window(page_window);
        record_state(g().page().get());
    }
    // For texts that are used at once, and for things that stay.
    static guest::addr words(const char* s) { return text(s, 0x400 + 0x100 * (next_words_++ % 20)); }
    static guest::addr room(uint32_t i = 0) { return buffer + 0x1c00 + i * 0x40; }
    static guest::addr mouse_at(int32_t x, int32_t y) {
        guest::ref<Point>(room(1)) = {x, y};
        return room(1);
    }
    static void close_own_page() { if (g().page()) method(0x482880); }

    // What an event does with the page and the window beside it.
    static void send(Window kind, int32_t id, Note note, uint32_t value = 0, int32_t position = 0, int32_t chosen = 0) {
        gui::Window* const w = find(kind);
        record(uint32_t(id));
        record(uint32_t(note));
        if (!w) { record(0xdead); return; }
        g().dialog_position() = position;
        g().dialog_value() = chosen;
        guest::call(w->handler, {to_guest(w), uint32_t(id), uint32_t(note), value});
        record_state(find(kind));
        record_state(g().main_window().get());
    }
    static void click(Window kind, int32_t id, uint32_t value = 1) { send(kind, id, Note::Button, value); }
    static void answer(Window kind, int32_t id, uint32_t value = 1, int32_t position = 0, int32_t chosen = 0) { send(kind, id, Note::Answer, value, position, chosen); }
    // Everything that the user can do in the page: only with elements that he can see.
    static void every_click(Window kind, const std::function<void()>& open_again) {
        gui::Window* w = find(kind);
        record(w != nullptr);
        if (!w) return;
        for (const Event& e : every_event(*w)) {
            if (!(w = find(kind))) {
                open_again();
                if (!(w = find(kind))) return;
            }
            const gui::Element* const element = e.id == gui::Window::kNoElement ? nullptr : w->find(e.id);
            if (element ? !element->visible : e.id != gui::Window::kNoElement) continue;
            if (!is_used(e.note)) continue;
            send(kind, e.id, e.note, e.value);
        }
    }
    static bool is_used(Note n) { return n != Note::Timer && n != Note::MouseMove && n != Note::User; }
    static void answer_with_text(Window kind, int32_t id, const char* s) { answer(kind, id, words(s)); }
    // The user answers the next question that a page waits for. In the script only: the window system does nothing then.
    static void next_answer(Window kind, int32_t id, int32_t position = 1) {
        static Window waits;
        static int32_t gives, at;
        waits = kind, gives = id, at = position;
        replace(0x525a10, [](guest::Call& c) {
            gui::Window* const w = find(waits);
            g().dialog_position() = at;
            guest::call(w->handler, {to_guest(w), uint32_t(gives), uint32_t(Note::Answer), 1});
            c.r.eax = 0;
        }, 4);
    }
    static Recipe* recipe(int32_t i) { return own().recipes().at<Recipe>(i); }
private:
    size_t files_ = 0;
    static inline uint32_t next_words_;
};

// ---- a restaurant ------------------------------------------------------------------------------------------------------------
TEST_F(BranchViewCompare, Expansion) {
    start("third-quarter.piz");
    const auto again = [] { open(kRestaurant, kExpansion); };
    same_pages("extension", [&] {
        method(0x48cbb0);
        for (int32_t i = 0; i < own().restaurants().count; ++i) {
            g().shown_restaurant() = restaurant(i);
            again();
            answer(Window::BranchExpansion, kDayHasPassed);
            answer(Window::BranchExpansion, kHourHasPassed);
        }
        every_click(Window::BranchExpansion, again);
        for (const double money : {0.0, 1e6}) for (const uint8_t bought : {uint8_t(0), uint8_t(1)}) for (int32_t size = 0; size < 3; ++size) {
            Restaurant& r = *g().shown_restaurant();
            own().money() = money;
            r.bought() = bought;
            r.size() = size;
            again();
            click(Window::BranchExpansion, 1053);
            click(Window::BranchExpansion, 1054);
            every_click(Window::BranchExpansion, again);
        }
        for (const int32_t id : {-1, 0, 1, 2, 77}) answer(Window::BranchExpansion, kRestaurantChosen, uint32_t(id));
    });
}
TEST_F(BranchViewCompare, Balance) {
    start("third-quarter.piz");
    const auto again = [] { open(kRestaurant, kBalance); };
    same_pages("balance", [&] {
        method(0x48cbb0);
        for (int32_t i = 0; i < own().restaurants().count; ++i) {
            g().shown_restaurant() = restaurant(i);
            again();
            every_click(Window::BranchBalance, again);
            for (const int32_t news : {int32_t(kMoneyHasChanged), int32_t(kDayHasPassed), int32_t(kHourHasPassed)}) answer(Window::BranchBalance, news);
        }
        for (const int32_t id : {-1, 0, 1, 2, 77}) answer(Window::BranchBalance, kRestaurantChosen, uint32_t(id));
    });
}
TEST_F(BranchViewCompare, Information) {
    start("third-quarter.piz");
    const auto again = [] { open(kRestaurant, kInformation); };
    same_pages("information", [&] {
        method(0x48cbb0);
        for (int32_t i = 0; i < own().restaurants().count; ++i) {
            g().shown_restaurant() = restaurant(i);
            again();
            answer(Window::BranchInformation, kGuestsHaveChanged);
        }
        every_click(Window::BranchInformation, again);
        answer_with_text(Window::BranchInformation, kRestaurantRenamed, "Trattoria");
        answer(Window::BranchInformation, kNameHasChanged);
        for (const int32_t id : {-1, 0, 1, 2, 77}) answer(Window::BranchInformation, kRestaurantChosen, uint32_t(id));
        g().clock().days = 0;                                       // nothing to draw yet
        again();
        g().clock().days = 80;
        for (const uint8_t bought : {uint8_t(1), uint8_t(0)}) {     // sold, and given back
            g().shown_restaurant() = restaurant(0);
            if (!restaurant(0)) break;
            restaurant(0)->bought() = bought;
            again();
            click(Window::BranchInformation, 1103);
            answer(Window::BranchInformation, kRestaurantGivenUp);
        }
    });
}
TEST_F(BranchViewCompare, Furnishing) {
    start("staff-and-chair.piz");
    const auto again = [] { open(kRestaurant, kFurnishing); };
    same_pages("furnishing", [&] {
        method(0x48cbb0);
        again();
        every_click(Window::BranchFurnishing, again);
        for (const double money : {0.0, 1e6}) {
            own().money() = money;
            for (int32_t i = 0; i < 9; ++i) {
                answer(Window::BranchFurnishing, kMusicChosen, 1, i, i);
                answer(Window::BranchFurnishing, kColourChosen, 1, i, i);
                answer(Window::BranchFurnishing, kLayFloor, 1, i, i);
                answer(Window::BranchFurnishing, kChangeRoomStyle, 1, i, i);
            }
            every_click(Window::BranchFurnishing, again);
        }
        for (const int32_t id : {-1, 0, 1, 2, 77}) answer(Window::BranchFurnishing, kRestaurantChosen, uint32_t(id));
        answer(Window::BranchFurnishing, kFurnishingEnds);
    });
}
TEST_F(BranchViewCompare, Decorator) {
    start("staff-and-chair.piz");
    const auto again = [] { open(kRestaurant, kDecorator); };
    same_pages("decorator", [&] {
        method(0x48cbb0);
        again();
        every_click(Window::BranchDecorator, again);
        for (const double money : {0.0, 1e6}) {
            own().money() = money;
            again();
            for (int32_t i = 0; i < 9; ++i) {
                answer(Window::BranchDecorator, kColourChosen, 1, i, i);
                answer(Window::BranchDecorator, kStyleChosen, 1, i % 4, i % 4);
                answer(Window::BranchDecorator, kOvensChosen, 1, i % 3, i % 3);
            }
            every_click(Window::BranchDecorator, again);
        }
        for (const int32_t id : {-1, 0, 1, 2, 77}) answer(Window::BranchDecorator, kRestaurantChosen, uint32_t(id));
    });
}
TEST_F(BranchViewCompare, Manager) {
    start("third-quarter.piz");
    const auto again = [] { open(kRestaurant, kManager); };
    same_pages("manager", [&] {
        method(0x48cbb0);
        for (int32_t i = 0; i < own().restaurants().count; ++i) {
            g().shown_restaurant() = restaurant(i);
            again();
            every_click(Window::BranchManager, again);
            Ptr<Employee>& manager = restaurant(i)->manager();
            manager = manager ? nullptr : g().staff().at<Employee>(0);
            again();
            every_click(Window::BranchManager, again);
        }
        for (const int32_t id : {-1, 0, 1, 2, 77}) answer(Window::BranchManager, kRestaurantChosen, uint32_t(id));
    });
}
TEST_F(BranchViewCompare, Staff) {
    start("third-quarter.piz");
    const auto again = [] { open(kRestaurant, kStaff); };
    same_pages("staff", [&] {
        method(0x48cbb0);
        for (int32_t i = 0; i < own().restaurants().count; ++i) {
            g().shown_restaurant() = restaurant(i);
            again();
            record(uint32_t(restaurant(i)->count_staff(-1)));
            every_click(Window::BranchStaff, again);
        }
        for (const double money : {0.0, 1e6}) {
            own().money() = money;
            for (int32_t i = 0; i < 4; ++i) {
                for (const int32_t course : {int32_t(kSkillCourse), int32_t(kSpeedCourse), int32_t(kTreatment)}) answer(Window::BranchStaff, course);
                for (const int32_t button : {1152, 1155, 1156, 1157, 1104}) click(Window::BranchStaff, button);
            }
        }
        for (const int32_t id : {-1, 0, 1, 2, 77}) answer(Window::BranchStaff, kRestaurantChosen, uint32_t(id));
        for (const int32_t news : {int32_t(kStaffHasChanged), int32_t(kHourHasPassed)}) answer(Window::BranchStaff, news);
        Restaurant& r = *restaurant(0);
        g().shown_restaurant() = &r;
        again();
        for (int32_t i = 0, n = r.count_staff(-1); i < n; ++i) {    // to the last one
            answer(Window::BranchStaff, kDismissEmployee);
            if (i % 5 == 0 || i >= n - 9) every_click(Window::BranchStaff, again);
        }
        every_click(Window::BranchStaff, again);
        for (int32_t i = 0; i < g().people().count; i += 9) {       // somebody was chosen
            Person* const p = g().person(i);
            if (!p || p->employee() <= 0) continue;
            g().shown_person() = p;
            guest::call(0x493110, {to_guest(g().page().get()), 0, 1});
            const Employee* const e = g().staff().at<Employee>(p->employee());
            if (e && p->hired_by() == own().number()) guest::call(0x493110, {to_guest(g().page().get()), 1, 1});
            record_state(g().page().get());
        }
    });
}
TEST_F(BranchViewCompare, Hiring) {
    start("third-quarter.piz");
    const auto again = [] { open(kRestaurant, kHiring); };
    same_pages("hiring", [&] {
        method(0x48cbb0);
        for (int32_t level = 0; level < 5; ++level) {
            g().played_city().headquarters_level()[own().number()] = level;
            again();
            for (const int32_t trade : {8104, 8100, 8101, 8102, 8103, 8104}) {
                click(Window::HireStaff, trade);
                for (const int32_t button : {1120, 1121, 1121, 8040, 8039, 1166}) click(Window::HireStaff, button);
            }
        }
        every_click(Window::HireStaff, again);
        click(Window::HireStaff, 8104);
        for (int i = 0; i < 40; ++i) click(Window::HireStaff, 8040);    // until no guard is left
        for (const int32_t trade : {8100, 8102, 8103, 8101}) for (int i = 0; i < 40; ++i) {
            click(Window::HireStaff, trade);
            send(Window::HireStaff, 8021, Note::Slider, uint32_t(i % 8));
            click(Window::HireStaff, 1166);
        }
        for (const int32_t id : {-1, 0, 1, 2, 77}) answer(Window::HireStaff, kRestaurantChosen, uint32_t(id));
        for (const int32_t id : {0, 1, 2, 77}) answer(Window::HireStaff, kHiringRestaurantChosen, 1, 0, id);
        for (int32_t i = 0; i < g().people().count; i += 13) {          // somebody who looks for work was chosen
            Person* const p = g().person(i);
            if (!p || p->employee() <= 0 || p->hired_by() != -1) continue;
            g().shown_person() = p;
            guest::call(0x4951f0, {to_guest(find(Window::HireStaff)), 1});
            record_state(find(Window::HireStaff));
        }
    });
}
TEST_F(BranchViewCompare, HiringInTheTown) {
    start("third-quarter.piz");
    same_pages("hiring in the town", [] {
        g().view() = 1;
        g().shown_restaurant() = nullptr;
        uint32_t number;
        const auto again = [&number] {
            const guest::addr w = build(0x415620, number);
            guest::call(0x4951f0, {w, 0});
            g().page() = guest::ptr<gui::Window>(w);
            show_window(number);
        };
        again();
        every_click(Window::HireStaff, again);
    });
}
TEST_F(BranchViewCompare, Menu) {
    start("third-quarter.piz");
    const auto again = [] { open(kRestaurant, kMenu); };
    same_pages("menu of a restaurant", [&] {
        method(0x48cbb0);
        for (int32_t i = 0; i < own().restaurants().count; ++i) {
            g().shown_restaurant() = restaurant(i);
            again();
            every_click(Window::BranchMenu, again);
        }
        for (int32_t i = 0; i < own().recipes().count; ++i) {
            answer(Window::BranchMenu, kRecipeChosen, 1, i, i);
            answer(Window::BranchMenu, kSelectRecipe, to_guest(recipe(i)));
        }
        for (const int32_t news : {int32_t(kPricesHaveChanged), int32_t(kMenuHasChanged)}) answer(Window::BranchMenu, news);
        for (const int32_t id : {-1, 0, 1, 2, 77}) answer(Window::BranchMenu, kRestaurantChosen, uint32_t(id));
        const auto put = [](int32_t i, bool on) { guest::thiscall(0x4e3460, to_guest(&own()), {to_guest(recipe(i)), on}); };
        for (int32_t i = 0; i < own().recipes().count; ++i) put(i, true);   // many, one and none
        again();
        every_click(Window::BranchMenu, again);
        for (int32_t i = 1; i < own().recipes().count; ++i) put(i, false);
        again();
        every_click(Window::BranchMenu, again);
        put(0, false);
        again();
        every_click(Window::BranchMenu, again);
    });
}
TEST_F(BranchViewCompare, Advertising) {
    start("third-quarter.piz");
    const auto again = [] { open(kRestaurant, kAdvertising); };
    same_pages("advertising", [&] {
        method(0x48cbb0);
        for (int32_t i = 0; i < own().restaurants().count; ++i) {
            g().shown_restaurant() = restaurant(i);
            again();
            every_click(Window::BranchAdvertising, again);
            for (const double money : {0.0, 1e6}) {
                own().money() = money;
                for (int32_t k = 0; k < 90; k += 11) {
                    answer(Window::BranchAdvertising, kSloganChosen, 1, k, k);
                    answer(Window::BranchAdvertising, kAdvertisedIngredientChosen, 1, k, k);
                }
                for (int32_t c = 0; c < kCompanies; ++c) answer(Window::BranchAdvertising, kComparedRivalChosen, 1, c, c);
                every_click(Window::BranchAdvertising, again);
            }
        }
        for (const int32_t id : {-1, 0, 1, 2, 77}) answer(Window::BranchAdvertising, kRestaurantChosen, uint32_t(id));
    });
}

// ---- the recipes ---------------------------------------------------------------------------------------------------------------
TEST_F(BranchViewCompare, RecipeBook) {
    start("own-recipe.piz");
    const auto again = [] { open(kRecipes, kBook); };
    constexpr Window kPage = Window::RecipeBook;
    same_pages("book of recipes", [&] {
        again();
        every_click(kPage, again);
        answer(kPage, kRecipeFileChosen, 1, 0);                     // no files yet
        for (int32_t i = 0; i < 3; ++i) {
            click(kPage, 1121 + i);
            answer(kPage, kSaveRecipe);
            click(kPage, 1108);                                     // it exists now
        }
        click(kPage, 1107);
        for (const int32_t file : {0, 1, -1, 99}) answer(kPage, kRecipeFileChosen, 1, file);
        std::strcpy(recipe(0)->name(), "Another name");
        answer(kPage, kRecipeFileChosen, 1, 0);
        answer(kPage, kRecipeFileChosen, 1, 1);
        answer(kPage, kRecipeLoaded);
        for (const int32_t news : {int32_t(kShowRecipe), int32_t(kMoneyHasChanged), int32_t(kClickNewRecipe), int32_t(kClickAddRecipe)}) answer(kPage, news);
        every_click(kPage, again);
        for (const int32_t reply : {int32_t(kKeepUsedRecipe), int32_t(kDeleteUsedRecipe)}) for (int i = 0; i < 4 && own().recipes().count > 1; ++i) {
            next_answer(kPage, reply);
            answer(kPage, kDeleteRecipe, 1, 1);
        }
        next_answer(kPage, kDeleteUsedRecipe, 0);
        answer(kPage, kDeleteRecipe, 1, 1);
        answer(kPage, kDeleteRecipe, 1, 0);
    });
}
TEST_F(BranchViewCompare, RecipeBookOfOthers) {
    start("third-quarter.piz");
    const auto again = [] { open(kRecipes, kBook); };
    constexpr Window kPage = Window::RecipeBook;
    same_pages("many recipes", [&] {
        g().shown_recipe() = nullptr;
        again();
        every_click(kPage, again);
        restaurant(0)->own_pizza() = recipe(1);                     // is special there
        while (own().recipes().count > 1) {
            next_answer(kPage, kDeleteUsedRecipe);
            answer(kPage, kDeleteRecipe, 1, 1);
            if (own().recipes().count % 4 == 0) every_click(kPage, again);
        }
        g().shown_recipe() = nullptr;
        own().recipes().remove(0);                                  // no recipe at all
        guest::call(0x4983f0, {to_guest(find(kPage))});
        record_state(find(kPage));
    });
}
TEST_F(BranchViewCompare, CreateRecipe) {
    start("own-recipe.piz");
    const auto again = [] { open(kRecipes, kCreate); };
    constexpr Window kPage = Window::CreateRecipe;
    same_pages("new recipe", [&] {
        const guest::addr mouse = mouse_at(300, 250);
        again();
        every_click(kPage, again);
        const auto place = [&](int32_t kind, int32_t piece) {
            click(kPage, kind);
            click(kPage, piece);
            for (const int32_t cut : {int32_t(kCutFiner), int32_t(kCutFiner), int32_t(kCutFiner), int32_t(kCutFiner), int32_t(kCutCoarser)}) answer(kPage, cut);
            answer(kPage, kPlaceIngredient, mouse);
        };
        for (const int32_t kind : {1259, 1260, 1073, 1075, 1077, 1076}) for (const int32_t piece : {1261, 1264, 1272}) place(kind, piece);
        for (int i = 0; i < 4; ++i) answer(kPage, kTakeBackTopping);
        for (int i = 0; i < 2; ++i) answer(kPage, kRepeatTopping);
        place(1259, 1262);
        for (int i = 0; i < 60; ++i) answer(kPage, i < 30 ? kTakeBackTopping : kRepeatTopping);
        answer(kPage, kDropIngredient);
        click(kPage, 1287);
        answer(kPage, kSaveRecipe);
        click(kPage, 1287);
        click(kPage, 1256);
        answer_with_text(kPage, kRecipeNamed, "My own pizza");
        answer_with_text(kPage, kRecipeNamed, recipe(0)->name());
        answer(kPage, kAskRecipeName);
        for (int i = 0; i < 3; ++i) {
            click(kPage, 1288);                                     // new ones, with different names
            place(1260, 1261);
            answer(kPage, kClickNewRecipe);
        }
        answer(kPage, kClearPizza);
        answer(kPage, kShowRecipe);
        every_click(kPage, again);
        int32_t& step = g().player(0)->tasks()->tutorial_step();    // the tutorial waits for a recipe
        for (int i = 0; i < 2; ++i) {
            step = 6;
            click(kPage, 1287);
            for (int k = 0; k < 2; ++k) place(1260, 1261 + k);
            click(kPage, 1287);
            answer(kPage, kSaveRecipe);
            for (int32_t r = 0; r < own().recipes().count; ++r) recipe(r)->on_menu() = 1;
        }
    });
}
TEST_F(BranchViewCompare, IngredientsOfARecipe) {
    start("third-quarter.piz");
    const auto again = [] { open(kRecipes, kIngredientTable); };
    constexpr Window kPage = Window::ContestIngredients;
    same_pages("ingredients", [&] {
        g().shown_recipe() = nullptr;
        for (int32_t i = 0; i < own().recipes().count; ++i) {
            g().shown_recipe() = recipe(i);
            open(kRecipes, kBook);
            g().main_window()->notify(kShowRecipe, Note::Answer, uint32_t(i));
            again();
            if (i % 4 == 0) every_click(kPage, again);
        }
        while (own().recipes().count > 2) {
            next_answer(kPage, own().recipes().count % 3 ? kDeleteUsedRecipe : kKeepUsedRecipe);
            const int32_t count = own().recipes().count;
            answer(kPage, kDeleteRecipe, 1, 1);
            if (own().recipes().count == count) {
                next_answer(kPage, kDeleteUsedRecipe);
                answer(kPage, kDeleteRecipe, 1, 1);
            }
            if (own().recipes().count == count) break;
        }
        guest::ref<Ptr<Recipe>>(0x57cda0)->clear_toppings();        // nothing on it
        answer(kPage, kShowRecipe);
        every_click(kPage, again);
        g().page_number(kRecipes) = kSelectedRecipe;
        answer(kPage, kShowRecipe);
    });
}
TEST_F(BranchViewCompare, MenuCard) {
    start("third-quarter.piz");
    const auto again = [] { open(kRecipes, kCard); };
    constexpr Window kPage = Window::MenuCard;
    same_pages("menu", [&] {
        g().shown_recipe() = nullptr;
        again();
        every_click(kPage, again);
        click(kPage, 1107);                                         // no files yet
        answer(kPage, kMenuFileChosen, 1, 0);
        answer(kPage, kLoadMenu);
        answer_with_text(kPage, kMenuNamed, "First");
        answer(kPage, kSaveMenu);
        answer_with_text(kPage, kMenuNamed, "First");
        for (int i = 0; i < 25; ++i) {                              // everything on the menu
            click(kPage, 1283);
            const List* const choices = g().dialog_list().get();
            answer(kPage, kRecipeChosen, 1, 0, choices && choices->count ? int32_t(choices->at<ListEntry>(0)->value) : 0);
        }
        every_click(kPage, again);
        g().player(0)->tasks()->tutorial_step() = 7;
        answer(kPage, kRecipeChosen, 1, 0, 1);
        answer(kPage, kClickLoadMenu);
        answer(kPage, kMenuFileChosen, 1, 0);
        answer(kPage, kLoadMenu);
        std::strcpy(recipe(0)->name(), "Another name");
        answer(kPage, kLoadMenu);
        for (const int32_t position : {-1, 0, 1}) answer(kPage, kRecipeTakenOff, 1, position);
        for (const int32_t news : {int32_t(kShowRecipe), int32_t(kClickNewRecipe), int32_t(kClickAddRecipe)}) answer(kPage, news);
        every_click(kPage, again);
        for (int i = 0; i < 40 && guest::thiscall(0x4ddde0, to_guest(&own())) > 0; ++i) {
            click(kPage, 1284);
            answer(kPage, kTakeOffMenu);
            if (i % 5 == 0) every_click(kPage, again);
        }
        again();
        every_click(kPage, again);
        while (own().recipes().count) own().recipes().remove(0);
        g().shown_recipe() = nullptr;
        click(kPage, 1283);                                         // no recipe at all
    });
}
TEST_F(BranchViewCompare, InventedRecipes) {
    start("third-quarter.piz");
    const auto again = [] { open(kRecipes, kInventor); };
    constexpr Window kPage = Window::AutomaticRecipes;
    same_pages("cook", [&] {
        for (int32_t level = 0; level < 5; ++level) {
            g().played_city().headquarters_level()[g().own_player_company()] = level;
            again();
        }
        every_click(kPage, again);
        for (int32_t precision = 0; precision < 3; ++precision) for (const int32_t group : {1115, 1116, 1117, 1118, 1119, 1120, 1121, 1284}) {
            click(kPage, 1078 + precision);
            click(kPage, group);
            guest::call(0x54f0d5, {uint32_t(group + precision)});   // the seed
            answer(kPage, kInventRecipe);
        }
        answer(kPage, kShowRecipe);
    });
}
TEST_F(BranchViewCompare, Contest) {
    start("third-quarter.piz");
    same_pages("contest", [] {
        const auto enter = [](int32_t companies) {
            for (int32_t c = 0; c < kCompanies; ++c) if (Company* const company = g().company_or_none(c)) {
                company->contest_entry() = c < companies ? 0 : -1;
                if (company->contest_recipe()) continue;
                auto* const r = static_cast<Recipe*>(guest::ptr(guest::call(0x54e221, {Recipe::kBytes})));
                guest::thiscall(0x50fc20, to_guest(r), {0, 0});
                company->contest_recipe() = r;
            }
        };
        City& city = g().played_city();
        const guest::addr mouse = mouse_at(300, 250);
        for (const int32_t companies : {6, 3}) for (const int32_t hours : {24, 7, 0}) {
            enter(companies);
            city.contest_hours() = hours;
            city.contest_duration() = 48;
            city.contest_group() = hours % 8;
            g().shown_recipe() = recipe(0);
            close_own_page();
            g().view() = 1;                                         // the window with the pizza is made anew
            const auto open_task = [] { open(kRecipes, kContest); };
            open_task();
            every_click(Window::ContestTask, open_task);
            answer(Window::ContestTask, kHourHasPassed);

            const auto open_recipe = [] { open(kRecipes, kContestRecipe); };
            open_recipe();
            every_click(Window::CreateContestRecipe, open_recipe);
            enter(companies);
            open_recipe();
            for (const int32_t kind : {1259, 1260, 1073, 1075, 1077, 1076}) for (const int32_t piece : {1261, 1264}) {
                click(Window::CreateContestRecipe, kind);
                click(Window::CreateContestRecipe, piece);
                answer(Window::CreateContestRecipe, kCutFiner);
                answer(Window::CreateContestRecipe, kPlaceIngredient, mouse);
            }
            for (int i = 0; i < 3; ++i) answer(Window::CreateContestRecipe, kTakeBackTopping);
            answer(Window::CreateContestRecipe, kRepeatTopping);

            const auto open_table = [] { open(kRecipes, kContestIngredientTable); };
            open_table();
            every_click(Window::RecipeIngredients, open_table);
            open_recipe();
            answer(Window::CreateContestRecipe, kClearPizza);
            answer(Window::CreateContestRecipe, kShowRecipe);
            open_table();
            every_click(Window::RecipeIngredients, open_table);
        }
    });
}
TEST_F(BranchViewCompare, PizzaEditor) {
    start("own-recipe.piz");
    constexpr Window kWindow = Window::PizzaEditor;
    same_pages("window of the pizza", [] {
        const auto again = [] { open(kRecipes, kCreate); };
        g().shown_recipe() = nullptr;
        again();
        every_click(kWindow, again);
        for (const int32_t piece : {1261, 1262}) {                  // with an ingredient on the mouse
            click(Window::CreateRecipe, piece);
            every_click(kWindow, again);
        }
        for (int32_t i = -1; i < own().recipes().count; ++i) {
            answer(kWindow, kShowRecipe, uint32_t(i));
            if (i >= 0) answer(kWindow, kEditedRecipeChosen, 1, i);
            answer(kWindow, kNameHasChanged);
        }
        for (int32_t n = 57; n <= 64; ++n) answer(kWindow, sim::answer(n));
        for (const int32_t news : {int32_t(kRestaurantsHaveChanged), int32_t(kHourHasPassed), int32_t(kTabsHaveChanged)}) answer(kWindow, news);
        g().shown_recipe() = nullptr;
        answer(kWindow, kNameHasChanged);
        for (const int32_t page : {1, 2, 3, 4, 5, 10}) {
            const auto open_page = [page] { g().shown_recipe() = recipe(0); open(kRecipes, page); };
            open_page();
            every_click(kWindow, open_page);
        }
        recipe(0)->clear_toppings();
        again();
        answer(kWindow, kShowRecipe, 0);
        click(kWindow, 1070);
        for (int i = 0; i < 3; ++i) {                               // without restaurants
            while (own().restaurants().count) own().restaurants().remove(0);
            close_own_page();
            g().shown_restaurant() = nullptr;
            g().view() = 1;
            again();
        }
    });
}

// ---- parts --------------------------------------------------------------------------------------------------------------------------
TEST_F(BranchViewCompare, SavedViews) {
    start("third-quarter.piz");
    on_guest([] {
        replace(Stream::kWrite, Stream::write, 8);
        replace(Stream::kRead, Stream::read, 8);
    });
    same("saved views", [] {
        constexpr guest::addr kSave[] = {0x4900c0, 0x4919d0, 0x492250, 0x498130, 0x499590, 0x49ad00, 0x49b490}, kLoad[] = {0x4900a0, 0x4919b0, 0x492230, 0x498100, 0x499570, 0x49acd0, 0x49b460};
        Stream::bytes.clear();
        Stream::read_at = 0;
        const guest::addr stream = room();
        for (const guest::addr f : kSave) guest::call(f, {stream});
        const std::vector<uint8_t> saved = Stream::bytes;
        for (const uint8_t b : saved) record(b);
        for (uint8_t& b : Stream::bytes) b ^= 1;
        for (const guest::addr f : kLoad) guest::call(f, {stream});
        Stream::bytes.clear();
        for (const guest::addr f : kSave) guest::call(f, {stream});
        for (const uint8_t b : Stream::bytes) record(b);
    });
}
TEST_F(BranchViewCompare, Parts) {
    start("third-quarter.piz");
    same_pages("parts", [] {
        open(kRestaurant, kInformation);
        const auto& v = branch_views();
        const guest::addr w = to_guest(g().page().get()), shows = room();
        for (int32_t mask = 0; mask < 16; ++mask) for (int32_t r = -1; r < own().restaurants().count; ++r) {
            for (int32_t i = 0; i < 4; ++i) guest::ref<int32_t>(shows + uint32_t(i) * 4) = mask >> i & 1;
            guest::call(0x4919f0, {w, 1261, to_guest(v.information.font.get()), to_guest(r < 0 ? nullptr : restaurant(r)), shows});
        }
        for (int32_t c = 0; c < kCompanies; ++c) for (int32_t r = -1; r < own().restaurants().count; ++r) guest::call(0x491c80, {w, 1065, uint32_t(c), to_guest(r < 0 ? nullptr : restaurant(r))});
        record_state(g().page().get());
        const guest::addr made = to_guest(static_cast<Recipe*>(guest::ptr(guest::call(0x54e221, {Recipe::kBytes}))));
        guest::thiscall(0x50fc20, made, {0, 0});
        for (int i = 0; i < 4; ++i) {                               // free, taken, and with a number
            guest::call(0x499f30, {uint32_t(g().own_company()), made, i == 0 ? words("Free") : to_guest(recipe(0)->name())});
            for (const char* c = guest::ref<Recipe>(made).name(); *c; ++c) record(uint32_t(*c));
            if (i < own().recipes().count) std::strcpy(recipe(i)->name(), guest::ref<Recipe>(made).name());
        }
        g().shown_recipe() = recipe(0);
        guest::ref<Ptr<Recipe>>(0x57cda0) = recipe(0);
        guest::call(0x49f190, {to_guest(recipe(1))});
        guest::call(0x49f190, {to_guest(recipe(0))});
    });
}
} // namespace pc2::live
