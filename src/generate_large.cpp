#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
int main(int argc, char **argv) {
    if (argc != 2)
        return 2;
    std::ofstream f(argv[1], std::ios::binary);
    std::array<unsigned char, 65536> b{};
    uint32_t i = 0;
    for (uint64_t base = 0; base < 4000000000ULL; base += b.size()) {
        size_t n = std::min<uint64_t>(b.size(), 4000000000ULL - base);
        for (size_t j = 0; j < n; j += 4, i++) {
            uint32_t x = i * i + 17u * i + 91u;
            for (int k = 0; k < 4; k++)
                b[j + k] = x >> (8 * k);
        }
        f.write((char *)b.data(), n);
    }
    f.flush();
    return !f;
}
