// CipherCore.hpp
#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include "KeyManager.hpp"

class CipherCore {
public:
    static std::string encrypt(const std::vector<uint8_t>& data, const KeyManager::Key& key);
    static std::vector<uint8_t> decrypt(const std::string& encrypted, const KeyManager::Key& key);
};