// CipherCore.cpp
#include "CipherCore.hpp"
#include <iostream>
#include <cstdint>

std::string CipherCore::encrypt(const std::vector<uint8_t>& data, const KeyManager::Key& key) {
    std::string result;
    for (uint8_t b : data) {
        result += key.forward[b];
    }
    return result;
}

std::vector<uint8_t> CipherCore::decrypt(const std::string& encrypted, const KeyManager::Key& key) {
    std::vector<uint8_t> result;
    if (encrypted.size() % 4 != 0) {
        std::cerr << "❌ Ошибка: длина зашифрованного текста не кратна 4" << std::endl;
        return {};
    }
    for (size_t i = 0; i < encrypted.size(); i += 4) {
        std::string token = encrypted.substr(i, 4);
        auto it = key.backward.find(token);
        if (it == key.backward.end()) {
            std::cerr << "❌ Неизвестный токен: " << token << std::endl;
            return {};
        }
        result.push_back(it->second);
    }
    return result;
}