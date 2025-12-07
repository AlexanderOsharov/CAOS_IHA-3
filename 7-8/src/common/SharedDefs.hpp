// src/common/SharedDefs.hpp
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <functional>

constexpr size_t FRAGMENT_MAX_BYTES = 1024;
constexpr size_t ENCRYPTED_PER_BYTE = 4;
constexpr size_t FRAGMENT_MAX_ENCRYPTED = FRAGMENT_MAX_BYTES * ENCRYPTED_PER_BYTE;

struct Fragment {
    volatile bool processed;
    volatile bool completed;
    pid_t worker_pid;
    size_t size; // актуальный размер (для расшифровки — длина байтов)
};

struct SharedHeader {
    volatile bool manager_active; // защита от двойного запуска
    size_t total_fragments;
    volatile bool finished;
};

// Генерация уникального имени на основе пути
inline std::string makeShmName(const std::string& path) {
    size_t hash = std::hash<std::string>{}(std::filesystem::absolute(path).string());
    return ("/cipher_shm_" + std::to_string(hash)).substr(0, 30);
}
inline std::string makeSemName(const std::string& path) {
    size_t hash = std::hash<std::string>{}(std::filesystem::absolute(path).string());
    return ("/cipher_mutex_" + std::to_string(hash)).substr(0, 30);
}