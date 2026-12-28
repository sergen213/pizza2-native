#pragma once
// A local https server with one file. Its certificate is made at the start; whoever shall trust it gets certificate_file().
#include <algorithm>
#include <atomic>
#include <csignal>
#include <filesystem>
#include <memory>
#include <mutex>
#include <netinet/in.h>
#include <openssl/pem.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace pc2::launcher::test {
class FileServer {
public:
    // Set these before a request.
    std::string file;                               // at /file; everything else is 404
    std::string redirect;                           // where /release leads
    std::atomic<bool> ranges = true;
    std::atomic<int> status = 200;                  // other than 200: the answer to everything
    std::atomic<size_t> lose_after = 0;             // bytes, then the connection breaks; 0: never
    std::atomic<int> pause_ms = 0;                  // after every 64 KiB
    std::atomic<size_t> zeros = 0;                  // sends so many instead of the file

    explicit FileServer(const std::filesystem::path& folder) : certificate_(folder / "server.pem") {
        make_certificate();
        socket_ = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t size = sizeof a;
        ::bind(socket_, reinterpret_cast<sockaddr*>(&a), size);
        ::listen(socket_, 16);
        ::getsockname(socket_, reinterpret_cast<sockaddr*>(&a), &size);
        address_ = "https://127.0.0.1:" + std::to_string(ntohs(a.sin_port));
        redirect = address_ + "/file";
        thread_ = std::thread([this] { serve(); });
    }
    ~FileServer() {
        stop_ = true;
        thread_.join();
        ::close(socket_);
    }
    std::string address() const { return address_; }
    std::filesystem::path certificate_file() const { return certificate_; }
    // Path and range of every request, such as "/file bytes=100-".
    std::vector<std::string> requests() const { const std::lock_guard lock(mutex_); return requests_; }

private:
    void make_certificate() {
        const std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key(EVP_EC_gen("P-256"), EVP_PKEY_free);
        const std::unique_ptr<X509, decltype(&X509_free)> certificate(X509_new(), X509_free);
        X509* c = certificate.get();
        X509_set_version(c, X509_VERSION_3);
        ASN1_INTEGER_set(X509_get_serialNumber(c), 1);
        X509_gmtime_adj(X509_getm_notBefore(c), -3600);
        X509_gmtime_adj(X509_getm_notAfter(c), 3600);
        X509_set_pubkey(c, key.get());
        const std::unique_ptr<X509_NAME, decltype(&X509_NAME_free)> name(X509_NAME_new(), X509_NAME_free);
        X509_NAME_add_entry_by_txt(name.get(), "CN", MBSTRING_ASC, reinterpret_cast<const unsigned char*>("test"), -1, -1, 0);
        X509_set_subject_name(c, name.get());
        X509_set_issuer_name(c, name.get());
        if (auto* names = X509V3_EXT_conf_nid(nullptr, nullptr, NID_subject_alt_name, "IP:127.0.0.1")) { X509_add_ext(c, names, -1); X509_EXTENSION_free(names); }
        X509_sign(c, key.get(), EVP_sha256());
        context_.reset(SSL_CTX_new(TLS_server_method()));
        SSL_CTX_use_certificate(context_.get(), c);
        SSL_CTX_use_PrivateKey(context_.get(), key.get());
        if (FILE* out = std::fopen(certificate_.c_str(), "w")) { PEM_write_X509(out, c); std::fclose(out); }
    }
    void serve() {
        sigset_t pipe;                              // OpenSSL writes also to a client who has gone
        sigemptyset(&pipe);
        sigaddset(&pipe, SIGPIPE);
        pthread_sigmask(SIG_BLOCK, &pipe, nullptr);
        while (!stop_) {
            pollfd p{socket_, POLLIN, 0};
            if (::poll(&p, 1, 10) <= 0) continue;
            const int fd = ::accept4(socket_, nullptr, nullptr, SOCK_CLOEXEC);
            if (fd < 0) continue;
            const timeval most{2, 0};
            ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &most, sizeof most);
            const std::unique_ptr<SSL, decltype(&SSL_free)> ssl(SSL_new(context_.get()), SSL_free);
            SSL_set_fd(ssl.get(), fd);
            if (SSL_accept(ssl.get()) == 1) answer(ssl.get());
            ::close(fd);
        }
    }
    static std::string between(const std::string& s, const std::string& from, const std::string& to) {
        const size_t a = s.find(from);
        return a == s.npos ? std::string() : s.substr(a + from.size(), s.find(to, a + from.size()) - a - from.size());
    }
    void answer(SSL* ssl) {
        std::string request;
        char part[4096];
        while (!request.contains("\r\n\r\n")) {
            const int n = SSL_read(ssl, part, sizeof part);
            if (n <= 0) return;
            request.append(part, size_t(n));
        }
        const std::string path = between(request, "GET ", " "), range = between(request, "Range: ", "\r\n");
        { const std::lock_guard lock(mutex_); requests_.push_back(range.empty() ? path : path + " " + range); }
        const auto say = [&](const std::string& head) { return SSL_write(ssl, head.data(), int(head.size())) > 0; };
        if (path == "/release" && status == 200) { say("HTTP/1.1 302 Found\r\nLocation: " + redirect + "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"); SSL_shutdown(ssl); return; }
        if (status != 200 || path != "/file") { say("HTTP/1.1 " + std::to_string(status == 200 ? 404 : status.load()) + " No\r\nContent-Length: 5\r\nConnection: close\r\n\r\nsorry"); SSL_shutdown(ssl); return; }
        const size_t total = zeros ? zeros.load() : file.size();
        size_t from = 0;
        std::string head = "HTTP/1.1 200 OK\r\n";
        if (ranges && !range.empty()) {
            from = std::stoul(between(range, "bytes=", "-"));
            head = "HTTP/1.1 206 Partial Content\r\nContent-Range: bytes " + std::to_string(from) + "-" + std::to_string(total - 1) + "/" + std::to_string(total) + "\r\n";
        }
        if (!say(head + "Content-Length: " + std::to_string(total - from) + "\r\nConnection: close\r\n\r\n")) return;
        const size_t end = lose_after ? std::min(total, from + lose_after) : total;
        static constexpr char kZeros[65536] = {};
        while (from < end && !stop_) {
            const size_t size = std::min(end - from, sizeof kZeros);
            if (SSL_write(ssl, zeros ? kZeros : file.data() + from, int(size)) <= 0) return;
            from += size;
            if (pause_ms) std::this_thread::sleep_for(std::chrono::milliseconds(pause_ms));
        }
        if (from == total) SSL_shutdown(ssl);
    }

    std::filesystem::path certificate_;
    std::unique_ptr<SSL_CTX, decltype(&SSL_CTX_free)> context_{nullptr, SSL_CTX_free};
    int socket_ = -1;
    std::string address_;
    mutable std::mutex mutex_;
    std::vector<std::string> requests_;
    std::atomic<bool> stop_ = false;
    std::thread thread_;
};
} // namespace pc2::launcher::test
