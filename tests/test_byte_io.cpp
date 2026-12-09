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

    std::size_t offset = 0;
    const auto result = ReadU16(buffer, offset);

    if (!result.has_value() || result.value() != 258 || offset != 2){
        std::cerr << "FAIL: could not read 258 from bytes 01 02\n";
        return 1;
    }

    std::cout << "PASS: ReadU16 read 258 and advanced by 2 bytes\n";
    const std::vector<std::uint8_t> shortBuffer = {0x01};
    offset = 0;
    const auto shortResult = ReadU16(shortBuffer, offset);

    if (shortResult.has_value() || offset != 0){
        std::cerr << "FAIL: incomplete field was accepted or offset changed\n";
        return 1;
    }
    std::cout << "PASS: ReadU16 rejected an incomplete field\n";

    const std::uint64_t timestamp = 0x0102030405060708ULL;
    std::vector<std::uint8_t> timeBuffer;
    WriteU64(timeBuffer, timestamp);

    const std::vector<std::uint8_t> expectedBytes = {1, 2, 3, 4, 5, 6, 7, 8};
    if (timeBuffer != expectedBytes){
        std::cerr << "FAIL: WriteU64 wrote the wong bytes\n";
        return 1;
    }
    std::cout << "PASS: WriteU64 wrote 8 bytes in network order\n";

    std::size_t timeOffset = 0;
    const auto restoredTime = ReadU64(timeBuffer, timeOffset);

    if (!restoredTime.has_value() || restoredTime.value() != timestamp || timeOffset != 8){
        std::cerr << "FAIL: ReadU64 could not restore the timestampp\n";
        return 1;
    }
    std::cout << "PASS: ReadU64 restored the timestamp\n";

    timeBuffer.pop_back();
    timeOffset = 0;
    const auto incompleteTime = ReadU64(timeBuffer, timeOffset);

    if (incompleteTime.has_value() || timeOffset != 0){
        std::cerr << "FAIL: ReadU64 accepted an incomplete field or moved the offset\n";
        return 1;
    }
    std::cout << "PASS: ReadU64 rejected a 7-byte field\n";
    return 0;
}