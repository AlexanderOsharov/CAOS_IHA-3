// src/common/SharedLog.hpp
#pragma once
#include <cstdint>
#include <cstring>

constexpr size_t MAX_LOG_EVENTS = 1024;
constexpr size_t MAX_EVENT_SIZE = 256;

struct LogEvent {
    char message[MAX_EVENT_SIZE];
    volatile bool valid;
};

struct SharedLog {
    volatile pid_t owner_pid;         // PID активного логгера
    volatile uint64_t last_heartbeat; // временная метка
    volatile uint64_t head;           // индекс следующего события
    LogEvent events[MAX_LOG_EVENTS];
};

constexpr const char* LOG_SHM_NAME = "/cipher_log_shm_v33";
constexpr const char* LOG_SEM_NAME = "/cipher_log_sem_v33";