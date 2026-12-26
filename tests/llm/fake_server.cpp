// fake_llm_server <port> <way> [milliseconds that an answer takes]: the server of the tests for trying the game by hand. Ends with Ctrl+C.
#include <cstdio>
#include <cstdlib>
#include "fake_server.h"

using namespace pc2::llm::test;

int main(int argc, char** argv) {
    const auto way = argc >= 3 ? ways().find(argv[2]) : ways().end();
    if (way == ways().end()) {
        std::fprintf(stderr, "usage: %s <port> <way> [milliseconds]\nways:", argv[0]);
        for (const auto& [name, handler] : ways()) std::fprintf(stderr, " %s", name.c_str());
        std::fputc('\n', stderr);
        return 2;
    }
    const auto began = std::chrono::steady_clock::now();
    const FakeServer server([&](const Request& r) {
        std::printf("%.1f s: %s %s, %zu bytes\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count(), r.method.c_str(), r.path.c_str(), r.body.size());
        std::fflush(stdout);
        Response a = way->second(r);
        if (argc > 3) a.delay = milliseconds(std::atoi(argv[3]));
        return a;
    }, std::atoi(argv[1]));
    if (!server.ok()) { std::perror("the port cannot be used"); return 1; }
    std::printf("%s %s\n", server.address().c_str(), argv[2]);
    std::fflush(stdout);
    for (;;) ::pause();
}
