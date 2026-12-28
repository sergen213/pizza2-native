#pragma once
#include <QtConcurrent/QtConcurrentRun>
#include <QObject>
#include <QPointer>
#include <mutex>
#include "launcher/art_download.h"
#include "launcher/settings_store.h"
#include "launcher/startup.h"

namespace pc2::launcher {
inline QString qs(const std::filesystem::path& p) { return QString::fromStdString(p.native()); }
inline std::filesystem::path fp(const QString& s) { return s.toStdString(); }
std::optional<uint64_t> free_space(std::filesystem::path dir); // the nearest existing parent decides which disk receives the files

// State every page shares.
class Context : public QObject {
    Q_OBJECT
public:
    explicit Context(Services, QObject* parent = nullptr);

    const Services services;
    SettingsStore settings;
    ArtDownload art;
    Startup state;

    bool ready() const { return state.route == Route::Play; }
    std::filesystem::path save_dir() const { return settings.get().save_dir.empty() ? services.paths.saves() : settings.get().save_dir; }
    // The game writes to save_dir()/save/games and so on, as it would below its own folder.
    std::filesystem::path save_folder() const { return resolve_nocase(save_dir(), "save", true).value_or(save_dir() / "save"); }
    std::filesystem::path game_save_folder() const { return settings.get().game_dir.empty() ? std::filesystem::path() : resolve_nocase(settings.get().game_dir, "save").value_or(std::filesystem::path()); }
    std::filesystem::path backup_dir() const { return services.paths.data / "save-backups"; }
    QStringList game_arguments(QStringList) const; // with the launcher's own --config-dir and --data-dir
    // False, and nothing stored, for the original game folder or a folder in it; the game refuses to start with that.
    bool set_save_dir(const std::filesystem::path&);
    void use_installation(const installer::Installation&); // validates (sizes only), selects and stores it
    void set_validation(installer::Validation);

    // Work that must not be interrupted by a rebuild of the window (language, theme).
    bool busy() const { return jobs_ > 0; }
    void begin_job() { if (jobs_++ == 0) emit busy_changed(true); }
    void end_job() { if (--jobs_ == 0) emit busy_changed(false); }

signals:
    void installation_changed();
    void busy_changed(bool);
    void play_requested();
    void wizard_requested(const QString& setup_file);
    void page_requested(int page);
    void failed(const QString& headline, const QString& detail);

private:
    int jobs_ = 0;
};

// Runs work on the thread pool and hands the result to done in the owner's thread. done is skipped when the
// owner has been destroyed, so work must own everything it uses.
template <class Work, class Done> void run_async(Context& context, QObject* owner, Work work, Done done) {
    context.begin_job();
    QtConcurrent::run(std::move(work)).then(&context, [&context, owner = QPointer<QObject>(owner), done = std::move(done)](std::invoke_result_t<Work> result) mutable {
        context.end_job();
        if (owner) done(std::move(result));
    });
}

// Progress written by a worker and polled by the window: no queued event per file.
struct SharedProgress {
    std::mutex mutex;
    installer::Progress value{};
    std::atomic<bool> cancel = false;
    void set(const installer::Progress& p) { const std::lock_guard lock(mutex); value = p; }
    installer::Progress get() { const std::lock_guard lock(mutex); return value; }
};
} // namespace pc2::launcher
