#pragma once
#include <QObject>
#include <QThreadPool>
#include <QTimer>
#include <atomic>
#include <chrono>
#include <mutex>
#include "launcher/services.h"
#include "launcher/settings_store.h"
#include "llm/http.h"

namespace pc2::launcher {
// How a download or installation ended.
struct ArtResult {
    installer::Error error = installer::Error::None;
    llm::Trouble trouble = llm::Trouble::None;      // of the connection; error is Io then
    int status = 0;                                 // of the server, when it refused
    std::string message{};
    uint64_t needed = 0;                            // free space, with NoSpace
    bool downloaded = false;                        // it is about the file from the server, not one that the player chose
};

// The enhanced pictures: downloads, installs and removes the pack that this version of the program knows, and then switches the artwork to Enhanced.
// It belongs to the window and not to a page, so it goes on while pages come and go. Nothing is ever downloaded without start().
class ArtDownload : public QObject {
    Q_OBJECT
public:
    ArtDownload(const Services&, SettingsStore&, QObject* parent = nullptr);
    ~ArtDownload() override;                        // stops; what has been downloaded stays for the next time

    struct State {
        bool available = false;                     // the game has pictures: installed ones, or some beside the program
        std::optional<uint64_t> pack;               // the number of the installed pack
        uint64_t installed_bytes = 0;               // 0 until they are counted
        bool own = false;                           // the player's own pictures are installed
        bool waiting = false;                       // unpacked, for the end of the game
        bool in_use = false;                        // a game shows the installed ones
        uint64_t kept = 0;                          // of an unfinished download
        std::filesystem::path offered;              // the complete file, found on this computer
        bool operator==(const State&) const = default;
    };
    enum class Step { Idle, Download, Check, Unpack, Remove };
    struct Progress { Step step = Step::Idle; uint64_t done = 0, total = 0; double speed = 0; /* bytes per second */ };

    const installer::ArtPack& pack() const { return source_.pack; }
    std::filesystem::path folder() const { return paths_.data / "art"; }
    const State& state() const { return state_; }
    bool newer() const { return state_.pack && *state_.pack < source_.pack.number; }    // than the installed one is there
    bool working() const { return progress_.step != Step::Idle; }
    const Progress& progress() const { return progress_; }
    const ArtResult& result() const { return result_; }                                 // of the last work

    // The one click: puts a waiting pack into its place, installs the file that was found, or downloads, from where the last time ended.
    // replace_own: the player has agreed to lose the pictures that he made.
    void start(bool replace_own);
    void install(const std::filesystem::path& file, bool replace_own);
    void cancel();
    void remove();
    void look();                                    // for what others changed
    // The game of this launcher reads the settings at its start and may write them, so the switch waits until it has ended.
    void set_game_running(bool);

signals:
    void changed();

private:
    struct Shared {
        std::mutex mutex;
        Progress value;
        std::atomic<bool> cancel = false;
        void set(Step step, uint64_t done, uint64_t total) { const std::lock_guard lock(mutex); value = {step, done, total, 0}; }
    };
    static ArtResult download(const std::filesystem::path& file, const ArtSource&, Shared&, bool& continued);
    static ArtResult download_and_unpack(const Paths&, const ArtSource&, bool replace_own, Shared&);
    static ArtResult unpack(const installer::ArtWork&, const Paths&, const ArtSource&, const std::filesystem::path& file, bool replace_own, Shared&);
    static ArtResult place(const installer::ArtWork&, const Paths&, bool replace_own);
    void run(Step first, std::function<ArtResult(Shared&)> work);
    void finished(ArtResult);
    void poll();
    void switch_on();
    std::filesystem::path partial() const { return paths_.data / (std::string(source_.pack.file) + ".part"); }

    const Paths paths_;
    const ArtSource source_;
    const std::filesystem::path beside_program_;
    SettingsStore& settings_;
    State state_;
    Progress progress_;
    ArtResult result_;
    std::shared_ptr<Shared> shared_;
    std::filesystem::path rejected_;                // a found file that was damaged
    std::optional<uint64_t> counted_;               // the pack that installed_bytes is about
    bool replace_own_ = false, game_running_ = false, switch_later_ = false;
    std::chrono::steady_clock::time_point last_poll_;
    QTimer poll_, look_;
    QThreadPool threads_;                           // of its own: a long download must not keep other work waiting. Ends before everything above
};

struct ArtMessage { QString headline, detail; };
ArtMessage describe(const ArtResult&, const ArtDownload&); // empty for None and Cancelled
QString decimal_size(uint64_t bytes, int decimals = 0);    // 1 MB = 1000 kB, as in every other place that shows the size of a download
} // namespace pc2::launcher
