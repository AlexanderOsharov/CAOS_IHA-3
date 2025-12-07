// KeyProtector.hpp
#pragma once
#include <vector>
#include <string>
#include <array>
#include <cstdint>

class KeyProtector {
public:
    static std::vector<uint8_t> encryptKeyBlob(const std::array<std::string, 256>& forward);
    static bool decryptKeyBlob(const std::vector<uint8_t>& encrypted, std::array<std::string, 256>& forward);
private:
    static std::string generateSalt(const std::string& filename);
};