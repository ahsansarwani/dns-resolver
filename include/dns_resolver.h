#ifndef DNS_RESOLVER_H
#define DNS_RESOLVER_H

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace dns {

enum class AddressFamily {
    IPv4,
    IPv6,
    Any,
};

enum class ResolveError {
    None,
    NotFound,
    TemporaryFailure,
    PermanentFailure,
    InvalidArgument,
    NetworkUnreachable,
    Timeout,
    Unknown,
};

struct Endpoint {
    std::string host;
    std::string ip;
    uint16_t port = 0;
    AddressFamily family = AddressFamily::Any;
};

using ResolveCallback = std::function<void(ResolveError, std::vector<Endpoint>)>;

class Resolver {
public:
    Resolver();
    ~Resolver();

    Resolver(const Resolver&) = delete;
    Resolver& operator=(const Resolver&) = delete;
    Resolver(Resolver&&) = default;
    Resolver& operator=(Resolver&&) = default;

    // Initialize platform socket subsystem (idempotent). Call once before resolving.
    ResolveError initialize();

    // Synchronous resolve. Blocks until complete or timeout.
    ResolveError resolve(const std::string& host, uint16_t port,
                         AddressFamily family, int timeout_ms,
                         std::vector<Endpoint>& out);

    // Asynchronous resolve. Calls cb on an internal thread when done.
    void resolve_async(const std::string& host, uint16_t port,
                       AddressFamily family, int timeout_ms,
                       ResolveCallback cb);

    // Shutdown platform socket subsystem. Call once at exit.
    void shutdown();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace dns

#endif // DNS_RESOLVER_H
