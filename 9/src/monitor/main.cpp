// src/monitor/main.cpp
#include <iostream>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <cstring>
#include <string>

constexpr const char* FIFO_PATH = "/tmp/cipher_monitor_v33.fifo";
bool g_running = true;

void signalHandler(int sig) {
    std::cout << "\n[Monitor] Завершаем работу...\n";
    g_running = false;
}

int main() {
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);

    // Создаём FIFO
    if (mkfifo(FIFO_PATH, 0666) == -1 && errno != EEXIST) {
        perror("[Monitor] mkfifo");
        return 1;
    }

    std::cout << "[Monitor] Запущен. Ожидание событий...\n";
    std::cout << "========================================\n";

    int fd = open(FIFO_PATH, O_RDONLY);
    if (fd == -1) {
        perror("[Monitor] open FIFO");
        return 1;
    }

    char buffer[1024];
    while (g_running) {
        ssize_t bytes = read(fd, buffer, sizeof(buffer) - 1);
        if (bytes > 0) {
            buffer[bytes] = '\0';
            std::cout << "[LOG] " << buffer;
            std::cout.flush();
        }
        usleep(10000); // 10 мс
    }

    close(fd);
    unlink(FIFO_PATH);
    return 0;
}