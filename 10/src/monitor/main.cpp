// src/monitor/main.cpp
#include <iostream>
#include <signal.h>
#include <unistd.h>
#include "../common/LoggerClient.hpp"

volatile bool g_running = true;

void signalHandler(int sig) { g_running = false; }

int main() {
    signal(SIGINT, signalHandler);
    if (!LoggerClient::connect()) {
        std::cerr << "[Monitor] Не найден logger. Запустите: ./cipher_logger &\n";
        return 1;
    }

    // Replay всей истории
    auto history = LoggerClient::getHistory();
    std::cout << "[Monitor] === История ===\n";
    for (const auto& msg : history) std::cout << "[REPLAY] " << msg;
    std::cout << "=====================\n";

    // Live-подписка
    uint64_t local_head = LoggerClient::getCurrentHead();
    while (g_running) {
        uint64_t head = LoggerClient::getCurrentHead();
        while (local_head < head) {
            std::string msg = LoggerClient::getEvent(local_head++);
            if (!msg.empty()) std::cout << "[LIVE] " << msg;
        }
        usleep(50000);
    }
    return 0;
}