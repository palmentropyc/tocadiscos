#pragma once
#include <cstdint>
#include <cstddef>
#include <string>

namespace td {
void sha256(const uint8_t* datos, size_t n, uint8_t salida[32]);
std::string hex(const uint8_t* datos, size_t n);
std::string sha256hex(const std::string& s);
}
