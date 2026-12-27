#include "http_server.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <thread>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef int socklen_t;
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#define SOCKET int
#define INVALID_SOCKET -1
#define SOCKET_ERROR -1
#define closesocket(fd) close(fd)
#endif

namespace http {

namespace {

std::string url_decode(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '%' && i + 2 < in.size()) {
            char h = 0;
            for (int j = 0; j < 2; ++j) {
                char c = in[++i];
                h = (h << 4) | (c > '9' ? (c & 0xDF) - 'A' + 10 : c - '0');
            }
            out += h;
        } else if (in[i] == '+') {
            out += ' ';
        } else {
            out += in[i];
        }
    }
    return out;
}

std::string url_encode(const std::string& in) {
    std::string out;
    out.reserve(in.size() * 2);
    for (unsigned char c : in) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out += c;
        } else {
            char buf[4];
            snprintf(buf, sizeof(buf), "%%%02X", c);
            out += buf;
        }
    }
    return out;
}

std::string json_escape(const std::string& in) {
    std::string out;
    out.reserve(in.size() + 2);
    for (char c : in) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out += c; break;
        }
    }
    return out;
}

std::vector<std::string> split_path_query(const std::string& target,
                                          std::string& query) {
    query.clear();
    size_t q = target.find('?');
    if (q == std::string::npos) {
        return {target};
    }
    query = target.substr(q + 1);
    return {target.substr(0, q)};
}

std::string read_line(SOCKET fd) {
    std::string line;
    char c = 0;
    char prev = 0;
    while (recv(fd, &c, 1, 0) > 0) {
        if (prev == '\r' && c == '\n') break;
        if (c != '\r') line += c;
        prev = c;
    }
    return line;
}

std::string read_request(SOCKET fd, size_t max_len) {
    std::string buf;
    buf.reserve(max_len);
    char tmp[1024];
    while (buf.size() < max_len) {
        int n = recv(fd, tmp, sizeof(tmp), 0);
        if (n <= 0) break;
        buf.append(tmp, n);
        if (buf.find("\r\n\r\n") != std::string::npos) break;
    }
    return buf;
}

void send_response(SOCKET fd, int status, const std::string& body,
                   const std::string& content_type = "application/json") {
    std::ostringstream oss;
    oss << "HTTP/1.1 " << status << " OK\r\n";
    oss << "Content-Type: " << content_type << "\r\n";
    oss << "Content-Length: " << body.size() << "\r\n";
    oss << "Access-Control-Allow-Origin: *\r\n";
    oss << "Connection: close\r\n";
    oss << "\r\n";
    oss << body;
    std::string resp = oss.str();
    send(fd, resp.c_str(), static_cast<int>(resp.size()), 0);
}

} // namespace

struct Server::Impl {
    SOCKET listen_fd = INVALID_SOCKET;
    std::atomic<bool> running{false};
    std::unordered_map<std::string, Handler> handlers;
    std::thread server_thread;
};

Server::Server() : impl_(std::make_unique<Impl>()) {}

Server::~Server() {
    stop();
}

void Server::register_handler(const std::string& path, Handler h) {
    impl_->handlers[path] = std::move(h);
}

void Server::start(uint16_t port) {
    if (impl_->running.exchange(true)) return;

#ifdef _WIN32
    WSADATA wsa = {};
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif

    impl_->listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (impl_->listen_fd == INVALID_SOCKET) {
        std::perror("socket");
        return;
    }

    int opt = 1;
    setsockopt(impl_->listen_fd, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);

    if (bind(impl_->listen_fd, reinterpret_cast<sockaddr*>(&addr),
             sizeof(addr)) == SOCKET_ERROR) {
        std::perror("bind");
        closesocket(impl_->listen_fd);
        impl_->listen_fd = INVALID_SOCKET;
        impl_->running.store(false);
        return;
    }

    if (listen(impl_->listen_fd, 16) == SOCKET_ERROR) {
        std::perror("listen");
        closesocket(impl_->listen_fd);
        impl_->listen_fd = INVALID_SOCKET;
        impl_->running.store(false);
        return;
    }

    impl_->server_thread = std::thread([this]() {
        while (impl_->running.load()) {
            fd_set rfds;
            FD_ZERO(&rfds);
            FD_SET(impl_->listen_fd, &rfds);
            timeval tv = {1, 0};
            int rc = select(static_cast<int>(impl_->listen_fd) + 1, &rfds,
                            nullptr, nullptr, &tv);
            if (rc <= 0) continue;
            if (!FD_ISSET(impl_->listen_fd, &rfds)) continue;

            SOCKET client = accept(impl_->listen_fd, nullptr, nullptr);
            if (client == INVALID_SOCKET) continue;

            std::thread([this, client]() {
                std::string request = read_request(client, 65536);
                if (request.empty()) {
                    closesocket(client);
                    return;
                }

                size_t first_line_end = request.find("\r\n");
                if (first_line_end == std::string::npos) {
                    send_response(client, 400, "{\"error\":\"bad_request\"}");
                    closesocket(client);
                    return;
                }
                std::string first_line = request.substr(0, first_line_end);

                // Parse "GET /path?query HTTP/1.1"
                size_t sp1 = first_line.find(' ');
                size_t sp2 = first_line.find(' ', sp1 + 1);
                if (sp1 == std::string::npos || sp2 == std::string::npos) {
                    send_response(client, 400, "{\"error\":\"bad_request\"}");
                    closesocket(client);
                    return;
                }
                std::string method = first_line.substr(0, sp1);
                std::string target = first_line.substr(sp1 + 1, sp2 - sp1 - 1);

                if (method != "GET") {
                    send_response(client, 405, "{\"error\":\"method_not_allowed\"}");
                    closesocket(client);
                    return;
                }

                std::string query;
                auto parts = split_path_query(target, query);
                std::string path = parts[0];

                auto it = impl_->handlers.find(path);
                if (it == impl_->handlers.end()) {
                    send_response(client, 404, "{\"error\":\"not_found\"}");
                    closesocket(client);
                    return;
                }

                std::string body = it->second(path, query);
                send_response(client, 200, body);
                closesocket(client);
            }).detach();
        }
    });
}

void Server::stop() {
    if (!impl_->running.exchange(false)) return;
    if (impl_->listen_fd != INVALID_SOCKET) {
        closesocket(impl_->listen_fd);
        impl_->listen_fd = INVALID_SOCKET;
    }
    if (impl_->server_thread.joinable()) {
        impl_->server_thread.join();
    }
#ifdef _WIN32
    WSACleanup();
#endif
}

} // namespace http
