// KeyManager.cpp
#include "KeyManager.hpp"
#include "KeyProtector.hpp"
#include "../third_party/nlohmann_json.hpp"
#include <fstream>
#include <iostream>
#include <random>
#include <filesystem>

using json = nlohmann::json;

const std::string TOKEN_CHARSET =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!@#$%^&*()_+-=[]{}|;:,.<>?";

std::string generateToken() {
    static std::random_device rd;
    static std::mt19937 gen(rd());
    static std::uniform_int_distribution<> dis(0, TOKEN_CHARSET.size() - 1);
    return std::string(1, TOKEN_CHARSET[dis(gen)]) + std::string(1, TOKEN_CHARSET[dis(gen)])
         + std::string(1, TOKEN_CHARSET[dis(gen)]) + std::string(1, TOKEN_CHARSET[dis(gen)]);
}

bool KeyManager::loadOrCreateKeys(const std::string& inputPath, Key& key) {
    std::string encPath = inputPath + ".key.enc";
    if (std::filesystem::exists(encPath)) {
        if (loadProtectedKey(encPath, key)) {
            std::cout << "✓ Защищённый ключ загружен: " << encPath << std::endl;
            return true;
        }
    }

    std::cout << "⚠ Защищённый ключ не найден. Генерация нового..." << std::endl;

    for (int i = 0; i < 256; ++i) {
        key.forward[i] = generateToken();
    }

    for (int i = 0; i < 256; ++i) {
        key.backward[key.forward[i]] = static_cast<uint8_t>(i);
    }

    saveProtectedKey(encPath, key);
    saveHumanReadableKey(inputPath + ".key.json", key);
    std::cout << "✓ Созданы файлы:\n  — " << encPath << " (используется программой)\n  — " << inputPath << ".key.json (только для ознакомления!)" << std::endl;
    return true;
}

void KeyManager::saveHumanReadableKey(const std::string& jsonPath, const Key& key) {
    std::ofstream ofs(jsonPath);
    ofs << "// ⚠️ ЛИЧНОЕ ИСПОЛЬЗОВАНИЕ! НИКОГДА НЕ ПЕРЕДАВАЙТЕ ЭТОТ ФАЙЛ!\n";
    ofs << "// Для передачи используйте: " << jsonPath.substr(0, jsonPath.size() - 5) << ".enc\n";
    json j;
    j["cipher_name"] = "Pis'mennye Chelovechki v3.3";
    for (int i = 0; i < 256; ++i) {
        j["alphabet"][std::to_string(i)] = key.forward[i];
    }
    ofs << j.dump(2);
}

void KeyManager::saveProtectedKey(const std::string& encPath, const Key& key) {
    auto blob = KeyProtector::encryptKeyBlob(key.forward);
    std::ofstream ofs(encPath, std::ios::binary);
    ofs.write(reinterpret_cast<const char*>(blob.data()), blob.size());
}

bool KeyManager::loadProtectedKey(const std::string& encPath, Key& key) {
    std::ifstream ifs(encPath, std::ios::binary);
    std::vector<uint8_t> blob((std::istreambuf_iterator<char>(ifs)),
                              std::istreambuf_iterator<char>());
    if (!KeyProtector::decryptKeyBlob(blob, key.forward)) return false;
    key.backward.clear();
    for (int i = 0; i < 256; ++i) {
        key.backward[key.forward[i]] = static_cast<uint8_t>(i);
    }
    return true;
}