cmake_minimum_required(VERSION 3.16)
project(dns_resolver VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(GNUInstallDirs)

option(BUILD_TESTS "Build unit tests" OFF)
option(BUILD_SHARED_LIBS "Build shared library" OFF)

set(DNS_RESOLVER_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/include")
set(DNS_RESOLVER_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src")

add_library(dns_resolver
    ${DNS_RESOLVER_SRC_DIR}/dns_resolver.cpp
    ${DNS_RESOLVER_SRC_DIR}/platform.cpp
    ${DNS_RESOLVER_SRC_DIR}/http_server.cpp
)

target_include_directories(dns_resolver PUBLIC
    $<INSTALL_INTERFACE:include>
    ${DNS_RESOLVER_INCLUDE_DIR}
)

target_compile_features(dns_resolver PUBLIC cxx_std_17)

# Windows needs ws2_32 for sockets
if(WIN32)
    target_link_libraries(dns_resolver PUBLIC ws2_32)
endif()

if(ANDROID)
    target_link_libraries(dns_resolver PUBLIC log)
endif()

add_executable(dns_web_server
    ${DNS_RESOLVER_SRC_DIR}/web_server_main.cpp
)
target_link_libraries(dns_web_server PRIVATE dns_resolver)

install(TARGETS dns_resolver
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(TARGETS dns_web_server
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(DIRECTORY ${DNS_RESOLVER_INCLUDE_DIR}/ DESTINATION include)

if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
