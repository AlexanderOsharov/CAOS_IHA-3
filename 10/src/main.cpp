// main.cpp
#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <sys/wait.h>
#include <signal.h>
#include <unistd.h>
#include <cstring>
#include <filesystem>
#include <cstdlib>
#include "KeyManager.hpp"
#include "CipherCore.hpp"
#include "SharedMemory.hpp"

SharedState* g_shared = nullptr;

void cleanup() {
    if (g_shared) {
        SharedMemory::destroy(g_shared);
        g_shared = nullptr;
    }
}

void signalHandler(int sig) {
    cleanup();
    std::_Exit(1);
}

std::vector<std::vector<uint8_t>> splitIntoFragments(const std::vector<uint8_t>& data, size_t maxBytes = 256) {
    std::vector<std::vector<uint8_t>> fragments;
    for (size_t i = 0; i < data.size(); i += maxBytes) {
        size_t len = std::min(maxBytes, data.size() - i);
        fragments.emplace_back(data.begin() + i, data.begin() + i + len);
    }
    if (fragments.empty()) fragments.push_back({});
    return fragments;
}

int main(int argc, char* argv[]) {
    if (argc != 3) {
        std::cerr << "Использование: " << argv[0] << " <N_процессов> <файл>\n";
        std::cerr << "Поддерживаемые расширения: .txt (шифровать), .encrypted (дешифровать)\n";
        return 1;
    }

    int N = std::stoi(argv[1]);
    std::string inputPath = argv[2];

    if (!std::filesystem::exists(inputPath)) {
        std::cerr << "Файл не найден: " << inputPath << "\n";
        return 1;
    }

    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);

    // Определяем режим
    bool isEncryptMode = (inputPath.substr(inputPath.find_last_of('.')) == ".txt");
    std::string basePath = inputPath.substr(0, inputPath.find_last_of('.'));
    std::string outputPath = isEncryptMode ? basePath + ".encrypted" : basePath + ".decrypted";

    // Читаем данные
    std::ifstream ifs(inputPath, std::ios::binary);
    std::vector<uint8_t> rawData((std::istreambuf_iterator<char>(ifs)),
                                  std::istreambuf_iterator<char>());
    ifs.close();

    // Выводим исходный текст (если читаемо)
    if (isEncryptMode) {
        std::string text(reinterpret_cast<const char*>(rawData.data()), rawData.size());
        std::cout << "=== Исходный текст ===\n" << text << "\n=======================\n\n";
    }

    // Управление ключом
    KeyManager::Key key;
    if (!KeyManager::loadOrCreateKeys(basePath, key)) {
        std::cerr << "Не удалось загрузить или создать ключ.\n";
        return 1;
    }

    // Разбиение на фрагменты
    auto fragments = splitIntoFragments(rawData);
    g_shared = SharedMemory::create(fragments.size());
    if (!g_shared) {
        std::cerr << "Ошибка создания разделяемой памяти.\n";
        return 1;
    }

    for (size_t i = 0; i < fragments.size(); ++i) {
        auto& f = g_shared->fragments[i];
        f.size = fragments[i].size();
        std::memcpy(f.original, fragments[i].data(), f.size);
        f.processed = false;
        f.worker_pid = 0;
        f.encrypted[0] = '\0';
    }

    // Создание процессов
    std::vector<pid_t> pids;
    for (int i = 0; i < N; ++i) {
        pid_t pid = fork();
        if (pid == 0) {
            // Дочерний процесс
            while (true) {
                sem_wait(&g_shared->mutex);
                int task = -1;
                for (size_t i = 0; i < g_shared->total_fragments; ++i) {
                    if (!g_shared->fragments[i].processed) {
                        g_shared->fragments[i].processed = true;
                        g_shared->fragments[i].worker_pid = getpid();
                        task = static_cast<int>(i);
                        break;
                    }
                }
                sem_post(&g_shared->mutex);

                if (task == -1) break;

                if (isEncryptMode) {
                    std::vector<uint8_t> orig(g_shared->fragments[task].original,
                                              g_shared->fragments[task].original + g_shared->fragments[task].size);
                    std::string enc = CipherCore::encrypt(orig, key);
                    strncpy(g_shared->fragments[task].encrypted, enc.c_str(), MAX_ENCRYPTED_LEN);
                    g_shared->fragments[task].encrypted[MAX_ENCRYPTED_LEN] = '\0';
                    std::cout << "PID " << getpid() << ": Зашифровал фрагмент [" << task << "]\n";
                } else {
                    std::string enc(g_shared->fragments[task].original,
                                    g_shared->fragments[task].original + g_shared->fragments[task].size);
                    auto dec = CipherCore::decrypt(enc, key);
                    std::memcpy(g_shared->fragments[task].original, dec.data(), dec.size());
                    g_shared->fragments[task].size = dec.size();
                    std::cout << "PID " << getpid() << ": Расшифровал фрагмент [" << task << "]\n";
                }
            }
            exit(0);
        } else if (pid > 0) {
            pids.push_back(pid);
        } else {
            perror("fork");
            cleanup();
            return 1;
        }
    }

    // Ожидание завершения
    for (pid_t pid : pids) {
        waitpid(pid, nullptr, 0);
    }

    // Сохранение результата
    std::ofstream ofs(outputPath, std::ios::binary);
    if (isEncryptMode) {
        std::cout << "\n=== Итоговый зашифрованный текст ===\n";
        for (size_t i = 0; i < g_shared->total_fragments; ++i) {
            std::cout << g_shared->fragments[i].encrypted;
            ofs << g_shared->fragments[i].encrypted;
        }
    } else {
        std::cout << "\n=== Расшифрованный текст ===\n";
        for (size_t i = 0; i < g_shared->total_fragments; ++i) {
            std::cout.write(reinterpret_cast<const char*>(g_shared->fragments[i].original),
                            g_shared->fragments[i].size);
            ofs.write(reinterpret_cast<const char*>(g_shared->fragments[i].original),
                      g_shared->fragments[i].size);
        }
    }
    std::cout << "\n====================================\n";
    ofs.close();

    cleanup();
    return 0;
}