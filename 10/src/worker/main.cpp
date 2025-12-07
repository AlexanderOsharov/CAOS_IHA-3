// src/worker/main.cpp
#include <iostream>
#include <sys/mman.h>
#include <sys/stat.h>
#include <mqueue.h>
#include <fcntl.h>
#include <unistd.h>
#include <semaphore.h>
#include <signal.h>
#include <filesystem>
#include <chrono>
#include <thread>
#include <vector>
#include <string>
#include <cstring>
#include "../common/SharedDefs.hpp"
#include "../common/SharedLog.hpp"
#include "../common/SharedLogManager.hpp"
#include "../common/LoggerClient.hpp"
//#include "../common/LogBroadcaster.hpp"
#include "../CipherCore.hpp"
#include "../KeyManager.hpp"

SharedHeader* g_header = nullptr;
Fragment* g_fragments = nullptr;
uint8_t* g_originals = nullptr;
char* g_encrypteds = nullptr;
sem_t* g_mutex = nullptr;
int g_shm_fd = -1;
std::string g_inputPath;
std::string g_shm_name, g_sem_name;
constexpr const char* FIFO_PATH = "/tmp/cipher_monitor_v33.fifo";
constexpr const char* MQ_NAME = "/cipher_v33";

void cleanup() {
    if (g_header) {
        munmap(g_header, 0);
        g_header = nullptr;
    }
    if (g_shm_fd != -1) {
        close(g_shm_fd);
        g_shm_fd = -1;
    }
    if (g_mutex) {
        sem_close(g_mutex);
        g_mutex = nullptr;
    }

    //LogBroadcaster::closeAll();
}

void signalHandler(int sig) {
    cleanup();
    exit(0);
}

void sendLog(const std::string& msg) {
    int fd = open(FIFO_PATH, O_WRONLY | O_NONBLOCK);
    if (fd != -1) {
        write(fd, msg.c_str(), msg.size());
        close(fd);
    }
}

void sendLogToMonitors(const std:: string& msg) {
    mqd_t mq = mq_open(MQ_NAME, O_WRONLY | O_NONBLOCK);
    if (mq != (mqd_t)-1) {
        mq_send(mq, msg.c_str(), msg.size(), 1);
        mq_close(mq);
    }
}

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "[Worker] Использование: " << argv[0] << " <input_file>\n";
        return 1;
    }

    g_inputPath = argv[1];
    g_shm_name = makeShmName(g_inputPath);
    g_sem_name = makeSemName(g_inputPath);

    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);

    //LogBroadcaster::init();
    //if (!SharedLogManager::initAsWriter()) {
        //std::cerr << "[Manager] Не удалось инициализировать лог\n";
        //return 1;
    //}
    //LoggerClient::connect();
    if (!LoggerClient::connect()) {
        std::cerr << "[Manager] Ошибка: запустите cipher_logger!\n";
        return 1;
    }

    // Подключение с ожиданием
    for (int attempt = 0; attempt < 20; ++attempt) {
        g_shm_fd = shm_open(g_shm_name.c_str(), O_RDWR, 0);
        if (g_shm_fd != -1) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    if (g_shm_fd == -1) {
        std::cerr << "[Worker] Не удалось подключиться к менеджеру\n";
        return 1;
    }

    struct stat sb;
    if (fstat(g_shm_fd, &sb) == -1) {
        perror("[Worker] fstat");
        cleanup();
        return 1;
    }

    void* mem = mmap(nullptr, sb.st_size, PROT_READ | PROT_WRITE, MAP_SHARED, g_shm_fd, 0);
    if (mem == MAP_FAILED) {
        perror("[Worker] mmap");
        cleanup();
        return 1;
    }

    g_header = static_cast<SharedHeader*>(mem);
    size_t n = g_header->total_fragments;
    g_fragments = reinterpret_cast<Fragment*>(g_header + 1);
    g_originals = reinterpret_cast<uint8_t*>(g_fragments + n);
    g_encrypteds = reinterpret_cast<char*>(g_originals + n * FRAGMENT_MAX_BYTES);

    g_mutex = sem_open(g_sem_name.c_str(), 0);
    if (g_mutex == SEM_FAILED) {
        perror("[Worker] sem_open");
        cleanup();
        return 1;
    }

    // Ключ
    std::string basePath = g_inputPath.substr(0, g_inputPath.find_last_of('.'));
    KeyManager::Key key;
    if (!KeyManager::loadProtectedKey(basePath + ".key.enc", key)) {
        std::cerr << "[Worker] Не удалось загрузить ключ: " << basePath << ".key.enc\n";
        cleanup();
        return 1;
    }

    bool isEncrypt = (g_inputPath.substr(g_inputPath.find_last_of('.')) == ".txt");
    std::cout << "[Worker PID " << getpid() << "] Подключился. Режим: " << (isEncrypt ? "шифрование" : "расшифровка") << "\n";

    // Основной цикл
    while (true) {
        int task = -1;
        sem_wait(g_mutex);
        for (size_t i = 0; i < n; ++i) {
            if (!g_fragments[i].processed) {
                g_fragments[i].processed = true;
                g_fragments[i].worker_pid = getpid();
                task = static_cast<int>(i);
                break;
            }
        }
        sem_post(g_mutex);

        if (task == -1) break;

        if (isEncrypt) {
            uint8_t* orig = g_originals + task * FRAGMENT_MAX_BYTES;
            size_t sz = g_fragments[task].size;
            std::vector<uint8_t> data(orig, orig + sz);
            std::string enc = CipherCore::encrypt(data, key);
            char* dst = g_encrypteds + task * (FRAGMENT_MAX_ENCRYPTED + 1);
            strncpy(dst, enc.c_str(), FRAGMENT_MAX_ENCRYPTED);
            dst[FRAGMENT_MAX_ENCRYPTED] = '\0';
        } else {
            char* src = g_encrypteds + task * (FRAGMENT_MAX_ENCRYPTED + 1);
            std::string token(src);
            auto dec = CipherCore::decrypt(token, key);
            uint8_t* dst = g_originals + task * FRAGMENT_MAX_BYTES;
            std::memcpy(dst, dec.data(), dec.size());
            g_fragments[task].size = dec.size();
        }
        g_fragments[task].completed = true;
        std::cout << "[Worker PID " << getpid() << "] Обработал фрагмент [" << task << "]\n";
        LoggerClient::log("{\"type\":\"worker\",\"pid\":" + std::to_string(getpid()) +
                ",\"event\":\"fragment_done\",\"fragment\":" + std::to_string(task) + "}\n");
    }

    std::cout << "[Worker PID " << getpid() << "] Завершает работу.\n";
    cleanup();
    return 0;
}