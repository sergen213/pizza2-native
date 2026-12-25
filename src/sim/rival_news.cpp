#include "sim/rival_news.h"
#include <cstdio>
#include "sim/company.h"
#include "sim/game.h"
#include "sim/messages.h"
#include "sim/person.h"
#include "sim/restaurant.h"
#include "sim/texts.h"

namespace pc2::sim {
namespace {
constexpr int32_t kNowhere = -1, kNoStatement = -1;
// The texts are numbers of phrases; the second one has room for the arguments.
template <class... A> int32_t tell(int32_t statement, MessageKind kind, int32_t view, int32_t page, Building* where, int32_t title, int32_t text, A... arguments) {
    char words[1024];
    if constexpr (sizeof...(arguments) == 0) std::snprintf(words, sizeof words, "%s", texts()[text]);
    else std::snprintf(words, sizeof words, texts()[text], arguments...);
    return game().messages().tell(statement, kind, view, page, where, false, texts()[title], words);
}
} // namespace

void suggest_warehouse() {
    constexpr int32_t kThisHint = 6;
    Messages& all = game().messages();
    if (!all.with_tag(kThisHint)) all.set_tag(tell(kNoStatement, MessageKind::Warning, 1, 11, nullptr, 1699, 1691), kThisHint);
}
void tell_no_money_for_furniture(Restaurant& r) { tell(0x29, MessageKind::Warning, 4, 7, r.building().get(), 32, 142, r.name()); }
void tell_company_lost(Company& c, bool own) {
    if (own) tell(0x2b, MessageKind::Warning, kNowhere, kNowhere, nullptr, 147, 141, c.name());
    else tell(0x31, MessageKind::Town, kNowhere, kNowhere, nullptr, 147, 141, c.name());
}
void tell_of_protection(Protection news, Company& other) {
    const int32_t text = news == Protection::Starts ? 137 : news == Protection::Ends ? 135 : 134;
    tell(kNoStatement, MessageKind::Attack, kNowhere, kNowhere, nullptr, news == Protection::Starts ? 136 : 133, text, other.name());
}
void tell_of_demand(Company& by, int32_t price) { tell(kNoStatement, MessageKind::Attack, kNowhere, kNowhere, nullptr, 1710, 1711, by.name(), price); }
void tell_of_killing(Restaurant& r, Person& employee) { tell(kNoStatement, MessageKind::Attack, 4, 2, r.building().get(), 116, 138, employee.name(), r.name()); }
} // namespace pc2::sim
