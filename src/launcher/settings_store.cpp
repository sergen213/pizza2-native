#include "launcher/settings_store.h"

namespace pc2::launcher {
SettingsStore::SettingsStore(std::filesystem::path file, QObject* parent) : QObject(parent), file_(std::move(file)), settings_(Settings::load(file_)) {
    timer_.setSingleShot(true);
    timer_.setInterval(250);
    connect(&timer_, &QTimer::timeout, this, &SettingsStore::flush);
}
SettingsStore::~SettingsStore() { flush(); }

bool SettingsStore::flush() {
    timer_.stop();
    if (!dirty_) return true;
    dirty_ = !settings_.save(file_);
    if (dirty_) emit save_failed(QString::fromStdString(file_.native()));
    return !dirty_;
}

void SettingsStore::reload() {
    if (!flush()) return;
    settings_ = Settings::load(file_);
    emit changed();
}

Profile profile_of(const Settings& s) {
    const auto matches = [&](void (Settings::*apply)()) {
        Settings p = s;
        (p.*apply)();
        return p.aspect == s.aspect && p.filter == s.filter && p.art == s.art && p.speed_keys == s.speed_keys && p.edge_scroll == s.edge_scroll;
    };
    if (matches(&Settings::apply_classic)) return Profile::Classic;
    if (matches(&Settings::apply_enhanced)) return Profile::Enhanced;
    return Profile::Custom;
}
} // namespace pc2::launcher
