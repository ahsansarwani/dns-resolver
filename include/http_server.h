#ifndef HTTP_SERVER_H
#define HTTP_SERVER_H

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace http {

class Server {
public:
    using Handler = std::function<std::string(const std::string& path,
                                              const std::string& query)>;

    Server();
    ~Server();

    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    void register_handler(const std::string& path, Handler h);
    void start(uint16_t port);
    void stop();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace http

#endif // HTTP_SERVER_H
