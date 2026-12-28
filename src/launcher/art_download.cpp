#include "launcher/art_download.h"
#include <QLocale>
#include <QtConcurrent/QtConcurrentRun>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include "core/log.h"
#include "launcher/context.h"
#include "launcher/import_wizard.h"

namespace fs = std::filesystem;
namespace pc2::launcher {
namespace {
using installer::Error;
constexpr uint64_t kSpare = 64'000'000;

uint64_t size_of(const fs::path& file) {
    std::error_code ec;
    const auto size = fs::is_regular_file(file, ec) ? fs::file_size(file, ec) : 0;
    return ec ? 0 : size;
}
fs::path art_beside(const fs::path& program) {
    std::error_code ec;
    return fs::weakly_canonical(program, ec).parent_path() / "../share/pizza2-native/art";
}
ArtResult result_of(const installer::Result& r) { return {.error = r.error, .message = r.message}; }
} // namespace

ArtDownload::ArtDownload(const Services& services, SettingsStore& settings, QObject* parent)
    : QObject(parent), paths_(services.paths), source_(services.art), beside_program_(art_beside(services.game_binary)), settings_(settings) {
    poll_.setInterval(200);
    connect(&poll_, &QTimer::timeout, this, &ArtDownload::poll);
    look_.setInterval(1000);
    connect(&look_, &QTimer::timeout, this, [this] { if (state_.waiting || installer::art_in_use(paths_) != state_.in_use) look(); });
    look_.start();
    // The player has clicked for this one in an earlier launcher, and a game was running then. Here and now, before the next game starts.
    if (installer::art_waits(paths_) && !installer::has_own_art(paths_)) {
        result_ = place(installer::ArtWork(paths_), paths_, false);
        if (result_.error == Error::None && !installer::art_waits(paths_)) switch_on();
    }
    look();
}
ArtDownload::~ArtDownload() { if (shared_) shared_->cancel = true; }

void ArtDownload::look() {
    State s;
    std::error_code ec;
    s.pack = installer::installed_pack(paths_);
    s.own = !s.pack && installer::has_own_art(paths_);
    s.available = fs::exists(folder() / "index.json", ec) || fs::exists(beside_program_ / "index.json", ec);
    s.waiting = installer::art_waits(paths_);
    s.in_use = installer::art_in_use(paths_);
    s.kept = size_of(partial());
    for (const auto& dir : source_.folders)
        if (const fs::path file = dir / source_.pack.file; file != rejected_ && size_of(file) == source_.pack.bytes) { s.offered = file; break; }
    if (s.pack && counted_ == s.pack) s.installed_bytes = state_.installed_bytes;
    else if ((counted_ = s.pack))
        QtConcurrent::run(&threads_, [paths = paths_] { return installer::art_bytes(paths); }).then(this, [this](uint64_t bytes) { state_.installed_bytes = bytes; emit changed(); });
    if (s != state_) { state_ = std::move(s); emit changed(); }
    // Not again after a failure: then the button does it.
    if (state_.waiting && !state_.in_use && (!state_.own || replace_own_) && !working() && result_.error == Error::None)
        run(Step::Unpack, [paths = paths_, own = replace_own_](Shared&) { return place(installer::ArtWork(paths), paths, own); });
}

void ArtDownload::start(bool replace_own) {
    if (working()) return;
    replace_own_ = replace_own;
    result_ = {};
    if (state_.waiting) return look();
    if (!state_.offered.empty()) return install(state_.offered, replace_own);
    run(Step::Download, [paths = paths_, source = source_, replace_own](Shared& shared) { return download_and_unpack(paths, source, replace_own, shared); });
}
void ArtDownload::install(const fs::path& file, bool replace_own) {
    if (working()) return;
    replace_own_ = replace_own;
    run(Step::Check, [paths = paths_, source = source_, file, replace_own](Shared& shared) { return unpack(installer::ArtWork(paths), paths, source, file, replace_own, shared); });
}
void ArtDownload::cancel() { if (shared_) shared_->cancel = true; }
void ArtDownload::remove() {
    run(Step::Remove, [paths = paths_](Shared&) { return result_of(installer::remove_art(installer::ArtWork(paths), paths)); });
}

void ArtDownload::run(Step first, std::function<ArtResult(Shared&)> work) {
    if (working()) return;
    shared_ = std::make_shared<Shared>();
    shared_->set(first, 0, 0);
    progress_ = {first, 0, 0, 0};
    result_ = {};
    last_poll_ = std::chrono::steady_clock::now();
    poll_.start();
    emit changed();
    QtConcurrent::run(&threads_, [shared = shared_, work = std::move(work)] { return work(*shared); }).then(this, [this](ArtResult r) { finished(std::move(r)); });
}

void ArtDownload::finished(ArtResult r) {
    poll_.stop();
    const bool installed = r.error == Error::None && progress_.step != Step::Remove && !installer::art_waits(paths_);
    progress_ = {};
    if (r.error != Error::None && r.error != Error::Cancelled) log::warn(log::Cat::Installer, "enhanced pictures: {} (server: {})", r.message, r.status);
    if (r.error == Error::InvalidData && !r.downloaded) rejected_ = state_.offered;
    if (installed) {
        replace_own_ = false;
        std::error_code ec;
        fs::remove(partial(), ec);                  // of a download that is no longer needed
        switch_on();
    }
    result_ = std::move(r);
    counted_.reset();
    look();
    emit changed();
}

void ArtDownload::poll() {
    const auto now = std::chrono::steady_clock::now();
    const double seconds = std::chrono::duration<double>(now - std::exchange(last_poll_, now)).count();
    const Progress before = progress_;
    {
        const std::lock_guard lock(shared_->mutex);
        progress_ = shared_->value;
    }
    // The first look finds out where it begins.
    if (progress_.step == Step::Download && before.step == Step::Download && before.total && progress_.done >= before.done && seconds > 0) {
        const double speed = double(progress_.done - before.done) / seconds;
        progress_.speed = before.speed > 0 ? before.speed * 0.85 + speed * 0.15 : speed;
    }
    emit changed();
}

void ArtDownload::switch_on() {
    switch_later_ = game_running_;
    if (!game_running_ && settings_.get().art != Art::Enhanced) settings_.change([](Settings& s) { s.art = Art::Enhanced; });
}
void ArtDownload::set_game_running(bool running) {
    game_running_ = running;
    if (running) return;
    if (switch_later_) switch_on();
    look();
}

// ---- on the thread of the work ----
ArtResult ArtDownload::place(const installer::ArtWork& work, const Paths& paths, bool replace_own) {
    const auto r = installer::place_art(work, paths, replace_own);
    return r.error == Error::GameRunning ? ArtResult{} : result_of(r); // it waits, and look() sees when the game has ended
}

ArtResult ArtDownload::unpack(const installer::ArtWork& work, const Paths& paths, const ArtSource& source, const fs::path& file, bool replace_own, Shared& shared) {
    shared.set(Step::Check, 0, 1000);
    const auto progress = [&](const installer::Progress& p) {
        shared.set(p.stage <= installer::Stage::CheckSpace ? Step::Check : Step::Unpack, p.stage >= installer::Stage::Commit ? 1000 : uint64_t(p.fraction * 1000), 1000);
    };
    ArtResult r = result_of(installer::unpack_art(work, paths, file, replace_own, progress, shared.cancel, source.pack));
    r.needed = source.pack.bytes + kSpare;
    return r.error == Error::None ? place(work, paths, replace_own) : r;
}

ArtResult ArtDownload::download(const fs::path& file, const ArtSource& source, Shared& shared, bool& continued) {
    const auto failed = [](int error) { return ArtResult{.error = Error::Io, .message = std::strerror(error)}; };
    const uint64_t total = source.pack.bytes;
    const std::unique_ptr<const int, void (*)(const int*)> fd(new int(::open(file.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC, 0644)), [](const int* f) { if (*f >= 0) ::close(*f); delete f; });
    if (*fd < 0) return failed(errno);
    uint64_t have = size_of(file);
    const auto restart = [&] { have = 0; continued = false; return ::ftruncate(*fd, 0) == 0; };
    if (have > total && !restart()) return failed(errno);
    continued = have > 0;
    shared.set(Step::Download, have, total);
    if (have == total) return {};

    const uint64_t needed = total - have + total + kSpare;     // the file, and what is in it
    const ArtResult full{.error = Error::NoSpace, .needed = needed};
    if (const auto space = free_space(file.parent_path()); space && *space < needed) return full;

    int write_error = 0;
    bool first = true, other_file = false;
    llm::Http http;
    const llm::Reply reply = http.fetch(std::string(source.pack.url), have, source.certificates.string(), [&](int status, const char* data, size_t size) {
        if (std::exchange(first, false) && have && status != 206 && !restart()) { write_error = errno; return false; }  // the server sends all of it again
        if (size > total - have) { other_file = true; return false; }
        while (size) {
            const ssize_t n = ::pwrite(*fd, data, size, off_t(have));
            if (n < 0 && errno == EINTR) continue;
            if (n < 0) { write_error = errno; return false; }
            data += n; size -= size_t(n); have += uint64_t(n);
        }
        shared.set(Step::Download, have, total);
        return true;
    }, shared.cancel);
    if (reply.trouble == llm::Trouble::Cancelled) return {.error = Error::Cancelled};
    if (write_error == ENOSPC || write_error == EDQUOT) return full;
    if (write_error) return failed(write_error);
    const bool no_such_part = reply.status == 416;
    if (other_file || no_such_part || (reply.trouble == llm::Trouble::None && have != total)) return {.error = Error::InvalidData, .message = "the server has another file"};
    if (reply.trouble != llm::Trouble::None) return {.error = Error::Io, .trouble = reply.trouble, .status = reply.status, .message = reply.error};
    return {};
}

// The program knows size and SHA-256 of the file, so it needs no word of the server about whether that has changed since the last time: when the first
// part does not fit the rest, the hash is wrong, and it starts anew, once.
ArtResult ArtDownload::download_and_unpack(const Paths& paths, const ArtSource& source, bool replace_own, Shared& shared) {
    const installer::ArtWork work(paths);
    if (!work) return {.error = Error::Busy};
    const fs::path file = paths.data / (std::string(source.pack.file) + ".part");
    for (bool again = false;; again = true) {
        bool continued = false;
        ArtResult r = download(file, source, shared, continued);
        if (r.error == Error::None) r = unpack(work, paths, source, file, replace_own, shared);
        std::error_code ec;
        if (r.error == Error::None || r.error == Error::InvalidData || size_of(file) == 0) fs::remove(file, ec);
        if (r.error == Error::InvalidData && continued && !again) continue;
        r.downloaded = true;
        return r;
    }
}

// ---- texts ----
QString decimal_size(uint64_t bytes, int decimals) { return QLocale().formattedDataSize(qint64(bytes), decimals, QLocale::DataSizeSIFormat); }

ArtMessage describe(const ArtResult& r, const ArtDownload& art) {

    const QString message = QString::fromStdString(r.message);
    const QString kept = ArtDownload::tr("What has been downloaded is kept.");
    switch (r.error) {
    case Error::None: case Error::Cancelled: return {};
    case Error::NoSpace: {
        const auto space = free_space(art.folder());
        return {error_headline(r.error), ArtDownload::tr("%1 are needed for a moment, and %2 are free on the disk with %3.").arg(decimal_size(r.needed), decimal_size(space.value_or(0)), qs(art.folder().parent_path()))};
    }
    case Error::InvalidData:
        if (r.downloaded) return {ArtDownload::tr("The downloaded file is damaged"), ArtDownload::tr("Its checksum is wrong, so it was deleted and nothing was installed. Try again later.")};
        return {ArtDownload::tr("This file cannot be used"), message};
    case Error::AlreadyImported: return {ArtDownload::tr("Your own pictures were kept"), {}};
    case Error::GameRunning: return {error_headline(r.error), ArtDownload::tr("It uses these pictures. Close it first.")};
    case Error::Busy: return {error_headline(r.error), ArtDownload::tr("Wait until it has finished.")};
    default: break;
    }
    switch (r.trouble) {
    case llm::Trouble::None: return {error_headline(Error::Io), message};
    case llm::Trouble::Timeout: return {ArtDownload::tr("The server no longer answers"), kept};
    case llm::Trouble::Refused:
        if (r.status == 404) return {ArtDownload::tr("The pictures are not on the server"), ArtDownload::tr("Look for a newer version of this program.")};
        [[fallthrough]];
    case llm::Trouble::Server: return {ArtDownload::tr("The server refuses the download"), ArtDownload::tr("It answered with error %1. Try again later.").arg(r.status)};
    case llm::Trouble::Certificate: case llm::Trouble::Encryption: case llm::Trouble::Address:
        return {ArtDownload::tr("There is no safe connection to the server"), ArtDownload::tr("Something between this computer and the server may be changing the connection. Check also the date of this computer.") + "\n" + message};
    default: return {ArtDownload::tr("There is no connection to the server"), ArtDownload::tr("Check your internet connection.") + " " + kept};
    }
}
} // namespace pc2::launcher
