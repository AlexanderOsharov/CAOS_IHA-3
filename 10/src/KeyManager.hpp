// KeyManager.hpp
#pragma once
#include <string>
#include <array>
#include <unordered_map>
#include <vector>
#include <cstdint>

class KeyManager {
public:
    struct Key {
        std::array<std::string, 256> forward;
        std::unordered_map<std::string, uint8_t> backward;
    };

    static bool loadOrCreateKeys(const std::string& inputPath, Key& key);
    static void saveHumanReadableKey(const std::string& jsonPath, const Key& key);
    static void saveProtectedKey(const std::string& encPath, const Key& key);
    static bool loadProtectedKey(const std::string& encPath, Key& key);
};