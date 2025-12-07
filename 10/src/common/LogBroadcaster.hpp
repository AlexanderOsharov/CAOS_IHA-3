// src/common/LogBroadcaster.hpp
#pragma once
#include <string>
#include <vector>
#include <filesystem>
#include <fcntl.h>
#include <unistd.h>

class LogBroadcaster {
public:
    static void init() {
        // Найти все FIFO наблюдателей и открыть их
        for (const auto& entry : std::filesystem::directory_iterator("/tmp")) {
            const std::string& path = entry.path().string();
            if (path.find("/tmp/cipher_monitor_") == 0) {
                int fd = open(path.c_str(), O_WRONLY | O_NONBLOCK);
                if (fd != -1) {
                    m_fds.push_back(fd);
                }
            }
        }
    }

    static void broadcast(const std::string& msg) {
        for (int fd : m_fds) {
            write(fd, msg.c_str(), msg.size());
        }
    }

    static void closeAll() {
        for (int fd : m_fds) {
            close(fd);
        }
        m_fds.clear();
    }

private:
    static std::vector<int> m_fds;
};

std::vector<int> LogBroadcaster::m_fds;