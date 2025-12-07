// KeyProtector.cpp
#include "KeyProtector.hpp"
#include <algorithm>
#include <iostream>
#include <fstream>
#include <random>
#include <cctype>

std::string KeyProtector::generateSalt(const std::string& filename) {
    std::string salt = "Pis'mennyeChelovechki_v3_3_salt_";
    for (char c : filename) {
        salt += static_cast<char>(std::toupper(c) ^ 0x5A);
    }
    salt.resize(32, 'X');
    return salt;
}

std::vector<uint8_t> KeyProtector::encryptKeyBlob(const std::array<std::string, 256>& forward) {
    // Сериализация: 256 × 4 байта
    std::vector<uint8_t> blob(1024);
    for (int i = 0; i < 256; ++i) {
        const std::string& tok = forward[i];
        if (tok.size() != 4) return {};
        std::copy(tok.begin(), tok.end(), blob.begin() + i * 4);
    }

    // 1. Reverse
    std::reverse(blob.begin(), blob.end());

    // 2. Caesar (+17)
    for (auto& b : blob) b = (b + 17) % 256;

    // 3. XOR with salt
    std::string salt = generateSalt("default");
    for (size_t i = 0; i < blob.size(); ++i) {
        blob[i] ^= salt[i % salt.size()];
    }

    return blob;
}

bool KeyProtector::decryptKeyBlob(const std::vector<uint8_t>& encrypted, std::array<std::string, 256>& forward) {
    if (encrypted.size() != 1024) return false;

    std::vector<uint8_t> blob = encrypted;
    std::string salt = generateSalt("default");

    // 3. XOR (обратно)
    for (size_t i = 0; i < blob.size(); ++i) {
        blob[i] ^= salt[i % salt.size()];
    }

    // 2. Caesar (-17)
    for (auto& b : blob) b = (b + 256 - 17) % 256;

    // 1. Reverse (обратно)
    std::reverse(blob.begin(), blob.end());

    // Десериализация
    for (int i = 0; i < 256; ++i) {
        forward[i] = std::string(reinterpret_cast<char*>(blob.data() + i * 4), 4);
    }
    return true;
}