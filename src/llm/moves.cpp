#include "llm/moves.h"
#include <algorithm>
#include <cmath>
#include <format>
#include <iterator>
#include <optional>
#include <span>

namespace pc2::llm {
using sim::MindView;
using sim::Move;
using Kind = Move::Kind;
namespace {
enum : unsigned { Own = 1, OwnOrAll = 2, Foreign = 4, Site = 8, Style = 16, Grade = 32, Percent = 64, Guests = 128, Money = 256, Hours = 512, Crime = 1024, Posters = 2048 };
struct Tool { const char *name, *does; unsigned parameters; };
constexpr Tool kTools[] = {                     // in the order of Move::Kind
    {"open_restaurant", "Buy or rent a site and open a furnished restaurant there.", Site},
    {"close_restaurant", "Give up a restaurant for good.", Own},
    {"enlarge_restaurant", "Make a restaurant bigger.", Own},
    {"furnish_restaurant", "Replace all furniture of a restaurant, for 15000 to 40000. Leave out style and grade for what suits most guests.", Own | Style | Grade},
    {"set_prices", "Set the profit on each pizza in percent of the usual one. 100 is the usual one. Possible once a day.", OwnOrAll | Percent},
    {"invent_recipe", "Create a new pizza that a group of guests likes, for the menu of all your restaurants.", OwnOrAll | Guests},
    {"advertise", "Set how much money is spent every day on advertising; 0 stops it.", OwnOrAll | Money},
    {"put_up_posters", "Posters on walls near a restaurant bring guests; each costs 3500 a day. Give the number wanted altogether; 0 removes them.", Own | Posters},
    {"build_headquarters", "Build the headquarters, or its next level.", 0},
    {"hire_gangster", "Hire one more gangster for sabotage.", 0},
    {"train_gangsters", "Make all gangsters better.", 0},
    {"build_police_station", "Keep criminals away from your restaurants.", 0},
    {"bribe_mayor", "Pay the mayor every day; 0 stops it.", Money},
    {"sabotage", "Attack a restaurant of another company with your gangsters.", Foreign | Crime},
    {"wait", "Do nothing for some hours. You are asked again every two hours anyway.", Hours},
};
static_assert(std::size(kTools) == size_t(Move::kKinds));
constexpr const char* kCrimes[] = {"inspection", "punk", "graffiti", "cockroaches", "woodworms", "rats", "stink_bomb", "extortion", "kidnapping", "destroy_restaurant", "destroy_headquarters"};
static_assert(std::size(kCrimes) == size_t(Move::kSabotages));
constexpr int32_t kHoursOfTalk = 2;
constexpr const char* kGrades[] = {"cheap", "normal", "expensive"};
static_assert(std::size(kGrades) == size_t(Move::kMostGrade) + 1);

const Tool& tool_of(Kind k) { return kTools[int(k)]; }

Json one_of(const auto& things, auto name) {
    Json names = Json::array();
    for (const auto& t : things) names.push_back(name(t));
    return {{"type", "string"}, {"enum", std::move(names)}};
}
Json names_of(const std::vector<MindView::Kind>& kinds) { return one_of(kinds, [](const MindView::Kind& k) { return k.name; }); }
Json number(const char* what) { return {{"type", "integer"}, {"description", what}}; }
Json number(int least, int most) { return {{"type", "integer"}, {"minimum", least}, {"maximum", most}}; }

int most_money(Kind k) { return k == Kind::BribeMayor ? Move::kMostForMayor : Move::kMostForCompany; }

// `required` gets the names of those that cannot be left out.
Json properties(unsigned p, int money, const MindView& v, Json& required) {
    Json out = Json::object();
    const auto add = [&](const char* name, Json what, bool needed = true) { out[name] = std::move(what); if (needed) required.push_back(name); };
    if (p & Own) add("restaurant", number("number of one of yours"));
    if (p & OwnOrAll) add("restaurant", number("number of one of yours; leave out for all"), false);
    if (p & Foreign) add("restaurant", number("number of one of another company"));
    if (p & Site) add("site", number("number of a site for sale"));
    if (p & Style && !v.styles.empty()) add("style", names_of(v.styles), false);
    if (p & Grade) add("grade", one_of(kGrades, [](const char* n) { return n; }), false);
    if (p & Percent) add("percent", number(Move::kLeastPercent, Move::kMostPercent));
    if (p & Guests && !v.guests.empty()) add("guests", names_of(v.guests), false);
    if (p & Money) add("money", number(0, money));
    if (p & Posters) add("posters", number(0, Move::kMostPosters));
    if (p & Hours) add("hours", number(1, Move::kMostHours));
    if (p & Crime) add("kind", one_of(kCrimes, [](const char* n) { return n; }));
    return out;
}
Json function(const char* name, const char* does, Json parameters, Json required) {
    Json schema = {{"type", "object"}, {"properties", std::move(parameters)}};
    if (!required.empty()) schema["required"] = std::move(required);
    return {{"type", "function"}, {"function", {{"name", name}, {"description", does}, {"parameters", std::move(schema)}}}};
}

// ---- reading ----
bool same_word(std::string_view a, std::string_view b) { // models change capitals, blanks and the underscore
    const auto next = [](std::string_view s, size_t& i) { while (i < s.size() && (s[i] == ' ' || s[i] == '_' || s[i] == '-')) ++i; return i < s.size() ? s[i++] : '\0'; };
    const auto low = [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; };
    for (size_t i = 0, k = 0;;) {
        const char x = next(a, i), y = next(b, k);
        if (low(x) != low(y)) return false;
        if (!x) return true;
    }
}
std::optional<int32_t> whole_number(const Json& v) { // also 3.0 and "3"
    double d;
    if (v.is_number()) d = v.get<double>();
    else if (const auto* s = v.get_ptr<const std::string*>()) {
        const Json inner = Json::parse(*s, nullptr, false);
        if (!inner.is_number()) return {};
        d = inner.get<double>();
    } else return {};
    if (d != std::trunc(d) || std::abs(d) > 2e9) return {};
    return int32_t(d);
}
std::string shown(const Json& v) { return one_line(v.dump(-1, ' ', false, Json::error_handler_t::replace), 40); }

struct Arguments {
    const Json& all;
    std::string error, text;                    // of the first mistake; what was understood

    const Json* find(const char* name) const {
        const auto it = all.is_object() ? all.find(name) : all.end();
        return all.is_object() && it != all.end() && !it->is_null() ? &*it : nullptr;
    }
    void wrong(std::string why) { if (error.empty()) error = std::move(why); }
    bool number(const char* name, int32_t& out, bool needed) {
        const Json* v = find(name);
        if (!v) { if (needed) wrong(std::format("{} is missing", name)); return false; }
        const auto n = whole_number(*v);
        if (!n) { wrong(std::format("{} must be a whole number, not {}", name, shown(*v))); return false; }
        out = *n;
        text += std::format(" {}={}", name, out);
        return true;
    }
    void between(const char* name, int32_t& out, int32_t least, int32_t most) {
        if (number(name, out, true) && (out < least || out > most)) wrong(std::format("{} must be from {} to {}, not {}", name, least, most, out));
    }
    // One of the named things. `numbers` are what the game calls them.
    void choice(const char* name, int32_t& out, std::span<const std::string> names, auto number_of, bool needed) {
        const Json* v = find(name);
        if (!v) { if (needed) wrong(std::format("{} is missing", name)); return; }
        const auto n = whole_number(*v);
        const auto* s = v->get_ptr<const std::string*>();
        for (size_t i = 0; i < names.size(); ++i)
            if (n ? *n == number_of(i) : s && same_word(*s, names[i])) {
                out = number_of(i);
                text += std::format(" {}={}", name, names[i]);
                return;
            }
        std::string known;
        for (const auto& k : names) known += (known.empty() ? "" : ", ") + k;
        wrong(std::format("{} must be one of: {}; not {}", name, one_line(known, 300), shown(*v)));
    }
};
template <class T> std::string numbers_of(const std::vector<T>& things) {
    std::string out;
    for (const auto& t : things) out += std::format("{}{}", out.empty() ? "" : ", ", t.number);
    return one_line(out, 120);
}
template <class T> bool has_number(const std::vector<T>& things, int32_t n) { return std::ranges::find(things, n, &T::number) != things.end(); }
std::vector<std::string> just_names(const std::vector<MindView::Kind>& kinds) {
    std::vector<std::string> out;
    for (const auto& k : kinds) out.push_back(k.name);
    return out;
}

std::optional<Planned> to_move(Kind kind, const Json& arguments, const MindView& v, std::string& error) {
    const Tool& t = tool_of(kind);
    const unsigned p = t.parameters;
    Planned out;
    Move& m = out.move;
    m.kind = kind;
    Arguments a{arguments, {}, {}};
    if (p & (Own | OwnOrAll)) {
        if (a.number("restaurant", m.restaurant, p & Own) && !has_number(v.places, m.restaurant) && !(p & OwnOrAll && m.restaurant == -1))
            a.wrong(std::format("you have no restaurant {}; yours are: {}", m.restaurant, numbers_of(v.places)));
    }
    if (p & Foreign && a.number("restaurant", m.restaurant, true) && std::ranges::none_of(v.others, [&](const MindView::Other& o) { return has_number(o.places, m.restaurant); }))
        a.wrong(std::format("no other company has a restaurant {}", m.restaurant));
    if (p & Site && a.number("site", m.site, true) && !has_number(v.sites, m.site)) a.wrong(std::format("there is no site {}; choose one of: {}", m.site, numbers_of(v.sites)));
    if (p & Style) a.choice("style", m.style, just_names(v.styles), [&](size_t i) { return v.styles[i].number; }, false);
    if (p & Grade) a.choice("grade", m.grade, std::vector<std::string>(std::begin(kGrades), std::end(kGrades)), [](size_t i) { return int32_t(i); }, false);
    if (p & Percent) a.between("percent", m.percent, Move::kLeastPercent, Move::kMostPercent);
    if (p & Guests) a.choice("guests", m.guests, just_names(v.guests), [&](size_t i) { return v.guests[i].number; }, false);
    if (kind == Kind::Advertise && m.restaurant == -1 && v.places.size() == 1) { // the whole company needs more of them
        m.restaurant = v.places[0].number;
        a.text = std::format(" restaurant={}", m.restaurant);
    }
    if (p & Money) {
        a.between("money", m.money, 0, kind == Kind::Advertise && m.restaurant != -1 ? Move::kMostForRestaurant : most_money(kind));
        if (m.money > 0 && m.money > v.money) a.wrong(std::format("you do not have {}, only {:.0f}", m.money, v.money));
    }
    if (p & Posters) a.between("posters", m.posters, 0, Move::kMostPosters);
    if (p & Hours) a.between("hours", m.hours, 1, Move::kMostHours);
    if (p & Crime) {
        std::vector<std::string> names;
        for (const auto s : v.possible_sabotage) names.emplace_back(kCrimes[int(s)]);
        int32_t crime = 0;
        a.choice("kind", crime, names, [&](size_t i) { return int32_t(v.possible_sabotage[i]); }, true);
        m.sabotage = Move::Sabotage(crime);
    }
    if (!a.error.empty()) { error += std::format("{}: {}. ", t.name, a.error); return {}; }
    out.text = t.name + a.text;
    return out;
}

// ---- calls in text ----
} // namespace
std::string without_thoughts(std::string_view text) {
    std::string out(text);
    for (const std::string_view word : {"think", "thinking"}) {
        const std::string open = std::format("<{}>", word), close = std::format("</{}>", word);
        for (size_t end; (end = out.find(close)) != out.npos;) { // the beginning may be part of the server's template
            const size_t begin = out.find(open);
            const size_t from = begin < end ? begin : 0;
            out.erase(from, end + close.size() - from);
        }
        if (const size_t begin = out.find(open); begin != out.npos) out.resize(begin);
    }
    return out;
}
namespace {
// The end of the JSON value that begins at `at`, or npos.
size_t end_of_value(std::string_view s, size_t at) {
    int depth = 0;
    bool quoted = false;
    for (size_t i = at; i < s.size(); ++i) {
        const char c = s[i];
        if (quoted) { if (c == '\\') ++i; else if (c == '"') quoted = false; }
        else if (c == '"') quoted = true;
        else if (c == '{' || c == '[') ++depth;
        else if ((c == '}' || c == ']') && --depth == 0) return i + 1;
    }
    return s.npos;
}
const std::string* text_in(const Json& object, const char* name) {
    const auto it = object.find(name);
    return it == object.end() ? nullptr : it->get_ptr<const std::string*>();
}
bool known(std::string_view name) {
    return same_word(name, "say") || same_word(name, "remember") || std::ranges::any_of(kTools, [&](const Tool& t) { return same_word(name, t.name); });
}
void collect(const Json& v, std::vector<Call>& out, int depth = 0) {
    if (depth > 6) return;
    if (v.is_array()) { for (const auto& e : v) collect(e, out, depth + 1); return; }
    if (!v.is_object()) return;
    if (const auto* name = text_in(v, "move")) { out.push_back({*name, v}); return; }
    for (const char* key : {"name", "function", "tool"}) {
        const auto* name = text_in(v, key);
        if (!name) continue;
        for (const char* k : {"arguments", "parameters", "args"}) if (v.contains(k)) { out.push_back({*name, v[k]}); return; }
        if (known(*name)) { out.push_back({*name, Json::object()}); return; }
    }
    for (const auto& [key, inner] : v.items()) {
        if (inner.is_object() && known(key)) out.push_back({key, inner});
        else if (key == "say" && inner.is_string()) out.push_back({"say", {{"text", inner}}});
        else if (key == "note" && inner.is_string()) out.push_back({"remember", {{"text", inner}}});
        else if (inner.is_structured()) collect(inner, out, depth + 1);
    }
}
} // namespace

std::string one_line(std::string_view s, size_t most) {
    std::string out;
    for (const char c : s) {
        if (out.size() > most) break;
        const bool blank = static_cast<unsigned char>(c) <= ' ' || c == 127;
        if (!blank) out += c;
        else if (!out.empty() && out.back() != ' ') out += ' ';
    }
    if (out.size() > most) {
        size_t end = most;
        while (end > 0 && (out[end] & 0xc0) == 0x80) --end;
        out.resize(end);
    }
    while (out.ends_with(' ')) out.pop_back();
    return out;
}

Json tools(const MindView& v) {
    Json out = Json::array();
    for (int i = 0; i < Move::kKinds; ++i) {
        const auto kind = Kind(i);
        Json required = Json::array();
        Json parameters = properties(kTools[i].parameters, most_money(kind), v, required);
        out.push_back(function(kTools[i].name, kTools[i].does, std::move(parameters), std::move(required)));
    }
    const Json text = {{"text", {{"type", "string"}}}};
    out.push_back(function("say", "Tease the USER with one short sentence.", text, Json::array({"text"})));
    out.push_back(function("remember", "Keep one note for yourself. It replaces the last one.", text, Json::array({"text"})));
    return out;
}
Json answer_schema(const MindView& v) {
    unsigned all = 0;
    for (const Tool& t : kTools) all |= t.parameters;
    Json ignored = Json::array();
    Json move = {{"move", one_of(kTools, [](const Tool& t) { return t.name; })}};
    move.update(properties(all, Move::kMostForMayor, v, ignored));
    const Json text = {{"type", "string"}};
    return {{"type", "object"},
            {"properties", {{"moves", {{"type", "array"}, {"minItems", 1}, {"maxItems", kMostMoves}, {"items", {{"type", "object"}, {"properties", std::move(move)}, {"required", Json::array({"move"})}}}}}, {"say", text}, {"note", text}}},
            {"required", Json::array({"moves"})}};
}
Json strict_schema(const MindView& v) {
    Json moves = Json::array();
    for (int i = 0; i < Move::kKinds; ++i) {
        const Tool& t = kTools[i];
        Json needed = Json::array({"move"}), all = Json::array();
        Json fields = {{"move", {{"type", "string"}, {"enum", Json::array({t.name})}}}};
        fields.update(properties(t.parameters, most_money(Kind(i)), v, needed));
        for (auto& [name, what] : fields.items()) {
            all.push_back(name);
            if (std::ranges::any_of(needed, [&](const Json& n) { return n == name; })) continue;
            what["type"] = Json::array({what["type"], "null"});
            if (what.contains("enum")) what["enum"].push_back(nullptr);
        }
        moves.push_back({{"type", "object"}, {"properties", std::move(fields)}, {"required", std::move(all)}, {"additionalProperties", false}});
    }
    const Json text = {{"type", Json::array({"string", "null"})}};
    return {{"type", "object"},
            {"properties", {{"moves", {{"type", "array"}, {"items", {{"anyOf", std::move(moves)}}}}}, {"say", text}, {"note", text}}},
            {"required", Json::array({"moves", "say", "note"})}, {"additionalProperties", false}};
}
std::string possible_moves(const MindView& v) {
    std::string out, crimes;
    for (const auto k : v.possible) out += (out.empty() ? "" : ", ") + std::string(tool_of(k).name);
    for (const auto s : v.possible_sabotage) crimes += (crimes.empty() ? "" : ", ") + std::string(kCrimes[int(s)]);
    return "Possible now: " + (out.empty() ? "nothing" : out) + "." + (crimes.empty() ? "" : " Sabotage: " + crimes + ".");
}
std::string list_of_moves(const MindView& v) {
    std::string out;
    const auto names = [](const std::vector<std::string>& all) { std::string s; for (const auto& n : all) s += (s.empty() ? "" : "|") + n; return s; };
    for (int i = 0; i < Move::kKinds; ++i) {
        const Tool& t = kTools[i];
        std::string p;
        const auto add = [&](const std::string& s) { p += (p.empty() ? "" : ", ") + s; };
        if (t.parameters & (Own | Foreign)) add("restaurant");
        if (t.parameters & OwnOrAll) add("restaurant (leave out for all)");
        if (t.parameters & Site) add("site");
        if (t.parameters & Style) add("style (optional)");
        if (t.parameters & Grade) add("grade (optional: cheap|normal|expensive)");
        if (t.parameters & Percent) add(std::format("percent ({} to {})", +Move::kLeastPercent, +Move::kMostPercent));
        if (t.parameters & Guests) add("guests (optional)");
        if (t.parameters & Money) add(std::format("money (0 to {})", most_money(Kind(i))));
        if (t.parameters & Posters) add(std::format("posters (0 to {})", +Move::kMostPosters));
        if (t.parameters & Hours) add(std::format("hours (1 to {})", +Move::kMostHours));
        if (t.parameters & Crime) add("kind (" + names({std::begin(kCrimes), std::end(kCrimes)}) + ")");
        out += std::format("{}: {} Fields: {}\n", t.name, t.does, p.empty() ? "none" : p);
    }
    if (!v.styles.empty()) out += "Styles: " + names(just_names(v.styles)) + "\n";
    if (!v.guests.empty()) out += "Guests: " + names(just_names(v.guests)) + "\n";
    return out;
}

std::vector<Call> calls_in_text(std::string_view text) {
    const std::string clean = without_thoughts(text.substr(0, 1 << 16));
    std::vector<Call> out;
    int failures = 0;                           // a long text of brackets must not take for ever
    for (size_t at = 0; failures < 50 && (at = clean.find_first_of("{[", at)) != clean.npos;) {
        const size_t end = end_of_value(clean, at);
        const Json v = end == clean.npos ? Json(Json::value_t::discarded) : Json::parse(clean.begin() + long(at), clean.begin() + long(end), nullptr, false);
        if (v.is_discarded()) { ++failures; ++at; continue; }
        collect(v, out);
        at = end;
    }
    return out;
}

Decision read_message(const Json& message, const MindView& v) {
    Decision d;
    std::vector<Call> calls;
    if (const auto list = message.find("tool_calls"); list != message.end() && list->is_array())
        for (const auto& c : *list) {
            const auto f = c.is_object() ? c.find("function") : c.end();
            if (!c.is_object() || f == c.end() || !f->is_object()) continue;
            const auto* name = text_in(*f, "name");
            const auto a = f->find("arguments");
            calls.push_back({name ? *name : "", a == f->end() ? Json::object() : *a});
        }
    if (calls.empty())
        if (const auto* content = text_in(message, "content")) { calls = calls_in_text(*content); d.as_text = !calls.empty(); }
    if (calls.empty()) { d.error = "There was no call in your answer. "; return d; }

    d.results.assign(calls.size(), {});
    for (size_t i = 0; i < calls.size(); ++i) {
        auto& [full_name, arguments] = calls[i];
        const size_t before = d.error.size();
        const auto refused = [&] { d.results[i] = one_line(d.error.substr(before), 300); };
        if (const auto* packed = arguments.get_ptr<const std::string*>()) arguments = packed->empty() ? Json::object() : Json::parse(std::string(*packed), nullptr, false);
        const std::string_view name = std::string_view(full_name).substr(full_name.rfind('.') + 1); // "functions.wait"
        if (same_word(name, "say") || same_word(name, "remember")) {
            if (const auto* text = arguments.is_object() ? text_in(arguments, "text") : nullptr)
                (same_word(name, "say") ? d.say : d.note) = one_line(*text, same_word(name, "say") ? kLongestRemark : kLongestNote);
            continue;
        }
        const auto* t = std::ranges::find_if(kTools, [&](const Tool& k) { return same_word(name, k.name); });
        if (t == std::end(kTools)) { d.error += std::format("There is no move \"{}\". ", one_line(name, 40)); refused(); continue; }
        const auto kind = Kind(t - kTools);
        if (std::ranges::find(v.possible, kind) == v.possible.end()) { d.error += std::format("{} is not possible now. ", t->name); refused(); continue; }
        if (!arguments.is_object()) { d.error += std::format("{}: the arguments are not a JSON object. ", t->name); refused(); continue; }
        auto move = to_move(kind, arguments, v, d.error);
        if (!move) { refused(); continue; }
        d.results[i] = "not carried out";       // until the game says something else
        if (d.moves.size() == kMostMoves || std::ranges::find(d.moves, move->text, &Planned::text) != d.moves.end()) continue;
        move->call = int(i);
        d.moves.push_back(std::move(*move));
    }
    if (d.moves.empty() && d.error.empty()) { // he only talked: everything shall stay as it is
        const Move wait{.kind = Kind::Wait, .hours = kHoursOfTalk};
        if (std::ranges::find(v.possible, Kind::Wait) != v.possible.end()) d.moves.push_back({wait, std::format("wait hours={}", wait.hours)});
        else d.error = "You only talked. Choose at least one move. ";
    }
    d.error = one_line(d.error, 600);
    return d;
}
} // namespace pc2::llm
