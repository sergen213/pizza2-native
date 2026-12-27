// Functions that are called again and again, on a thread of their own.
#include "sim/timers.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include "sim/host.h"

namespace pc2::sim {
namespace {
TimerPorts* g_ports = nullptr;
void restart(Timer& t) { do t.left += t.period; while (t.left < 1); }
} // namespace
void set_timer_ports(TimerPorts& p) { g_ports = &p; }

void Timers::create() {
    lock.create();
    vtable = host().vtable(Class::Timers);
    std::strcpy(lock.name, "timer-crit");
    stop = stopped = next_id = 0;
    first = nullptr;
    event = g_ports->create_event();
    g_ports->start_thread(*this);
}
void Timers::destroy() {
    constexpr uint32_t kPatienceMs = 5000;
    vtable = host().vtable(Class::Timers);
    std::atomic_ref(stop).store(1);
    const uint32_t end = g_ports->real_ms() + kPatienceMs;
    while (!std::atomic_ref(stopped).load() && g_ports->real_ms() < end) g_ports->nap();
    g_ports->close_event(event);
    lock.destroy();
}
int32_t Timers::add(uint32_t function, int32_t period, uint32_t argument) {
    if (period < 1) return -1;
    Timer& t = *static_cast<Timer*>(host().allocate(sizeof(Timer)));
    t.function = function;
    t.argument = argument;
    t.period = period;
    t.id = next_id++;
    const Locked all(lock);
    // Began when the newest one had its last turn, so that timers with the same period run together.
    if (!first) t.left = period;
    else if ((t.left = first->left - first->period + period) < 1) restart(t);
    t.next = first;
    first = &t;
    return t.id;
}
Timer* Timers::find(int32_t id) {
    Timer* t = first.get();
    while (t && t->id != id) t = t->next.get();
    return t;
}
bool Timers::fire(int32_t id) {
    Timer* const t = find(id);
    if (!t) return false;
    t->left = 0;
    g_ports->set_event(event);
    return true;
}
bool Timers::remove(int32_t id) {
    Timer* const t = find(id);
    return t && remove(t);
}
bool Timers::remove(Timer* t) {
    const Locked all(lock);
    Ptr<Timer>* at = &first;
    while (*at && at->get() != t) at = &(*at)->next;
    if (!*at) return false;
    *at = t->next;
    host().release(t);
    return true;
}
void Timers::run() {
    constexpr int32_t kLongestWaitMs = 250;
    uint32_t before = g_ports->game_ms();
    while (!std::atomic_ref(stop).load()) {
        int32_t wait = kLongestWaitMs;
        {
            const Locked all(lock);             // the original goes without it through a list from which another thread may just take a timer
            for (const Timer* t = first.get(); t; t = t->next.get()) wait = std::min(wait, t->left);
        }
        // The time that passes while the functions run counts for the next turn.
        const uint32_t now = g_ports->game_ms();
        const auto passed = int32_t(now - before);
        g_ports->wait_game_ms(event, uint32_t(std::max(wait - passed, 0)));
        {
            const Locked all(lock);
            for (Timer* t = first.get(); t;) {
                Timer* const next = t->next.get();
                t->left -= passed;
                if (t->left < 1) {
                    restart(*t);
                    if (!g_ports->call(t->function, t->argument)) remove(t);
                }
                t = next;
            }
        }
        before = now;
    }
    std::atomic_ref(stopped).store(1);
}
} // namespace pc2::sim
