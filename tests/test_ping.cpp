#include "../protocol/ping.hpp"
#include <iostream>

int main(){
    const auto packet = latency::SerializePing(7, 1000);

    const std::vector<std::uint8_t> expected = {
        0x03,                                           //ping
        0x00, 0x07,                                     //number 7
        0x00, 0x08,                                     //data size 8
        0x00, 0x01,                                     //version 1
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0xE8  //time 1000
    };

    if (packet != expected){
        std::cerr << "FAIL: unexpected PING format\n";
        return 1;
    }
}