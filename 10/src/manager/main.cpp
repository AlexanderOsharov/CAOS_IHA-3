// src/manager/main.cpp
#include <iostream>
#include <fstream>
#include <vector>
#include <sys/mman.h>
#include <sys/stat.h>
#include <mqueue.h>
#include <fcntl.h>
#include <unistd.h>
#include <semaphore.h>
#include <signal.h>
#include <filesystem>
#include <string>
#include <cstring>
#include <cerrno>
#include "../common/SharedDefs.hpp"
#include "../common/SharedLog.hpp"
#include "../common/SharedLogManager.hpp"
#include "../common/LoggerClient.hpp"
//#include "../common/LogBroadcaster.hpp"
#include "../KeyManager.hpp"

SharedLog* g_log = nullptr;
sem_t* g_log_sem = nullptr;

SharedHeader* g_header = nullptr;
Fragment* g_fragments = nullptr;
uint8_t* g_originals = nullptr;
char* g_encrypteds = nullptr;
sem_t* g_mutex = nullptr;
int g_shm_fd = -1;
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
    // Удаляем ресурсы ТОЛЬКО при корректном завершении
    shm_unlink(g_shm_name.c_str());
    sem_unlink(g_sem_name.c_str());
    
    //LogBroadcaster::closeAll();
}

void signalHandler(int sig) {
    std::cout << "\n[Manager] Завершаем по сигналу...\n";
    cleanup();
    exit(0);
}

std::vector<std::vector<uint8_t>> splitIntoFragments(const std::vector<uint8_t>& data) {
    std::vector<std::vector<uint8_t>> fragments;
    for (size_t i = 0; i < data.size(); i += FRAGMENT_MAX_BYTES) {
        size_t len = std::min(FRAGMENT_MAX_BYTES, data.size() - i);
        fragments.emplace_back(data.begin() + i, data.begin() + i + len);
    }
    if (fragments.empty()) fragments.push_back({});
    return fragments;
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
        std::cerr << "[Manager] Использование: " << argv[0] << " <input_file>\n";
        return 1;
    }

    std::string inputPath = argv[1];
    if (!std::filesystem::exists(inputPath)) {
        std::cerr << "[Manager] Файл не найден: " << inputPath << "\n";
        return 1;
    }

    g_shm_name = makeShmName(inputPath);
    g_sem_name = makeSemName(inputPath);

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

    // ⚠️ НЕ удаляем старые ресурсы — проверяем через O_EXCL

    // Чтение
    std::ifstream ifs(inputPath, std::ios::binary);
    std::vector<uint8_t> rawData((std::istreambuf_iterator<char>(ifs)),
                                  std::istreambuf_iterator<char>());
    ifs.close();

    auto fragments = splitIntoFragments(rawData);
    size_t n = fragments.size();

    // Размер памяти
    size_t headerSize = sizeof(SharedHeader) + n * sizeof(Fragment);
    size_t originalsSize = n * FRAGMENT_MAX_BYTES;
    size_t encryptedsSize = n * (FRAGMENT_MAX_ENCRYPTED + 1);
    size_t totalSize = headerSize + originalsSize + encryptedsSize;

    // Создание разделяемой памяти
    g_shm_fd = shm_open(g_shm_name.c_str(), O_CREAT | O_RDWR, 0666);
    if (g_shm_fd == -1) { perror("[Manager] shm_open"); return 1; }
    if (ftruncate(g_shm_fd, totalSize) == -1) { perror("[Manager] ftruncate"); cleanup(); return 1; }

    void* mem = mmap(nullptr, totalSize, PROT_READ | PROT_WRITE, MAP_SHARED, g_shm_fd, 0);
    if (mem == MAP_FAILED) { perror("[Manager] mmap"); cleanup(); return 1; }

    g_header = static_cast<SharedHeader*>(mem);
    g_fragments = reinterpret_cast<Fragment*>(g_header + 1);
    g_originals = reinterpret_cast<uint8_t*>(g_fragments + n);
    g_encrypteds = reinterpret_cast<char*>(g_originals + originalsSize);

    // Инициализация
    g_header->manager_active = true;
    g_header->total_fragments = n;
    g_header->finished = false;

    bool isEncrypt = (inputPath.substr(inputPath.find_last_of('.')) == ".txt");
    std::string basePath = inputPath.substr(0, inputPath.find_last_of('.'));

    if (isEncrypt) {
        for (size_t i = 0; i < n; ++i) {
            size_t sz = fragments[i].size();
            std::memcpy(g_originals + i * FRAGMENT_MAX_BYTES, fragments[i].data(), sz);
            g_fragments[i].size = sz;
        }
    } else {
        for (size_t i = 0; i < n; ++i) {
            size_t sz = fragments[i].size();
            std::memcpy(g_encrypteds + i * (FRAGMENT_MAX_ENCRYPTED + 1), fragments[i].data(), sz);
            g_encrypteds[i * (FRAGMENT_MAX_ENCRYPTED + 1) + sz] = '\0';
            g_fragments[i].size = 0;
        }
    }

    for (size_t i = 0; i < n; ++i) {
        g_fragments[i].processed = false;
        g_fragments[i].completed = false;
        g_fragments[i].worker_pid = 0;
    }

    // 🔒 Создаём семафор ТОЛЬКО если его нет (O_EXCL)
    g_mutex = sem_open(g_sem_name.c_str(), O_CREAT | O_EXCL, 0666, 1);
    if (g_mutex == SEM_FAILED) {
        if (errno == EEXIST) {
            std::cerr << "[Manager] ОШИБКА: другой менеджер уже работает с этим файлом.\n";
            std::cerr << "        Убедитесь, что предыдущий запуск завершился корректно.\n";
            std::cerr << "        Для принудительной очистки выполните:\n";
            std::cerr << "          sudo rm /dev/shm" << g_shm_name << "\n";
            std::cerr << "          sudo rm /dev/shm/sem." << g_sem_name.substr(1) << "\n";
        } else {
            perror("[Manager] sem_open");
        }
        // Не вызываем cleanup() — ресурсы не наши
        return 1;
    }

    // Ключ
    KeyManager::Key key;
    if (!KeyManager::loadOrCreateKeys(basePath, key)) {
        std::cerr << "[Manager] Не удалось загрузить/создать ключ\n";
        cleanup();
        return 1;
    }

    // Вывод исходника
    if (isEncrypt) {
        std::string text(reinterpret_cast<const char*>(rawData.data()), rawData.size());
        std::cout << "[Manager] === Исходный текст ===\n" << text << "\n==========================\n\n";
    }

    std::cout << "[Manager] Готов к работе. Запускайте worker'ов.\n";
    std::cout << "[Manager] Команда: ./cipher_worker " << inputPath << " &\n";
    LoggerClient::log
("{\"type\":\"manager\",\"event\":\"ready\",\"file\":\"" + inputPath + "\"}\n");

    // Ожидание
    while (true) {
        bool allDone = true;
        for (size_t i = 0; i < n; ++i) {
            if (!g_fragments[i].completed) {
                allDone = false;
                break;
            }
        }
        if (allDone) break;
        usleep(100000);
    }

    // Вывод результата
    std::string outputPath = isEncrypt ? basePath + ".encrypted" : basePath + ".decrypted";
    std::ofstream ofs(outputPath, std::ios::binary);
    std::cout << "\n[Manager] === Итоговый текст ===\n";
    LoggerClient::log("{\"type\":\"manager\",\"event\":\"finish\",\"output\":\"" + outputPath + "\"}\n");
    if (isEncrypt) {
        for (size_t i = 0; i < n; ++i) {
            std::cout << (g_encrypteds + i * (FRAGMENT_MAX_ENCRYPTED + 1));
            ofs << (g_encrypteds + i * (FRAGMENT_MAX_ENCRYPTED + 1));
        }
    } else {
        for (size_t i = 0; i < n; ++i) {
            std::cout.write(reinterpret_cast<const char*>(g_originals + i * FRAGMENT_MAX_BYTES), g_fragments[i].size);
            ofs.write(reinterpret_cast<const char*>(g_originals + i * FRAGMENT_MAX_BYTES), g_fragments[i].size);
        }
    }
    std::cout << "\n==========================\n";

    cleanup();
    return 0;
}