// src/manager/main.cpp
#include <iostream>
#include <fstream>
#include <vector>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <semaphore.h>
#include <signal.h>
#include <filesystem>
#include <cstring>
#include "../common/SharedDefs.hpp"
#include "../KeyManager.hpp"

SharedHeader* g_header = nullptr;
uint8_t* g_originals = nullptr;
char* g_encrypteds = nullptr;
sem_t* g_mutex = nullptr;
int g_shm_fd = -1;

void cleanup() {
    if (g_header) {
        munmap(g_header, 0); // размер не важен для munmap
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
    shm_unlink(SHM_NAME);
    sem_unlink(SEM_NAME);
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

    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);

    // Очистка старых ресурсов
    shm_unlink(SHM_NAME);
    sem_unlink(SEM_NAME);
    usleep(100000); // дать ОС время

    // Чтение файла
    std::ifstream ifs(inputPath, std::ios::binary);
    std::vector<uint8_t> rawData((std::istreambuf_iterator<char>(ifs)),
                                  std::istreambuf_iterator<char>());
    ifs.close();

    // Разбиение
    auto fragments = splitIntoFragments(rawData);
    size_t n = fragments.size();

    // Вычисление полного размера разделяемой памяти
    size_t headerSize = sizeof(SharedHeader) + n * sizeof(Fragment);
    size_t originalsSize = n * FRAGMENT_MAX_BYTES;
    size_t encryptedsSize = n * (FRAGMENT_MAX_ENCRYPTED + 1);
    size_t totalSize = headerSize + originalsSize + encryptedsSize;

    // Создание разделяемой памяти
    g_shm_fd = shm_open(SHM_NAME, O_CREAT | O_RDWR, 0666);
    if (g_shm_fd == -1) { perror("[Manager] shm_open"); return 1; }
    if (ftruncate(g_shm_fd, totalSize) == -1) { perror("[Manager] ftruncate"); cleanup(); return 1; }

    void* mem = mmap(nullptr, totalSize, PROT_READ | PROT_WRITE, MAP_SHARED, g_shm_fd, 0);
    if (mem == MAP_FAILED) { perror("[Manager] mmap"); cleanup(); return 1; }

    g_header = static_cast<SharedHeader*>(mem);
    Fragment* fragments_hdr = reinterpret_cast<Fragment*>(g_header + 1);
    g_originals = reinterpret_cast<uint8_t*>(fragments_hdr + n);
    g_encrypteds = reinterpret_cast<char*>(g_originals + originalsSize);

    // Заполнение
    g_header->total_fragments = n;
    g_header->finished = false;

    for (size_t i = 0; i < n; ++i) {
        fragments_hdr[i].processed = false;
        fragments_hdr[i].completed = false;
        fragments_hdr[i].worker_pid = 0;
        fragments_hdr[i].size = fragments[i].size();
        std::memcpy(g_originals + i * FRAGMENT_MAX_BYTES, fragments[i].data(), fragments[i].size());
        g_encrypteds[i * (FRAGMENT_MAX_ENCRYPTED + 1)] = '\0';
    }

    // Создание семафора
    g_mutex = sem_open(SEM_NAME, O_CREAT, 0666, 1);
    if (g_mutex == SEM_FAILED) { perror("[Manager] sem_open"); cleanup(); return 1; }

    // Ключ
    std::string basePath = inputPath.substr(0, inputPath.find_last_of('.'));
    KeyManager::Key key;
    if (!KeyManager::loadOrCreateKeys(basePath, key)) {
        std::cerr << "[Manager] Не удалось загрузить/создать ключ\n";
        cleanup();
        return 1;
    }

    // Вывод исходника
    if (inputPath.substr(inputPath.find_last_of('.')) == ".txt") {
        std::string text(reinterpret_cast<const char*>(rawData.data()), rawData.size());
        std::cout << "[Manager] === Исходный текст ===\n" << text << "\n=======================\n\n";
    }

    std::cout << "[Manager] Готов к работе. Запускайте worker'ов.\n";
    std::cout << "[Manager] Команда: ./cipher_worker " << inputPath << " &\n";

    // Ожидание завершения
    while (true) {
        bool allDone = true;
        for (size_t i = 0; i < n; ++i) {
            if (!fragments_hdr[i].completed) {
                allDone = false;
                break;
            }
        }
        if (allDone) break;
        usleep(100000);
    }

    // Вывод результата
    std::string outputPath = (inputPath.substr(inputPath.find_last_of('.')) == ".txt")
        ? basePath + ".encrypted"
        : basePath + ".decrypted";

    std::ofstream ofs(outputPath, std::ios::binary);
    std::cout << "\n[Manager] === Итоговый текст ===\n";
    if (inputPath.substr(inputPath.find_last_of('.')) == ".txt") {
        for (size_t i = 0; i < n; ++i) {
            char* enc = g_encrypteds + i * (FRAGMENT_MAX_ENCRYPTED + 1);
            std::cout << enc;
            ofs << enc;
        }
    } else {
        for (size_t i = 0; i < n; ++i) {
            uint8_t* orig = g_originals + i * FRAGMENT_MAX_BYTES;
            size_t sz = fragments_hdr[i].size;
            std::cout.write(reinterpret_cast<const char*>(orig), sz);
            ofs.write(reinterpret_cast<const char*>(orig), sz);
        }
    }
    std::cout << "\n===========================\n";

    cleanup();
    return 0;
}