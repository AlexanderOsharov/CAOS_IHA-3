// src/common/SharedLogManager.hpp
#pragma once
#include "SharedLog.hpp"
#include <sys/mman.h>
#include <fcntl.h>
#include <semaphore.h>
#include <unistd.h>
#include <string>

class SharedLogManager {
public:
    static bool initAsWriter() {
        // Создаём или подключаемся
        int fd = shm_open(LOG_SHM_NAME, O_CREAT | O_RDWR, 0666);
        if (fd == -1) return false;
        ftruncate(fd, sizeof(SharedLog));
        s_log = static_cast<SharedLog*>(mmap(nullptr, sizeof(SharedLog), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0));
        close(fd);
        if (s_log == MAP_FAILED) return false;

        s_sem = sem_open(LOG_SEM_NAME, O_CREAT, 0666, 1);
        if (s_sem == SEM_FAILED) return false;

        // Инициализация (только первый раз)
        sem_wait(s_sem);
        static bool initialized = false;
        if (!initialized) {
            s_log->head = 0;
            for (size_t i = 0; i < MAX_LOG_EVENTS; ++i) {
                s_log->events[i].valid = false;
            }
            initialized = true;
        }
        sem_post(s_sem);
        return true;
    }

    static bool initAsReader() {
        int fd = shm_open(LOG_SHM_NAME, O_RDWR, 0);
        if (fd == -1) return false;
        s_log = static_cast<SharedLog*>(mmap(nullptr, sizeof(SharedLog), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0));
        close(fd);
        if (s_log == MAP_FAILED) return false;

        s_sem = sem_open(LOG_SEM_NAME, 0);
        return s_sem != SEM_FAILED;
    }

    static void logEvent(const std::string& msg) {
        if (!s_log || !s_sem) return;
        sem_wait(s_sem);
        uint64_t idx = s_log->head % MAX_LOG_EVENTS;
        strncpy(s_log->events[idx].message, msg.c_str(), MAX_EVENT_SIZE - 1);
        s_log->events[idx].message[MAX_EVENT_SIZE - 1] = '\0';
        s_log->events[idx].valid = true;
        s_log->head++;
        sem_post(s_sem);
    }

    static uint64_t getHead() {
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

SharedLog* SharedLogManager::s_log = nullptr;
sem_t* SharedLogManager::s_sem = nullptr;