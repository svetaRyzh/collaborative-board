#include <cstdint>
#include <iostream>
#include <vector>

#include "../protocol/byte_io.hpp"

int main(){
    std::vector<std::uint8_t> buffer;

    WriteU16(buffer, 258);
    const std::vector<std::uint8_t> expected = {1, 2};

    if (buffer != expected){
        std::cerr << "FAIL: expected bytes 01 02\n";
        return 1;
    }

    std::cout << "PASS: WriteU16(258) produced 01 02\n";
    return 0;
}