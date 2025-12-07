cmake_minimum_required(VERSION 3.14)
project(cipher_v33 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Threads REQUIRED)

# Общие файлы
set(COMMON_SOURCES
    src/CipherCore.cpp
    src/KeyManager.cpp
    src/KeyProtector.cpp
)

set(COMMON_HEADERS
    src/common/SharedDefs.hpp
    src/common/LoggerClient.hpp
)

# Logger
add_executable(cipher_logger
    src/logger/main.cpp
)

# Manager
add_executable(cipher_manager
    src/manager/main.cpp
    ${COMMON_SOURCES}
)

# Worker
add_executable(cipher_worker
    src/worker/main.cpp
    ${COMMON_SOURCES}
)

# Monitor
add_executable(cipher_monitor
    src/monitor/main.cpp
)

# Cleanup
add_executable(cipher_cleanup
    src/cleanup/main.cpp
)

target_include_directories(cipher_logger   PRIVATE src/common)

target_include_directories(cipher_manager PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/common
    ${CMAKE_SOURCE_DIR}/third_party
)

target_include_directories(cipher_worker PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/common
    ${CMAKE_SOURCE_DIR}/third_party
)

target_include_directories(cipher_monitor  PRIVATE src/common)

target_link_libraries(cipher_logger   Threads::Threads rt)
target_link_libraries(cipher_monitor Threads::Threads rt)
target_link_libraries(cipher_manager Threads::Threads rt)
target_link_libraries(cipher_worker Threads::Threads rt)
target_link_libraries(cipher_cleanup Threads::Threads rt)