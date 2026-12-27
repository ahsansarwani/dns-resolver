#include "dns_resolver.h"
#include "http_server.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#if !defined(_WIN32)
#include <unistd.h>
#endif

static std::string read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return {};
    std::streamsize size = in.tellg();
    in.seekg(0, std::ios::beg);
    std::string buf;
    buf.resize(static_cast<size_t>(size));
    if (size > 0) in.read(buf.data(), size);
    return buf;
}

static std::string json_escape(const std::string& in) {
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

static const char* err_str(dns::ResolveError e) {
    switch (e) {
        case dns::ResolveError::None: return "none";
        case dns::ResolveError::NotFound: return "not_found";
        case dns::ResolveError::TemporaryFailure: return "temporary_failure";
        case dns::ResolveError::PermanentFailure: return "permanent_failure";
        case dns::ResolveError::InvalidArgument: return "invalid_argument";
        case dns::ResolveError::NetworkUnreachable: return "network_unreachable";
        case dns::ResolveError::Timeout: return "timeout";
        default: return "unknown";
    }
}

static std::string build_json(dns::ResolveError err,
                              const std::vector<dns::Endpoint>& eps) {
    std::ostringstream oss;
    oss << "{\"error\":\"" << err_str(err) << "\",\"results\":[";
    for (size_t i = 0; i < eps.size(); ++i) {
        if (i) oss << ",";
        oss << "{\"host\":\"" << json_escape(eps[i].host)
            << "\",\"ip\":\"" << json_escape(eps[i].ip)
            << "\",\"port\":" << eps[i].port << "}";
    }
    oss << "]}";
    return oss.str();
}

static std::string get_param(const std::string& query, const char* key) {
    size_t k = query.find(key);
    if (k == std::string::npos) return {};
    k += std::strlen(key);
    size_t end = query.find('&', k);
    if (end == std::string::npos) end = query.size();
    return query.substr(k, end - k);
}

int main(int argc, char** argv) {
    uint16_t port = 8080;
    if (argc > 1) port = static_cast<uint16_t>(std::atoi(argv[1]));

    std::string html = read_file("web/index.html");

    dns::Resolver resolver;
    if (resolver.initialize() != dns::ResolveError::None) {
        std::cerr << "Failed to initialize resolver" << std::endl;
        return 1;
    }

    http::Server server;
    server.register_handler("/", [&html](const std::string&, const std::string&) {
        return html;
    });
    server.register_handler("/api/resolve", [&resolver](const std::string&,
                                                        const std::string& query) {
        std::string host = get_param(query, "host=");
        std::string port_s = get_param(query, "port=");
        std::string family_s = get_param(query, "family=");
        std::string timeout_s = get_param(query, "timeout=");

        uint16_t port_val = 443;
        if (!port_s.empty()) port_val = static_cast<uint16_t>(std::atoi(port_s.c_str()));

        dns::AddressFamily family = dns::AddressFamily::Any;
        if (family_s == "ipv4") family = dns::AddressFamily::IPv4;
        else if (family_s == "ipv6") family = dns::AddressFamily::IPv6;

        int timeout_ms = 5000;
        if (!timeout_s.empty()) timeout_ms = std::atoi(timeout_s.c_str());

        std::vector<dns::Endpoint> eps;
        auto err = resolver.resolve(host, port_val, family, timeout_ms, eps);
        if (err == dns::ResolveError::None && eps.empty())
            err = dns::ResolveError::NotFound;
        return build_json(err, eps);
    });

    std::cout << "DNS Resolver web UI on http://localhost:" << port << std::endl;
    server.start(port);

    // Keep process alive until interrupted (Ctrl+C)
    std::atomic<bool> keep_running{true};
#if defined(_WIN32)
    while (keep_running) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
#else
    while (keep_running) {
        ::pause();
    }
#endif

    server.stop();
    resolver.shutdown();
    return 0;
}
