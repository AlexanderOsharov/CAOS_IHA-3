// src/cleanup/main.cpp
#include <iostream>
#include <filesystem>
#include <vector>
#include <cstring>
#include <sys/mman.h>
#include <fcntl.h>
#include <semaphore.h>
#include <unistd.h>

void remove_shm(const std::string& name) {
    if (shm_unlink(name.c_str()) == 0) {
        std::cout << "[Cleanup] Удалена разделяемая память: " << name << "\n";
    }
}

void remove_sem(const std::string& name) {
    if (sem_unlink(name.c_str()) == 0) {
        std::cout << "[Cleanup] Удалён семафор: " << name << "\n";
    }
}

void remove_monitor_fifos() {
    for (const auto& entry : std::filesystem::directory_iterator("/tmp")) {
        const std::string& path = entry.path().string();
        if (path.find("/tmp/cipher_monitor_") == 0) {
            if (std::filesystem::remove(path)) {
                std::cout << "[Cleanup] Удалён FIFO монитора: " << path << "\n";
            }
        }
    }
}

int main() {
    std::cout << "[Cleanup] Очистка IPC-ресурсов cipher_v33...\n";

    // Удаляем глобальные ресурсы логгера
    remove_shm("/cipher_log_shm_v33");
    remove_sem("/cipher_log_sem_v33");

    // Удаляем ресурсы менеджеров: /cipher_shm_<hash>, /cipher_mutex_<hash>
    for (const auto& entry : std::filesystem::directory_iterator("/dev/shm")) {
        const std::string& name = entry.path().filename().string();

        // Разделяемая память менеджера: /cipher_shm_*
        if (name.find("cipher_shm_") == 0) {
            remove_shm("/" + name);
        }
        // Семафор менеджера: sem.cipher_mutex_*
        else if (name.find("sem.cipher_mutex_") == 0) {
            // Имя семафора в sem_open: без "sem."
            std::string sem_name = "/" + name.substr(4);
            remove_sem(sem_name);
        }
    }

    // Удаляем FIFO мониторов
    remove_monitor_fifos();

    std::cout << "[Cleanup] Готово.\n";
    return 0;
}