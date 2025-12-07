// src/common/LoggerClient.hpp
#pragma once
#include "SharedLog.hpp"
#include <sys/mman.h>
#include <fcntl.h>
#include <semaphore.h>
#include <string>
#include <vector>
#include <ctime>

class LoggerClient {
public:
    static bool connect() {
        int fd = shm_open(LOG_SHM_NAME, O_RDWR, 0);
        if (fd == -1) return false;
        s_log = static_cast<SharedLog*>(mmap(nullptr, sizeof(SharedLog), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0));
        close(fd);
        s_sem = sem_open(LOG_SEM_NAME, 0);
        return s_log != MAP_FAILED && s_sem != SEM_FAILED;
    }

    static void log(const std::string& msg) {
        if (!s_log || !s_sem) return;
        sem_wait(s_sem);
        uint64_t idx = s_log->head % MAX_LOG_EVENTS;
        strncpy(s_log->events[idx].message, msg.c_str(), MAX_EVENT_SIZE - 1);
        s_log->events[idx].message[MAX_EVENT_SIZE - 1] = '\0';
        s_log->events[idx].valid = true;
        s_log->head++;
        sem_post(s_sem);
    }

    static std::vector<std::string> getHistory() {
        std::vector<std::string> hist;
        if (!s_log || !s_sem) return hist;
        sem_wait(s_sem);
        for (uint64_t i = 0; i < s_log->head; ++i) {
            uint64_t idx = i % MAX_LOG_EVENTS;
            if (s_log->events[idx].valid) {
                hist.emplace_back(s_log->events[idx].message);
            }
        }
        sem_post(s_sem);
        return hist;
    }

    static uint64_t getCurrentHead() {
        if (!s_log) return 0;
        sem_wait(s_sem);
        uint64_t h = s_log->head;
        sem_post(s_sem);
        return h;
    }

    static std::string getEvent(uint64_t index) {
        if (!s_log) return "";
        uint64_t idx = index % MAX_LOG_EVENTS;
        if (s_log->events[idx].valid) {
            return std::string(s_log->events[idx].message);
        }
        return "";
    }

private:
    static SharedLog* s_log;
    static sem_t* s_sem;
};

SharedLog* LoggerClient::s_log = nullptr;
sem_t* LoggerClient::s_sem = nullptr;