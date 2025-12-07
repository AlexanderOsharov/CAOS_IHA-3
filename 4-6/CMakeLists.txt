cmake_minimum_required(VERSION 3.14)
project(cipher_v33 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_BUILD_TYPE Release)

find_package(Threads REQUIRED)

add_executable(cipher_v33
    src/main.cpp
    src/CipherCore.cpp
    src/KeyManager.cpp
    src/KeyProtector.cpp
    src/SharedMemory.cpp
)

target_include_directories(cipher_v33 PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/third_party
)

target_link_libraries(cipher_v33 Threads::Threads)