#pragma once
// Answers https:// connections badly: with a certificate that nobody trusts, or without encryption.
#include <atomic>
#include <csignal>
#include <memory>
#include <netinet/in.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

namespace pc2::llm::test {
class HandshakeServer {
public:
    explicit HandshakeServer(bool encrypted) {
        if (encrypted) context_.reset(own_certificate());
        socket_ = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t size = sizeof a;
        ok_ = (context_ || !encrypted) && ::bind(socket_, reinterpret_cast<sockaddr*>(&a), size) == 0 && ::listen(socket_, 16) == 0 && ::getsockname(socket_, reinterpret_cast<sockaddr*>(&a), &size) == 0;
        port_ = ntohs(a.sin_port);
        thread_ = std::thread([this] { serve(); });
    }
    ~HandshakeServer() {
        stop_ = true;
        thread_.join();
        ::close(socket_);
    }
    bool ok() const { return ok_; }
    std::string address() const { return "https://127.0.0.1:" + std::to_string(port_); }

private:
    static SSL_CTX* own_certificate() {
        const std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key(EVP_EC_gen("P-256"), EVP_PKEY_free);
        const std::unique_ptr<X509, decltype(&X509_free)> certificate(X509_new(), X509_free);
        X509* c = certificate.get();
        X509_set_version(c, X509_VERSION_3);
        ASN1_INTEGER_set(X509_get_serialNumber(c), 1);
        X509_gmtime_adj(X509_getm_notBefore(c), -3600);
        X509_gmtime_adj(X509_getm_notAfter(c), 3600);
        X509_set_pubkey(c, key.get());
        const std::unique_ptr<X509_NAME, decltype(&X509_NAME_free)> name(X509_NAME_new(), X509_NAME_free);
        X509_NAME_add_entry_by_txt(name.get(), "CN", MBSTRING_ASC, reinterpret_cast<const unsigned char*>("127.0.0.1"), -1, -1, 0);
        X509_set_subject_name(c, name.get());
        X509_set_issuer_name(c, name.get());
        SSL_CTX* context = SSL_CTX_new(TLS_server_method());
        if (X509_sign(c, key.get(), EVP_sha256()) && SSL_CTX_use_certificate(context, c) == 1 && SSL_CTX_use_PrivateKey(context, key.get()) == 1) return context;
        SSL_CTX_free(context);
        return nullptr;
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
            char hello[4096];
            if (context_) {
                SSL* ssl = SSL_new(context_.get());
                SSL_set_fd(ssl, fd);
                if (SSL_accept(ssl) == 1) SSL_read(ssl, hello, sizeof hello); // a client that trusts everybody would come here
                SSL_free(ssl);
            } else if (::recv(fd, hello, sizeof hello, 0) > 0) {
                static constexpr std::string_view kAnswer = "HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
                [[maybe_unused]] const ssize_t sent = ::send(fd, kAnswer.data(), kAnswer.size(), MSG_NOSIGNAL);
            }
            ::close(fd);
        }
    }

    std::unique_ptr<SSL_CTX, decltype(&SSL_CTX_free)> context_{nullptr, SSL_CTX_free};
    int socket_ = -1, port_ = 0;
    bool ok_ = false;
    std::atomic<bool> stop_ = false;
    std::thread thread_;
};
} // namespace pc2::llm::test
