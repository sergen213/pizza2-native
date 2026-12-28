#include "llm/http.h"
#include <curl/curl.h>
#include <algorithm>
#include <cstdlib>
#include <mutex>
#include <unistd.h>

namespace pc2::llm {
namespace {
constexpr size_t kMostBytes = 4 << 20;
constexpr int kLookMs = 100;                    // how often a waiting request looks whether it is cancelled

size_t receive(char* data, size_t, size_t bytes, void* to) {
    auto& body = *static_cast<std::string*>(to);
    if (body.size() + bytes > kMostBytes) return 0;
    body.append(data, bytes);
    return bytes;
}
struct Target { void* easy; const Http::Receive& receive; };
size_t pass_on(char* data, size_t, size_t bytes, void* to) {
    const auto& target = *static_cast<const Target*>(to);
    long status = 0;
    curl_easy_getinfo(target.easy, CURLINFO_RESPONSE_CODE, &status);
    return target.receive(int(status), data, bytes) ? bytes : CURL_WRITEFUNC_ERROR;
}
// The libcurl of the AppImage has the path of the distribution that it was built on.
const char* certificates() {
    static const char* const found = [] () -> const char* {
        const char* own = curl_version_info(CURLVERSION_NOW)->cainfo;
        if (own && access(own, R_OK) == 0) return nullptr;
        for (const char* p : {"/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt", "/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem", "/etc/ssl/ca-bundle.pem", "/etc/ssl/cert.pem"})
            if (access(p, R_OK) == 0) return p;
        return nullptr;
    }();
    return found;
}
Trouble trouble_of(CURLcode c) {
    switch (c) {
    case CURLE_OPERATION_TIMEDOUT: return Trouble::Timeout;
    case CURLE_URL_MALFORMAT:
    case CURLE_UNSUPPORTED_PROTOCOL: return Trouble::Address;
    case CURLE_WRITE_ERROR: return Trouble::Unusable;
    case CURLE_PEER_FAILED_VERIFICATION:
    case CURLE_SSL_ISSUER_ERROR:
    case CURLE_SSL_CACERT_BADFILE: return Trouble::Certificate;
    case CURLE_SSL_CONNECT_ERROR: return Trouble::Encryption;
    default: return Trouble::Connection;
    }
}
} // namespace

Http::Http() {
    static std::once_flag once;
    std::call_once(once, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
    multi_ = curl_multi_init();
    easy_ = curl_easy_init();
}
Http::~Http() { curl_easy_cleanup(easy_); curl_multi_cleanup(multi_); }

void Http::prepare(const std::string& url, const char* protocols) {
    why_.assign(CURL_ERROR_SIZE, '\0');
    curl_easy_reset(easy_);
    curl_easy_setopt(easy_, CURLOPT_URL, url.c_str());
    curl_easy_setopt(easy_, CURLOPT_PROTOCOLS_STR, protocols);
    curl_easy_setopt(easy_, CURLOPT_REDIR_PROTOCOLS_STR, protocols);
    curl_easy_setopt(easy_, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(easy_, CURLOPT_QUICK_EXIT, 1L);        // do not wait for the search for a name after a cancel
    curl_easy_setopt(easy_, CURLOPT_CONNECTTIMEOUT_MS, 10'000L);
    curl_easy_setopt(easy_, CURLOPT_USERAGENT, "pizza2-native");
    curl_easy_setopt(easy_, CURLOPT_ERRORBUFFER, why_.data());
    if (const char* file = certificates()) curl_easy_setopt(easy_, CURLOPT_CAINFO, file);
}

Reply Http::request(const std::string& url, const std::string* body, const std::string& key, std::chrono::milliseconds timeout, const std::atomic<bool>& cancelled) {
    std::string answer;
    curl_slist* headers = curl_slist_append(nullptr, "Content-Type: application/json");
    headers = curl_slist_append(headers, "Expect:");
    if (!key.empty()) headers = curl_slist_append(headers, ("Authorization: Bearer " + key).c_str());
    prepare(url, "http,https");
    curl_easy_setopt(easy_, CURLOPT_TIMEOUT_MS, long(timeout.count()));
    curl_easy_setopt(easy_, CURLOPT_CONNECTTIMEOUT_MS, long(std::min<int64_t>(timeout.count(), 10'000)));
    curl_easy_setopt(easy_, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(easy_, CURLOPT_WRITEFUNCTION, receive);
    curl_easy_setopt(easy_, CURLOPT_WRITEDATA, &answer);
    if (body) {
        curl_easy_setopt(easy_, CURLOPT_POSTFIELDSIZE_LARGE, curl_off_t(body->size()));
        curl_easy_setopt(easy_, CURLOPT_POSTFIELDS, body->c_str());
    }
    Reply r = run(cancelled);
    curl_slist_free_all(headers);
    if (r.trouble == Trouble::Unusable) r.error = "the answer is too long";
    r.body = std::move(answer);
    return r;
}

Reply Http::fetch(const std::string& url, uint64_t from, const std::string& own_certificates, const Receive& receive, const std::atomic<bool>& cancelled) {
    prepare(url, "https");
    const std::string range = std::to_string(from) + "-";
    Target target{easy_, receive};
    curl_easy_setopt(easy_, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(easy_, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(easy_, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(easy_, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(easy_, CURLOPT_LOW_SPEED_TIME, 30L);
    if (from) curl_easy_setopt(easy_, CURLOPT_RANGE, range.c_str());
    if (!own_certificates.empty()) curl_easy_setopt(easy_, CURLOPT_CAINFO, own_certificates.c_str());
    curl_easy_setopt(easy_, CURLOPT_WRITEFUNCTION, pass_on);
    curl_easy_setopt(easy_, CURLOPT_WRITEDATA, &target);
    Reply r = run(cancelled);
    if (r.trouble == Trouble::Connection && r.status >= 400) r.trouble = r.status >= 500 ? Trouble::Server : Trouble::Refused;
    return r;
}

Reply Http::run(const std::atomic<bool>& cancelled) {
    Reply r;
    CURLcode result = CURLE_OK;
    curl_multi_add_handle(multi_, easy_);
    for (int running = 1; running && !cancelled;) {
        curl_multi_perform(multi_, &running);
        if (running) curl_multi_poll(multi_, nullptr, 0, kLookMs, nullptr);
    }
    bool finished = false;
    int rest;
    while (const CURLMsg* m = curl_multi_info_read(multi_, &rest)) if (m->msg == CURLMSG_DONE) { result = m->data.result; finished = true; }
    curl_multi_remove_handle(multi_, easy_);

    if (!finished) { r.trouble = Trouble::Cancelled; r.error = "cancelled"; return r; }
    long status = 0;
    curl_easy_getinfo(easy_, CURLINFO_RESPONSE_CODE, &status);
    r.status = int(status);
    if (result == CURLE_OK) return r;
    r.error = why_[0] ? why_.c_str() : curl_easy_strerror(result);
    r.trouble = trouble_of(result);
    return r;
}
} // namespace pc2::llm
