#include "llm/talk.h"

namespace pc2::llm {
uint64_t mark_of(std::string_view s) {
    uint64_t hash = 0xcbf29ce484222325;
    for (const char c : s) hash = (hash ^ uint8_t(c)) * 0x100000001b3;
    return hash;
}
std::string Talk::text() const {
    Json results = Json::array();
    for (const auto& o : outcomes) results.push_back(Json::array({o.id, o.move, o.result}));
    return Json{{"with", with}, {"session", session}, {"tokens", tokens}, {"counted", Json::array({counted, counted_cached, counted_written})}, {"told", told}, {"outcomes", std::move(results)}, {"messages", messages}}.dump(-1, ' ', false, Json::error_handler_t::replace);
}
Talk Talk::from(std::string_view text) {
    try {
        const Json j = Json::parse(text);
        Talk t;
        j.at("with").get_to(t.with);
        j.at("session").get_to(t.session);
        j.at("tokens").get_to(t.tokens);
        t.counted = j.at("counted").at(0).get<int64_t>(); t.counted_cached = j.at("counted").at(1).get<int64_t>(); t.counted_written = j.at("counted").at(2).get<int64_t>();
        j.at("told").get_to(t.told);
        for (const auto& o : j.at("outcomes")) t.outcomes.push_back({o.at(0).get<std::string>(), o.at(1).get<std::string>(), o.at(2).get<std::string>()});
        t.messages = j.at("messages");
        for (const auto& m : t.messages) if (!m.is_object()) return {};
        if (!t.messages.is_array()) return {};
        t.kept = true;
        return t;
    } catch (const Json::exception&) { return {}; }
}
} // namespace pc2::llm
