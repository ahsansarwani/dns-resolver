#include "dns_resolver.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <future>
#include <mutex>
#include <thread>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace dns {

namespace {

ResolveError translate_eci(int eci) {
    switch (eci) {
        case 0: return ResolveError::None;
#ifdef EAI_NONAME
        case EAI_NONAME: return ResolveError::NotFound;
#endif
#ifdef EAI_AGAIN
        case EAI_AGAIN: return ResolveError::TemporaryFailure;
#endif
#ifdef EAI_FAIL
        case EAI_FAIL: return ResolveError::PermanentFailure;
#endif
#ifdef EAI_FAMILY
        case EAI_FAMILY: return ResolveError::InvalidArgument;
#endif
#ifdef EAI_MEMORY
        case EAI_MEMORY: return ResolveError::PermanentFailure;
#endif
#ifdef EAI_NODATA
        case EAI_NODATA: return ResolveError::NotFound;
#endif
#ifdef EAI_SERVICE
        case EAI_SERVICE: return ResolveError::InvalidArgument;
#endif
#ifdef EAI_SOCKTYPE
        case EAI_SOCKTYPE: return ResolveError::InvalidArgument;
#endif
#ifdef EAI_SYSTEM
        case EAI_SYSTEM: return ResolveError::NetworkUnreachable;
#endif
        default: return ResolveError::Unknown;
    }
}

AddressFamily to_ai_family(AddressFamily f) {
    switch (f) {
        case AddressFamily::IPv4: return AddressFamily::IPv4;
        case AddressFamily::IPv6: return AddressFamily::IPv6;
        case AddressFamily::Any: return AddressFamily::Any;
    }
    return AddressFamily::Any;
}

int to_addrinfo_family(AddressFamily f) {
    switch (f) {
        case AddressFamily::IPv4: return AF_INET;
        case AddressFamily::IPv6: return AF_INET6;
        case AddressFamily::Any: return AF_UNSPEC;
    }
    return AF_UNSPEC;
}

std::string sockaddr_to_ip(const sockaddr* sa) {
    if (!sa) return {};
    char buf[INET6_ADDRSTRLEN] = {0};
    if (sa->sa_family == AF_INET) {
        const auto* in = reinterpret_cast<const sockaddr_in*>(sa);
        if (inet_ntop(AF_INET, &in->sin_addr, buf, sizeof(buf))) return buf;
    } else if (sa->sa_family == AF_INET6) {
        const auto* in6 = reinterpret_cast<const sockaddr_in6*>(sa);
        if (inet_ntop(AF_INET6, &in6->sin6_addr, buf, sizeof(buf))) return buf;
    }
    return {};
}

} // namespace

struct Resolver::Impl {
#ifdef _WIN32
    std::atomic<bool> winsock_initialized{false};
#endif
};

Resolver::Resolver() : impl_(std::make_unique<Impl>()) {}

Resolver::~Resolver() {
    shutdown();
}

ResolveError Resolver::initialize() {
#ifdef _WIN32
    if (impl_->winsock_initialized.exchange(true)) return ResolveError::None;
    WSADATA wsa = {};
    int rc = WSAStartup(MAKEWORD(2, 2), &wsa);
    if (rc != 0) {
        impl_->winsock_initialized.store(false);
        return ResolveError::NetworkUnreachable;
    }
    return ResolveError::None;
#else
    return ResolveError::None;
#endif
}

void Resolver::shutdown() {
#ifdef _WIN32
    if (impl_->winsock_initialized.exchange(false)) {
        WSACleanup();
    }
#endif
}

ResolveError Resolver::resolve(const std::string& host, uint16_t port,
                               AddressFamily family, int timeout_ms,
                               std::vector<Endpoint>& out) {
    out.clear();

    if (host.empty()) return ResolveError::InvalidArgument;

    auto worker = [&]() -> ResolveError {
        addrinfo hints = {};
        hints.ai_family = to_addrinfo_family(family);
        hints.ai_socktype = SOCK_STREAM;
        hints.ai_protocol = IPPROTO_TCP;

        char port_buf[16] = {};
        snprintf(port_buf, sizeof(port_buf), "%u", static_cast<unsigned>(port));

        addrinfo* result = nullptr;
        int eci = getaddrinfo(host.c_str(), port_buf, &hints, &result);
        if (eci != 0) return translate_eci(eci);

        std::vector<Endpoint> tmp;
        for (addrinfo* rp = result; rp != nullptr; rp = rp->ai_next) {
            Endpoint ep;
            ep.host = host;
            ep.port = port;
            ep.family = family;
            ep.ip = sockaddr_to_ip(rp->ai_addr);
            if (!ep.ip.empty()) tmp.push_back(std::move(ep));
        }
        freeaddrinfo(result);

        out = std::move(tmp);
        return out.empty() ? ResolveError::NotFound : ResolveError::None;
    };

    std::packaged_task<ResolveError()> task(std::move(worker));
    std::future<ResolveError> fut = task.get_future();
    std::thread t(std::move(task));
    t.detach();

    if (timeout_ms <= 0) {
        return fut.get();
    }
    auto status = fut.wait_for(std::chrono::milliseconds(timeout_ms));
    if (status == std::future_status::ready) {
        return fut.get();
    }
    return ResolveError::Timeout;
}

void Resolver::resolve_async(const std::string& host, uint16_t port,
                             AddressFamily family, int timeout_ms,
                             ResolveCallback cb) {
    std::thread([this, host, port, family, timeout_ms, cb = std::move(cb)]() mutable {
        std::vector<Endpoint> out;
        auto err = resolve(host, port, family, timeout_ms, out);
        cb(err, std::move(out));
    }).detach();
}

} // namespace dns
