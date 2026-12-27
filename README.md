# dns-resolver

Cross-platform C++ DNS resolver for iOS, Android, and Windows.

Built on the system resolver (`getaddrinfo` / Winsock) with zero external
dependencies. C++17, CMake, async + sync APIs.

## Features

- Synchronous `resolve()` with configurable timeout
- Asynchronous `resolve_async()` with callback
- IPv4 / IPv6 / Any address family
- Thread-safe, RAII socket subsystem init/shutdown (`WSAStartup` on Windows)
- Works on iOS, Android (NDK), Windows, macOS, Linux

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Output: `build/libdns_resolver.a` (static) or shared with `-DBUILD_SHARED_LIBS=ON`.

### Platform notes

| Platform | Toolchain | Link libs |
|----------|-----------|-----------|
| iOS | Xcode / CMake + toolchain | SystemConfiguration, CoreFoundation |
| Android | NDK + CMake | log |
| Windows | Visual Studio / CMake | ws2_32 |
| macOS / Linux | CMake | none |

## Usage

```cpp
#include "dns_resolver.h"

int main() {
    dns::Resolver r;
    r.initialize();

    std::vector<dns::Endpoint> eps;
    auto err = r.resolve("example.com", 443,
                         dns::AddressFamily::Any, 5000, eps);

    for (const auto& e : eps) {
        printf("%s -> %s:%u\n", e.host.c_str(), e.ip.c_str(), e.port);
    }

    r.shutdown();
    return 0;
}
```

Async:

```cpp
r.resolve_async("example.com", 443, dns::AddressFamily::Any, 5000,
    [](dns::ResolveError err, std::vector<dns::Endpoint> eps) {
        // handle result
    });
```

## Web UI

Build and run the bundled HTTP server for a browser-based UI:

```bash
cmake --build build --target dns_web_server -j
./build/dns_web_server 8080
# Open http://localhost:8080
```

The server exposes:
- `GET /` — web UI
- `GET /api/resolve?host=...&port=...&family=...&timeout=...` — JSON API

## Platform wrappers (to add)

- iOS: Objective-C thin wrapper over the C++ core
- Android: Java/Kotlin + JNI
- Windows: C# (.NET) or C++ wrapper

## License

MIT. See `LICENSE`.
