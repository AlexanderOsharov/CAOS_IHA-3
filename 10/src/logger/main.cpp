#include <iostream>
#include <sys/mman.h>
#include <fcntl.h>
#include <semaphore.h>
#include <signal.h>
#include <unistd.h>
#include <cstring>
#include <ctime>
#include "../common/SharedLog.hpp"

SharedLog* g_log = nullptr;
sem_t* g_sem = nullptr;
volatile bool g_running = true;

void signalHandler(int sig) {
    g_running = false;
}

bool tryAcquireOwnership() {
    sem_wait(g_sem);
    pid_t current = g_log->owner_pid;
    if (current == 0) {
        // Первый запуск
        g_log->owner_pid = getpid();
        g_log->last_heartbeat = time(nullptr);
        sem_post(g_sem);
        return true;
    }

    // Проверка живости
    if (kill(current, 0) == -1 && errno == ESRCH) {
        std::cout << "[Logger] Захватил владение от мёртвого PID " << current << "\n";
        g_log->owner_pid = getpid();
        g_log->last_heartbeat = time(nullptr);
        sem_post(g_sem);
        return true;
    }

    // Владелец жив
    sem_post(g_sem);
    return false;
}

// Добавляем обработку SIGHUP
void cleanupAndExit(int sig) {
    g_running = false;
    // Дожидаемся завершения цикла heartbeat
    while (g_running) usleep(10000);
    // Ресурсы НЕ удаляем — они остаются для мониторов
    exit(0);
}

int main() {
    signal(SIGINT, cleanupAndExit);
    signal(SIGTERM, cleanupAndExit);
    signal(SIGHUP,  cleanupAndExit);

    // Открываем БЕЗ O_EXCL
    int fd = shm_open(LOG_SHM_NAME, O_CREAT | O_RDWR, 0666);
    if (fd == -1) {
        perror("[Logger] shm_open");
        return 1;
    }
    ftruncate(fd, sizeof(SharedLog));
    g_log = static_cast<SharedLog*>(mmap(nullptr, sizeof(SharedLog), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0));
    close(fd);
    if (g_log == MAP_FAILED) {
        perror("[Logger] mmap");
        return 1;
    }

    g_sem = sem_open(LOG_SEM_NAME, O_CREAT, 0666, 1);
    if (g_sem == SEM_FAILED) {
        perror("[Logger] sem_open");
        return 1;
    }

    if (!tryAcquireOwnership()) {
        std::cerr << "[Logger] Активный логгер уже запущен.\n";
        return 1;
    }

    std::cout << "[Logger] Запущен. PID: " << getpid() << "\n";

    // Heartbeat каждую секунду
    while (g_running) {
        sem_wait(g_sem);
        g_log->last_heartbeat = time(nullptr);
        sem_post(g_sem);
        sleep(1);
    }

    // Не удаляем ресурсы — они остаются для мониторов
    return 0;
}