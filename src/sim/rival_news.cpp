// What competitors do, as letters to the user.
#include "sim/rival_news.h"
#include <cstdio>
#include "sim/company.h"
#include "sim/game.h"
#include "sim/messages.h"
#include "sim/person.h"
#include "sim/restaurant.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"

namespace pc2::sim {
namespace {
constexpr int32_t kNowhere = -1, kTown = 1, kRestaurant = 4;            // views, and pages in them
constexpr int32_t kStaffPage = 2, kDecoratorPage = 7, kRentPage = 11;
// The texts are numbers of phrases; the second one has room for the arguments.
template <class... A> int32_t tell(int32_t statement, MessageKind kind, int32_t view, int32_t page, Building* where, int32_t title, int32_t text,
    A... arguments) {
    char words[1024];
    if constexpr (sizeof...(arguments) == 0) std::snprintf(words, sizeof words, "%s", texts()[text]);
    else std::snprintf(words, sizeof words, texts()[text], arguments...);
    return game().messages().tell(statement, kind, view, page, where, false, texts()[title], words);
}
} // namespace

void suggest_warehouse() {
    constexpr int32_t kThisHint = 6;
    Messages& all = game().messages();
    if (!all.with_tag(kThisHint))
        all.set_tag(tell(statement::kNone, MessageKind::Warning, kTown, kRentPage, nullptr, text_id::kNoWarehouseTitle, text_id::kRentWarehouseText),
            kThisHint);
}
void tell_no_money_for_furniture(Restaurant& r) {
    tell(statement::kDecoratorHasNoMoney, MessageKind::Warning, kRestaurant, kDecoratorPage, r.building().get(), text_id::kNotEnoughMoney,
        text_id::kDecoratorHasNoMoney, r.name());
}
void tell_company_lost(Company& c, bool own) {
    const int32_t spoken = own ? statement::kCompanyLost : statement::kRivalLost;
    tell(spoken, own ? MessageKind::Warning : MessageKind::Town, kNowhere, kNowhere, nullptr, text_id::kOneCompanyLess, text_id::kCompanyIsBankrupt, c.name());
}
void tell_of_protection(Protection news, Company& other) {
    const int32_t title = news == Protection::Starts ? text_id::kProtectionBegins : text_id::kProtectionEnds;
    const int32_t text = news == Protection::Starts ? text_id::kPaysProtection : news == Protection::Ends ? text_id::kRefusesToPay : text_id::kDemandWithdrawn;
    tell(statement::kNone, MessageKind::Attack, kNowhere, kNowhere, nullptr, title, text, other.name());
}
void tell_of_demand(Company& by, int32_t price) {
    tell(statement::kNone, MessageKind::Attack, kNowhere, kNowhere, nullptr, text_id::kDemandTitle, text_id::kDemandText, by.name(), price);
}
void tell_of_killing(Restaurant& r, Person& employee) {
    tell(statement::kNone, MessageKind::Attack, kRestaurant, kStaffPage, r.building().get(), text_id::kAttack, text_id::kEmployeeKilled, employee.name(),
        r.name());
}
} // namespace pc2::sim
