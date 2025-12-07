// src/common/SharedDefs.hpp
#pragma once
#include <cstdint>
#include <cstring>

// Имя разделяемой памяти и семафора
constexpr const char* SHM_NAME = "/cipher_shm_v33";
constexpr const char* SEM_NAME = "/cipher_mutex_v33";

// Единый размер фрагмента (фиксированный — для предсказуемости)
constexpr size_t FRAGMENT_MAX_BYTES = 1024;      // 1 KB на фрагмент
constexpr size_t ENCRYPTED_PER_BYTE = 4;        // 4 символа на байт
constexpr size_t FRAGMENT_MAX_ENCRYPTED = FRAGMENT_MAX_BYTES * ENCRYPTED_PER_BYTE;

// Структура одного фрагмента (без фиксированного массива)
struct Fragment {
    volatile bool processed;
    volatile bool completed;
    pid_t worker_pid;
    size_t size;
    // Данные хранятся отдельно: original и encrypted — в динамической части
};

// Заголовок разделяемой памяти
struct SharedHeader {
    size_t total_fragments;
    volatile bool finished;
};